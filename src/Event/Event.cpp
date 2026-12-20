#include <chrono>

#include "Event.h"
#include "../main.h"
#include "../Core/Core.h"
#include "../WebView/WebView.h"
#include "../Storage/Storage.h"
#include "../Watchdog/Watchdog.h"
#include "../TrayIcon/TrayIcon.h"

static HHOOK g_mouseHook = nullptr;
HHOOK g_keyboardHook = nullptr;
bool waiting_for_first_click = true;
bool left_mouse_down = false;
bool right_mouse_down = false;
bool middle_mouse_down = false;

void FirstClickMessage()
{
    ShowTrayNotification(L"Tip", L"To drag on your desktop without the select box showing, double click and drag instead. (Or triple tap and drag for trackpads.) Some mods hide it by default.");
}

HWND working_hwnd;
bool working_clicked = false;

LRESULT CALLBACK MouseEventProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode != HC_ACTION || GetPref(Pref::DisableMouseInput))
        return CallNextHookEx(g_mouseHook, nCode, wParam, lParam);

    // static auto lastEventTime = std::chrono::steady_clock::now();
    // constexpr auto debounceInterval = std::chrono::milliseconds(10);
    // auto now = std::chrono::steady_clock::now();
    // if (now - lastEventTime < debounceInterval)
    // {
    //     return CallNextHookEx(g_mouseHook, nCode, wParam, lParam);
    // }
    // lastEventTime = now;

    const auto *mouse = reinterpret_cast<MSLLHOOKSTRUCT *>(lParam);
    POINT screenMouse = mouse->pt;

    HWND hoverHwnd = WindowFromPoint(screenMouse);
    wchar_t className[256] = {};
    if (hoverHwnd)
        GetClassNameW(hoverHwnd, className, 256);
    bool not_over_wallpaper = wcscmp(className, L"SysListView32") != 0 && wcscmp(className, L"SHELLDLL_DefView") != 0 && wcscmp(className, L"Progman") != 0;
    // if (not_over_wallpaper && just_released)
    //     return CallNextHookEx(g_mouseHook, nCode, wParam, lParam);
    // else if (just_released)
    //     just_released = false;

    HWND hwnd = nullptr;
    for (auto &mw : ms)
    {
        RECT rc;
        if (IsWindow(mw.hwnd) && GetWindowRect(mw.hwnd, &rc) && PtInRect(&rc, screenMouse))
        {
            hwnd = mw.hwnd;
            if (working_hwnd != hwnd)
            {
                working_hwnd = hwnd;
                working_clicked = false;
            }
            break;
        }
    }
    if (!hwnd)
        return CallNextHookEx(g_mouseHook, nCode, wParam, lParam);

    WebViewData *data = reinterpret_cast<WebViewData *>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
    if (!data || !data->compController)
        return CallNextHookEx(g_mouseHook, nCode, wParam, lParam);

    // Convert screen to client
    POINT clientMouse = screenMouse;
    ScreenToClient(hwnd, &clientMouse);

    if (not_over_wallpaper)
    {
        if (working_clicked)
        {
            if (left_mouse_down)
                data->compController->SendMouseInput(
                    COREWEBVIEW2_MOUSE_EVENT_KIND_LEFT_BUTTON_UP,
                    COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_LEFT_BUTTON,
                    0,
                    clientMouse);
            else if (right_mouse_down)
                data->compController->SendMouseInput(
                    COREWEBVIEW2_MOUSE_EVENT_KIND_RIGHT_BUTTON_UP,
                    COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_RIGHT_BUTTON,
                    0,
                    clientMouse);
            else if (middle_mouse_down)
                data->compController->SendMouseInput(
                    COREWEBVIEW2_MOUSE_EVENT_KIND_MIDDLE_BUTTON_UP,
                    COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_MIDDLE_BUTTON,
                    0,
                    clientMouse);
        }
        // data->compController->SendMouseInput(
        //     COREWEBVIEW2_MOUSE_EVENT_KIND_MOVE,
        //     COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_NONE,
        //     0,
        //     POINT{10000, 10000});

        // COMMENT LINE BELOW TO ALLOW HOVER FROM ANYWHERE
        return CallNextHookEx(g_mouseHook, nCode, wParam, lParam);
    }

    COREWEBVIEW2_MOUSE_EVENT_KIND kind;
    bool valid = true;

    switch (wParam)
    {
    case WM_MOUSEMOVE:
        kind = COREWEBVIEW2_MOUSE_EVENT_KIND_MOVE;
        break;
    case WM_LBUTTONDOWN:
        kind = COREWEBVIEW2_MOUSE_EVENT_KIND_LEFT_BUTTON_DOWN;
        left_mouse_down = true;
        if (waiting_for_first_click && !not_over_wallpaper)
        {
            FirstClickMessage();
            waiting_for_first_click = false;
        }
        break;
    case WM_LBUTTONUP:
        kind = COREWEBVIEW2_MOUSE_EVENT_KIND_LEFT_BUTTON_UP;
        left_mouse_down = false;
        break;
    case WM_RBUTTONDOWN:
        kind = COREWEBVIEW2_MOUSE_EVENT_KIND_RIGHT_BUTTON_DOWN;
        right_mouse_down = true;
        break;
    case WM_RBUTTONUP:
        kind = COREWEBVIEW2_MOUSE_EVENT_KIND_RIGHT_BUTTON_UP;
        right_mouse_down = false;
        break;
    case WM_MBUTTONDOWN:
        kind = COREWEBVIEW2_MOUSE_EVENT_KIND_MIDDLE_BUTTON_DOWN;
        middle_mouse_down = true;
        break;
    case WM_MBUTTONUP:
        kind = COREWEBVIEW2_MOUSE_EVENT_KIND_MIDDLE_BUTTON_UP;
        middle_mouse_down = false;
        break;
    case WM_MOUSEWHEEL:
        kind = COREWEBVIEW2_MOUSE_EVENT_KIND_WHEEL;
        break;
    case WM_MOUSEHWHEEL:
        kind = COREWEBVIEW2_MOUSE_EVENT_KIND_HORIZONTAL_WHEEL;
        break;
    default:
        valid = false;
        break;
    }

    if (!valid)
        return CallNextHookEx(g_mouseHook, nCode, wParam, lParam);

    COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS vk = COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_NONE;
    if (GetAsyncKeyState(VK_LBUTTON) & 0x8000)
        vk |= COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_LEFT_BUTTON;
    if (GetAsyncKeyState(VK_RBUTTON) & 0x8000)
        vk |= COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_RIGHT_BUTTON;
    if (GetAsyncKeyState(VK_MBUTTON) & 0x8000)
        vk |= COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_MIDDLE_BUTTON;
    if (GetAsyncKeyState(VK_CONTROL) & 0x8000)
        vk |= COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_CONTROL;
    if (GetAsyncKeyState(VK_SHIFT) & 0x8000)
        vk |= COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_SHIFT;

    if (wParam == WM_XBUTTONDOWN || wParam == WM_XBUTTONUP)
    {
        WORD xbtn = HIWORD(mouse->mouseData);
        if (xbtn == XBUTTON1)
            vk |= COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_X_BUTTON1;
        else if (xbtn == XBUTTON2)
            vk |= COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_X_BUTTON2;
    }

    UINT32 mouseData = 0;
    if (wParam == WM_MOUSEWHEEL || wParam == WM_MOUSEHWHEEL)
        mouseData = GET_WHEEL_DELTA_WPARAM(mouse->mouseData);
    else if (wParam == WM_XBUTTONDOWN || wParam == WM_XBUTTONUP)
        mouseData = GET_XBUTTON_WPARAM(mouse->mouseData);

    static DWORD lastMoveTime = 0;
    static POINT lastMovePt = {-1, -1};
    if (kind == COREWEBVIEW2_MOUSE_EVENT_KIND_MOVE)
    {
        DWORD now = GetTickCount();
        if ((now - lastMoveTime < 8) && clientMouse.x == lastMovePt.x && clientMouse.y == lastMovePt.y)
            return CallNextHookEx(g_mouseHook, nCode, wParam, lParam);
        lastMoveTime = now;
        lastMovePt = clientMouse;
    }

    // send input only to our own windows
    if (data->registerInput)
    {
        data->compController->SendMouseInput(kind, vk, mouseData, clientMouse);
        if (kind != COREWEBVIEW2_MOUSE_EVENT_KIND_MOVE)
        {
            working_clicked = true;
            FixWallpaperOrder(hwnd);
        }
    }

    return CallNextHookEx(g_mouseHook, nCode, wParam, lParam);
}

