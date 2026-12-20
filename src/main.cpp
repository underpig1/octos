#include "Core/Core.h"
#include "TrayIcon/TrayIcon.h"
#include "Watchdog/Watchdog.h"
#include "WebView/WebView.h"
#include "Event/Event.h"
#include "main.h"
#include "Storage/Storage.h"
#include "Bridge/Bridge.h"
#include "API/Media.h"
#include "CLI/CLI.h"
#include "API/Audio.h"
#include "WebView/Bootstrap.h"

HINSTANCE g_hInstance;
HWND app_hwnd;
std::mutex app_hwnd_mutex;
std::condition_variable app_hwnd_cv;
std::mutex all_hwnd_mutex;
std::condition_variable all_hwnd_cv;
bool g_appHwndAttached = false;
HICON g_hIcon;
HANDLE g_hMutex;

std::bitset<static_cast<size_t>(Pref::Count)> g_prefs = []
{
    std::bitset<static_cast<size_t>(Pref::Count)> defaults;
    defaults.set(static_cast<size_t>(Pref::MemorySaver), true);
    defaults.set(static_cast<size_t>(Pref::DisableMouseInput), false);
    defaults.set(static_cast<size_t>(Pref::RunOnStartup), true);
    defaults.set(static_cast<size_t>(Pref::EnableGPU), true);
    defaults.set(static_cast<size_t>(Pref::EnableSandboxing), true);
    defaults.set(static_cast<size_t>(Pref::AllowNotifs), true);
    return defaults;
}();

void OnClose()
{
    KillTimer(app_hwnd, 1);
    DestroyTrayIcon();
    CoUninitialize();
    UninstallEventHooks();
    ReleaseMutex(g_hMutex);
    CloseHandle(g_hMutex);
    PostQuitMessage(0);
}

void RestartApp()
{
    TCHAR szPath[MAX_PATH];
    GetModuleFileName(NULL, szPath, MAX_PATH);
    STARTUPINFO si = {sizeof(si)};
    PROCESS_INFORMATION pi;
    if (CreateProcess(szPath, NULL, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi))
    {
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        OnClose();
        ExitProcess(0);
    }
}