static std::string VkToKeyName(const KBDLLHOOKSTRUCT *kb, bool &isPrintable)
{
    isPrintable = false;
    switch (kb->vkCode)
    {
    case VK_RETURN: return "Enter";
    case VK_BACK: return "Backspace";
    case VK_TAB: return "Tab";
    case VK_ESCAPE: return "Escape";
    case VK_DELETE: return "Delete";
    case VK_LEFT: return "ArrowLeft";
    case VK_RIGHT: return "ArrowRight";
    case VK_UP: return "ArrowUp";
    case VK_DOWN: return "ArrowDown";
    case VK_HOME: return "Home";
    case VK_END: return "End";
    default: break;
    }

    BYTE keyState[256] = {};
    if (!GetKeyboardState(keyState))
        return "";
    if (GetAsyncKeyState(VK_SHIFT) & 0x8000)
        keyState[VK_SHIFT] |= 0x80;
    if (GetKeyState(VK_CAPITAL) & 0x0001)
        keyState[VK_CAPITAL] |= 0x01;

    wchar_t buf[8] = {};
    int rc = ToUnicode(kb->vkCode, kb->scanCode, keyState, buf, 8, 0);
    if (rc > 0 && buf[0] >= 0x20)
    {
        isPrintable = true;
        return to_string(std::wstring(buf, rc));
    }
    return "";
}

LRESULT CALLBACK KeyboardEventProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode != HC_ACTION || GetPref(Pref::DisableMouseInput))
        return CallNextHookEx(g_keyboardHook, nCode, wParam, lParam);

    // Leave OS shortcuts (Ctrl, Alt, Win) untouched
    if ((GetAsyncKeyState(VK_CONTROL) & 0x8000) ||
        (GetAsyncKeyState(VK_MENU) & 0x8000) ||
        (GetAsyncKeyState(VK_LWIN) & 0x8000) ||
        (GetAsyncKeyState(VK_RWIN) & 0x8000))
        return CallNextHookEx(g_keyboardHook, nCode, wParam, lParam);

    HWND focusHwnd = GetForegroundWindow();
    if (!focusHwnd)
        return CallNextHookEx(g_keyboardHook, nCode, wParam, lParam);
    wchar_t className[256] = {};
    GetClassNameW(focusHwnd, className, 256);
    bool isDesktop = wcscmp(className, L"Progman") == 0 ||
                     wcscmp(className, L"WorkerW") == 0 ||
                     wcscmp(className, L"SHELLDLL_DefView") == 0 ||
                     wcscmp(className, L"SysListView32") == 0;
    if (!isDesktop)
        return CallNextHookEx(g_keyboardHook, nCode, wParam, lParam);

    POINT screenMouse = {};
    GetCursorPos(&screenMouse);

    HWND hwnd = nullptr;
    for (auto &mw : ms)
    {
        RECT rc;
        if (IsWindow(mw.hwnd) && GetWindowRect(mw.hwnd, &rc) && PtInRect(&rc, screenMouse))
        {
            hwnd = mw.hwnd;
            break;
        }
    }
    if (!hwnd)
        return CallNextHookEx(g_keyboardHook, nCode, wParam, lParam);

    WebViewData *data = reinterpret_cast<WebViewData *>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
    if (!data || !data->webview || !data->registerInput)
        return CallNextHookEx(g_keyboardHook, nCode, wParam, lParam);

    const char *eventType = nullptr;
    if (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN)
        eventType = "keydown";
    else if (wParam == WM_KEYUP || wParam == WM_SYSKEYUP)
        eventType = "keyup";
    if (!eventType)
        return CallNextHookEx(g_keyboardHook, nCode, wParam, lParam);

    const auto *kb = reinterpret_cast<const KBDLLHOOKSTRUCT *>(lParam);
    bool isPrintable = false;
    std::string key = VkToKeyName(kb, isPrintable);
    if (key.empty())
        return CallNextHookEx(g_keyboardHook, nCode, wParam, lParam);

    bool shiftKey = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
    json payload = {
        {"type", eventType},
        {"key", key},
        {"printable", isPrintable},
        {"shiftKey", shiftKey}};

    std::string script =
        "(function(e){"
        "var el=document.activeElement||document;"
        "var ev=new KeyboardEvent(e.type,{key:e.key,shiftKey:e.shiftKey,bubbles:true,cancelable:true});"
        "var notCanceled=el.dispatchEvent(ev);"
        "if(notCanceled&&e.type==='keydown'&&el&&el!==document){"
        "var editable=el.isContentEditable||el.tagName==='INPUT'||el.tagName==='TEXTAREA';"
        "if(editable){"
        "if(e.printable)document.execCommand('insertText',false,e.key);"
        "else if(e.key==='Backspace')document.execCommand('delete',false,null);"
        "else if(e.key==='Delete')document.execCommand('forwardDelete',false,null);"
        "else if(e.key==='Enter')document.execCommand(el.tagName==='INPUT'?'insertText':'insertLineBreak',false,el.tagName==='INPUT'?'':'\\n');"
        "else if(e.key==='Tab')document.execCommand('insertText',false,'\\t');"
        "}}})(" + payload.dump() + ");";

    data->webview->ExecuteScript(to_wstring(script).c_str(), nullptr);
    return CallNextHookEx(g_keyboardHook, nCode, wParam, lParam);
}

void InstallEventHooks()
{
    if (!g_mouseHook)
        g_mouseHook = SetWindowsHookEx(WH_MOUSE_LL, MouseEventProc, nullptr, 0);
    if (!g_keyboardHook)
        g_keyboardHook = SetWindowsHookEx(WH_KEYBOARD_LL, KeyboardEventProc, nullptr, 0);
}

void UninstallEventHooks()
{
    if (g_mouseHook)
    {
        UnhookWindowsHookEx(g_mouseHook);
        g_mouseHook = nullptr;
    }
    if (g_keyboardHook)
    {
        UnhookWindowsHookEx(g_keyboardHook);
        g_keyboardHook = nullptr;
    }
}