void HandleLoadIcon(HWND hwnd)
{
    WebViewData *d = reinterpret_cast<WebViewData *>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    if (!d || !d->loaded)
    {
        if (g_hIcon)
        {
            RECT rc;
            GetClientRect(hwnd, &rc);
            int iconWidth = GetSystemMetrics(SM_CXICON);
            int iconHeight = GetSystemMetrics(SM_CYICON);
            int x = (rc.right - rc.left - iconWidth) / 2;
            int y = (rc.bottom - rc.top - iconHeight) / 2;
            DrawIconEx(hdc, x, y, g_hIcon, iconWidth, iconHeight, 0, nullptr, DI_NORMAL);
        }
    }
    EndPaint(hwnd, &ps);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    // if (msg == WM_DESTROY || msg == WM_CLOSE)
    // {
    //     wprintf(L"we have an issue");
    // }
    switch (msg)
    {
    case WM_NCCALCSIZE:
    {
        if (hwnd == app_hwnd && wParam == TRUE)
        {
            NCCALCSIZE_PARAMS *pParams = (NCCALCSIZE_PARAMS *)lParam;
            if (IsZoomed(hwnd))
            {
                HMONITOR hMon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
                MONITORINFO mi = {sizeof(mi)};
                if (GetMonitorInfo(hMon, &mi))
                    pParams->rgrc[0] = mi.rcWork;
            }
            else
            {
                const int border = GetSystemMetrics(SM_CXSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
                pParams->rgrc[0].left += border;
                pParams->rgrc[0].right -= border;
                pParams->rgrc[0].bottom -= border;
            }
            return 0;
        }
        break;
    }
    case WM_GETMINMAXINFO:
    {
        if (hwnd == app_hwnd)
        {
            auto mmi = reinterpret_cast<MINMAXINFO *>(lParam);
            mmi->ptMinTrackSize.x = 850;
            mmi->ptMinTrackSize.y = 500;
            return 0;
        }
        break;
    }
    case WM_DPICHANGED:
        HandleDPIChange(hwnd, lParam);
        return 0;
    // case WM_NCHITTEST:
    // {
    //     POINT pt = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
    //     ScreenToClient(hwnd, &pt);
    //     RECT rc;
    //     GetClientRect(hwnd, &rc);
    //     const int BORDER_WIDTH = 8;

    //     if (pt.x < BORDER_WIDTH)
    //     {
    //         if (pt.y < BORDER_WIDTH)
    //             return HTTOPLEFT;
    //         else if (pt.y > rc.bottom - BORDER_WIDTH)
    //             return HTBOTTOMLEFT;
    //         else
    //             return HTLEFT;
    //     }
    //     else if (pt.x > rc.right - BORDER_WIDTH)
    //     {
    //         if (pt.y < BORDER_WIDTH)
    //             return HTTOPRIGHT;
    //         else if (pt.y > rc.bottom - BORDER_WIDTH)
    //             return HTBOTTOMRIGHT;
    //         else
    //             return HTRIGHT;
    //     }
    //     else if (pt.y < BORDER_WIDTH)
    //         return HTTOP;
    //     else if (pt.y > rc.bottom - BORDER_WIDTH)
    //         return HTBOTTOM;
    //     return HTCLIENT;
    // }
    case WM_NCCREATE:
        wprintf(L"[WinMain] Created\n");
        HandleOnCreate(hwnd, lParam);
        return TRUE;
    case WM_SIZE:
        if (hwnd == app_hwnd)
        {
            if (wParam == SIZE_MINIMIZED)
            {
                WebViewData *data = reinterpret_cast<WebViewData *>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
                if (data && data->controller)
                    data->controller->put_IsVisible(FALSE);
            }
            else if (wParam == SIZE_RESTORED || wParam == SIZE_MAXIMIZED)
            {
                OnMainWindowRestore();
                DispatchJson(wParam == SIZE_MAXIMIZED
                                 ? L"{\"type\":\"window-state\",\"maximized\":true}"
                                 : L"{\"type\":\"window-state\",\"maximized\":false}");
            }
        }
        HandleResize(hwnd, lParam);
        return 0;
    case WM_ACTIVATE:
        for (auto &mw : ms)
            FixWallpaperOrder(mw.hwnd);
        break;
    case WM_SETFOCUS:
        for (auto &mw : ms)
            FixWallpaperOrder(mw.hwnd);
        break;
    case WM_KILLFOCUS:
        for (auto &mw : ms)
            FixWallpaperOrder(mw.hwnd);
        break;
    case WM_SHOWWINDOW:
    {
        wprintf(L"[WinMain] Shown %d\n", g_appHwndAttached);
        if (wParam && app_hwnd == hwnd && !g_appHwndAttached)
        {
            wprintf(L"[WinMain] Attaching webview controller.... CHECK IF RUNS MULTIPLE TIMES\n");
            AttachWebViewController(hwnd, L"app/index.html");
            g_appHwndAttached = true;
        }
        return 0;
    }
    case WM_DISPLAYCHANGE:
        DispatchMonitorData();
        break;
    case WM_CLOSE:
    {
        wprintf(L"[WinMain] Closed\n");
        if (app_hwnd == hwnd)
            ReleaseMainWindow();
        return 0;
    }
    case WM_DESTROY:
    {
        wprintf(L"[WinMain] Destroyed\n");
        SubscriptionCleanup(hwnd);
        RemoveAudioSubscription(hwnd);
        HandleOnDestroy(hwnd);
        return 0;
    }
    case WM_TIMER:
        WatchdogProc();
        return 0;
    case WM_RECREATEHWND:
    {
        wprintf(L"[WinMain] Recreated\n");
        RecreateWindow(lParam);
        return 0;
    }
    case WM_DESTROYTRIGGER:
    {
        wprintf(L"[WinMain] Destroy triggered\n");
        HWND re_hwnd = reinterpret_cast<HWND>(lParam);
        if (IsWindow(re_hwnd))
            DestroyWindow(re_hwnd);
        return 0;
    }
    case WM_TRAYICON:
        if (lParam == WM_LBUTTONUP || lParam == WM_LBUTTONDBLCLK)
            RestoreMainWindow();
        else if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU)
            ShowTrayMenu();
        return 0;
    case WM_CLOSEAPP:
        OnClose();
        return 0;
    case WM_DISPATCHJSON:
    {
        std::wstring *message = reinterpret_cast<std::wstring *>(lParam);
        // wprintf(L"\n\nWERE DISPATCHING FROM MAIN THREAD %ws\n\n", (*message).c_str());
        DispatchToHwnd(hwnd, *message);
        delete message;
        return 0;
    }
    case WM_COPYDATA:
    {
        // wprintf(L"/ ///  / // I GOT SOMEONE ELSES DATA");
        PCOPYDATASTRUCT pCDS = (PCOPYDATASTRUCT)lParam;
        LPWSTR arg = (LPWSTR)(pCDS->lpData);
        ParseCommandLineArgs(arg);
        return 0;
    }
    case WM_OPENDEVTOOLS:
    {
        OpenDevTools(hwnd);
        return 0;
    }
    case WM_RESTOREMAINWINDOW:
    {
        RestoreMainWindow();
        return 0;
    }
    case WM_PAINT:
    {
        HandleLoadIcon(hwnd);
        return 0;
    }
    default:
        break;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

void RegisterWndClass(HINSTANCE hInstance)
{
    WNDCLASS wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    g_hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    HBRUSH bgBrush = CreateSolidBrush(RGB(26, 26, 26));
    wc.hbrBackground = bgBrush;
    std::wstring iconPath = ResolvePath(L"img\\icon.ico");
    g_hIcon = (HICON)LoadImageW(nullptr, iconPath.c_str(), IMAGE_ICON, 0, 0, LR_LOADFROMFILE | LR_DEFAULTSIZE);
    if (!g_hIcon)
        g_hIcon = LoadIcon(nullptr, IDI_APPLICATION);
    wc.hIcon = g_hIcon;
    RegisterClass(&wc);
}

bool HandleInstances(LPWSTR lpCmdLine)
{
    g_hMutex = CreateMutexW(nullptr, TRUE, GLOBAL_MUTEX_NAME);
    if (GetLastError() == ERROR_ALREADY_EXISTS)
    {
        HWND hwndOther = FindWindowW(CLASS_NAME, nullptr);
        if (hwndOther)
        {
            if (lpCmdLine && *lpCmdLine != L'\0')
            {
                auto cmdLine = GetCommandLineW();
                COPYDATASTRUCT cds;
                cds.dwData = 1;
                cds.cbData = (wcslen(cmdLine) + 1) * sizeof(wchar_t);
                cds.lpData = cmdLine;
                SendMessageW(hwndOther, WM_COPYDATA, 0, (LPARAM)&cds);
            }
            else
            {
                wprintf(L"\n\n################### HELLO\n\n");
                SendMessageW(hwndOther, WM_RESTOREMAINWINDOW, 0, 0);
            }
        }
        return true;
    }
    ParseCommandLineArgs(GetCommandLineW());
    wprintf(L"\n\n###### handling base case\n\n");
    return false;
}

const wchar_t *runKeyPath = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";

bool HasStartupArg()
{
    int argc = 0;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv)
        return false;
    bool found = false;
    for (int i = 1; i < argc; ++i)
    {
        if (wcscmp(argv[i], L"--startup") == 0)
        {
            found = true;
            break;
        }
    }
    LocalFree(argv);
    return found;
}

bool AddToStartup()
{
    wchar_t path[MAX_PATH] = {0};
    DWORD length = GetModuleFileNameW(NULL, path, MAX_PATH);
    if (length == 0) return false;
    std::wstring startupPath(path, length);
    startupPath = L"\"" + startupPath + L"\" --startup";

    if (startupPath.empty()) return false;
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, runKeyPath, 0, KEY_WRITE, &hKey) != ERROR_SUCCESS) return false;
    LONG result = RegSetValueExW(
        hKey,
        L"Octos",
        0,
        REG_SZ,
        reinterpret_cast<const BYTE *>(startupPath.c_str()),
        static_cast<DWORD>((startupPath.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(hKey);
    return result == ERROR_SUCCESS;
}

bool RemoveFromStartup()
{
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, runKeyPath, 0, KEY_WRITE, &hKey) != ERROR_SUCCESS)
        return false;
    LONG result = RegDeleteValueW(hKey, L"Octos");
    RegCloseKey(hKey);
    return result == ERROR_SUCCESS || result == ERROR_FILE_NOT_FOUND;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR lpCmdLine, int nCmdShow)
{
    bool startHidden = HasStartupArg();
    if (HandleInstances(lpCmdLine))
        return 0;

    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    // AllocConsole();
    // freopen("CONOUT$", "w", stdout);
    // freopen("CONOUT$", "w", stderr);
    // freopen("CONIN$", "r", stdin);

    DWORD g_mainThreadId = GetCurrentThreadId();
    RegisterWndClass(hInstance);
    HandleBootstrap([g_mainThreadId]()
                    { PostThreadMessage(g_mainThreadId, WM_USER + 10, 0, 0); });

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0) > 0)
    {
        if (msg.message == WM_USER + 10)
        {
            LoadAndHandleAppPrefs();
            InitializeWebViewEnvironment();
            InitializeTrayIcon();
            CreateMainWindow(!startHidden);
            InitializeWallpaperWindows();
            RestoreSavedWallpapers();
            InstallEventHooks();
            wprintf(L"[WinMain] Initialized\n");
        }
        else
        {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }

    OnClose();
    return (int)msg.wParam;
}