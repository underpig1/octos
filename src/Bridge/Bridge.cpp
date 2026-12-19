#include <nlohmann/json.hpp>
#include <thread>
#include <mutex>
#include <chrono>

#include "Bridge.h"
#include "../main.h"
#include "../Core/Core.h"
#include "../WebView/Webview.h"
#include "../Storage/Storage.h"
#include "../API/API.h"
#include "../TrayIcon/TrayIcon.h"

using json = nlohmann::json;

auto lastNotif = std::chrono::steady_clock::now() - std::chrono::seconds(10);
std::mutex lastNotifMutex;

static bool IsHttpUrl(const std::string &url)
{
    return url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0;
}

void DispatchToHwnd(HWND hwnd, std::wstring message)
{
    WebViewData *data = reinterpret_cast<WebViewData *>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
    if (data && data->webview)
        data->webview->PostWebMessageAsJson(message.c_str());
}

void DispatchJson(std::wstring message)
{
    wprintf(L"DISPATCHING MESSAGE: %ws\n", message.c_str());
    DispatchToHwnd(app_hwnd, message);
}

void DispatchByMonitorId(std::wstring message, std::wstring monitorId)
{
    MonitorWindow *mw = FindMonitorWindowById(monitorId);
    if (mw && mw->hwnd && IsWindow(mw->hwnd))
    {
        WebViewData *data = reinterpret_cast<WebViewData *>(GetWindowLongPtr(mw->hwnd, GWLP_USERDATA));
        if (data && data->webview)
        {
            wprintf(L"\n\n\nDISPATCHING WALLPAPER MESSAGE: %ws\n\n\n", message.c_str());
            data->webview->PostWebMessageAsJson(message.c_str());
        }
    }
}

void RaiseErrorBox(std::wstring title, std::wstring caption)
{
    json message = {
        {"type", "error-box"},
        {"title", to_string(title)},
        {"caption", to_string(caption)}};
    DispatchJson(to_wstring(message.dump()));
}

void DispatchNavigateAllWallpapers(std::wstring id)
{
    json message =
        {
            {"type", "navigate-all"},
            {"id", to_string(id)}};
    DispatchJson(to_wstring(message.dump()));
}

void DispatchMonitorData()
{
    std::vector<std::wstring> monitorIds16 = GetMonitorIds();
    std::vector<std::string> monitorIds8;
    for (const auto &monitorId16 : monitorIds16)
        monitorIds8.push_back(to_string(monitorId16));
    json sendJson = {
        {"type", "monitor-ids"},
        {"data", monitorIds8}};
    DispatchJson(to_wstring(sendJson.dump()));
}

void DispatchVisibility()
{
    bool isVis = !ms.empty() && IsWindowVisible(ms[0].hwnd);
    std::wstring visibility = isVis ? L"true" : L"false";
    std::wstring message = L"{\"type\":\"visibility\",\"value\":" + visibility + L"}";
    DispatchJson(message);
}

void DispatchSetWallpaper(std::wstring monitorId)
{
    json sendJson = {
        {"type", "wallpaper-set"},
        {"monitor-id", to_string(monitorId)}};
    DispatchJson(to_wstring(sendJson.dump()));
}

void HandleWebMessage(std::wstring msg, HWND hwnd)
{
    try
    {
        json j = json::parse(to_string(msg));
        std::string type = j.value("type", "");
        // printf("RECIEVED MESSAGE: %s\n", j.dump().c_str());

        if (hwnd == app_hwnd)
        {
            printf("RECIEVED MAIN MESSAGE: %ws\n", msg.c_str());
            if (type == "drag")
            {
                ReleaseCapture();
                SendMessage(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
            }
            else if (type == "minimize")
                MinimizeMainWindow();
            else if (type == "maximize")
            {
                if (IsZoomed(hwnd))
                    ShowWindow(hwnd, SW_RESTORE);
                else
                    ShowWindow(hwnd, SW_MAXIMIZE);
            }
            else if (type == "close")
                ReleaseMainWindow();
            else if (type == "open-external-link")
            {
                std::string url = j.value("url", "");
                if (IsHttpUrl(url))
                    ShellExecuteW(NULL, L"open", to_wstring(url).c_str(), NULL, NULL, SW_SHOWNORMAL);
            }
            else if (type == "refresh")
            {
                std::thread([]()
                            {
                RecreateWallpapers();
                std::wstring message = IterateWallpapersAsJsonString();
                PostMessage(app_hwnd, WM_USER + 5, 0, (LPARAM) new std::wstring(message)); })
                    .detach();
            }
            else if (type == "reload")
            {
                ReloadAllWindows();
            }
            else if (type == "request-wallpaper-data")
            {
                std::thread([]()
                            {
                std::wstring message = IterateWallpapersAsJsonString();
                PostMessage(app_hwnd, WM_USER + 5, 0, (LPARAM) new std::wstring(message)); })
                    .detach();
            }
            else if (type == "install-wallpaper")
            {
                std::thread([]()
                            {
                                bool result = SelectAndInstallWallpaper();
                                if (result)
                                {
                                    std::wstring message = IterateWallpapersAsJsonString();
                                    PostMessage(app_hwnd, WM_USER + 5, 0, (LPARAM) new std::wstring(message));
                                    message = L"{\"type\":\"installed-wallpaper\"}";
                                    PostMessage(app_hwnd, WM_USER + 5, 0, (LPARAM) new std::wstring(message));
                                    // message = L"{\"type\":\"error-box\",\"title\":\"Successfully installed\",\"caption\":\"Your new wallpaper is ready.\"}";
                                    // PostMessage(app_hwnd, WM_USER + 5, 0, (LPARAM) new std::wstring(message));
                                }
                                else
                {
                    std::wstring message = L"{\"type\":\"error-box\",\"title\":\"Installation failed\",\"caption\":\"Please try again.\"}";
                    PostMessage(app_hwnd, WM_USER + 5, 0, (LPARAM) new std::wstring(message));
                } })
                    .detach();
            }
            else if (type == "request-visibility")
            {
                DispatchVisibility();
            }
            else if (type == "set-visibility")
            {
                if (j.contains("value") && j["value"].is_boolean())
                {
                    bool visibility = j["value"];
                    SetWallpaperVisibility(visibility);
                }
            }
            else if (type == "open-folder")
            {
                std::string path = j.value("path", "");
                if (!path.empty())
                {
                    std::wstring p;
                    if (j.value("relative", false))
                        p = ResolvePath(to_wstring(path));
                    else
                        p = to_wstring(path);
                    std::error_code ec;
                    if (fs::is_directory(p, ec))
                        ShellExecuteW(NULL, L"open", p.c_str(), NULL, NULL, SW_SHOWDEFAULT);
                }
            }
            else if (type == "open-wallpaper-folder")
            {
                std::wstring p = GetWallpapersDir();
                if (p.empty()) return;
                ShellExecuteW(NULL, L"open", p.c_str(), NULL, NULL, SW_SHOWDEFAULT);
            }
            else if (type == "request-prefs")
                std::thread([]()
                            { std::wstring message = LoadPrefsAsJsonString(); 
                            PostMessage(app_hwnd, WM_USER + 5, 0, (LPARAM) new std::wstring(message)); })
                    .detach();
            else if (type == "dump-prefs")
            {
                if (j.contains("value") && j["value"].is_object())
                    DumpPrefs(j["value"]);
            }
            else if (type == "remove-wallpaper")
            {
                if (j.contains("folderPath") && j["folderPath"].is_string())
                {
                    std::string folderPath = j["folderPath"];
                    RemoveWallpaper(to_wstring(folderPath));
                    std::wstring message = IterateWallpapersAsJsonString();
                    DispatchJson(message);
                }
            }
            else if (type == "request-monitor-ids")
                DispatchMonitorData();
            else if (type == "set-wallpaper")
            {
                if (j.contains("monitor-id") && j.contains("url") &&
                    j["monitor-id"].is_string() && j["url"].is_string())
                {
                    std::string monitorId = j["monitor-id"];
                    std::string url = j["url"];
                    NavigateWallpaperByMonitorId(to_wstring(monitorId), to_wstring(url));
                }
            }
            else if (type == "download-wallpaper")
            {
                if (j.contains("id") && j.contains("url") &&
                    j["id"].is_string() && j["url"].is_string())
                {
                    const std::string url = j["url"];
                    const std::string id = j["id"];
                    std::thread([url, id]()
                                {
                        if (DownloadWallpaper(to_wstring(url)))
                        {
                            wprintf(L"SUCCESS????\n");
                            json sendJson = {
                                {"type", "downloaded-wallpaper"},
                                {"url", url},
                                {"id", id}};
                            
                            {
                                std::lock_guard<std::mutex> lock(lastNotifMutex);
                                auto now = std::chrono::steady_clock::now();
                                if (now - lastNotif >= std::chrono::seconds(5))
                                {
                                    ShowTrayNotification(L"Mod successfully installed!", L"Go to your library tab to view it and set it as your wallpaper.");
                                    lastNotif = now;
                                }
                            }

                            std::wstring message = to_wstring(sendJson.dump());
                            PostMessage(app_hwnd, WM_USER + 5, 0, (LPARAM) new std::wstring(message));
                            message = IterateWallpapersAsJsonString();
                            PostMessage(app_hwnd, WM_USER + 5, 0, (LPARAM) new std::wstring(message));
                        }
                        else
                            RaiseErrorBox(L"Download failed", L"Please try again."); })
                        .detach();
                }
            }
            else if (type == "send-to-wallpaper")
            {
                if (j.contains("data") && j.contains("monitor-id") &&
                    j["data"].is_object() && j["monitor-id"].is_string())
                {
                    std::string monitorId = j["monitor-id"];
                    DispatchByMonitorId(to_wstring(j["data"].dump()), to_wstring(monitorId));
                }
            }
            else if (type == "restart")
            {
                RestartApp();
            }
            else if (type == "select-folder")
            {
                std::wstring sendJson = SelectFolderAndGetConfigAsJsonString();
                if (!sendJson.empty())
                    DispatchJson(sendJson);
                else
                    RaiseErrorBox(L"Could not open folder", L"Failed to open selected folder. Please try again.");
            }
            else if (type == "request-config")
            {
                if (j.contains("folderPath") && j["folderPath"].is_string())
                {
                    std::string folderPath = j["folderPath"];
                    std::wstring sendJson = GetConfigFromFolderAsJsonString(to_wstring(folderPath), "config-data");
                    if (!sendJson.empty())
                        DispatchJson(sendJson);
                }
            }
            else if (type == "dump-config")
            {
                if (j.contains("configPath") && j["configPath"].is_string() && j.contains("data") && j["data"].is_object())
                {
                    std::string configPath = j["configPath"];
                    DumpConfig(to_wstring(configPath), j["data"]);
                }
            }
            else if (type == "create-wallpaper")
            {
                std::wstring sendJson = SelectFolderToCreateWallpaper();
                if (!sendJson.empty())
                    DispatchJson(sendJson);
                else
                    RaiseErrorBox(L"Failed to initialize", L"Please try again.");
            }
            else if (type == "open-file")
            {
                if (j.contains("path") && j["path"].is_string())
                    OpenFile(j["path"]);
            }
            else if (type == "open-wallpaper-devtools")
            {
                if (j.contains("monitor-id") && j["monitor-id"].is_string())
                {
                    std::string monitorId = j["monitor-id"];
                    MonitorWindow *mw = FindMonitorWindowById(to_wstring(monitorId));
                    if (mw && IsWindow(mw->hwnd))
                        OpenDevTools(mw->hwnd);
                }
            }
            else if (type == "exec")
            {
                if (j.contains("monitor-id") && j["monitor-id"].is_string())
                {
                    std::string monitorId = j["monitor-id"];
                    MonitorWindow *mw = FindMonitorWindowById(to_wstring(monitorId));
                    if (mw && IsWindow(mw->hwnd))
                        HandleJsExec(j, mw->hwnd);
                }
            }
        }
        else
        { // API
            printf("RECIEVED API MESSAGE: %ws\n", msg.c_str());
            if (type == "request")
                HandleRequest(j, hwnd);
            else if (type == "subscribe" || type == "unsubscribe")
                HandleSubscription(j, hwnd, type == "subscribe");
            else if (type == "command")
                HandleCommand(j, hwnd);
        }
    }
    catch (const std::exception &e)
    {
        wprintf(L"EXCEPTION: %S\n", e.what());
    }
    catch (...)
    {
        wprintf(L"UNKNOWN EXCEPTION\n");
    }
}

void WaitForMainWindowAndDispatch(std::wstring message)
{
    if (message.empty())
        return;
    WaitForMainWindowAndCallback([message]()
                                 { PostMessage(app_hwnd, WM_USER + 5, 0, (LPARAM) new std::wstring(message)); });
}

void HandleOnHwndLoadMessage(HWND hwnd)
{
    if (!IsWindow(hwnd))
        return;
    std::wstring monitorId = FindMonitorIdByHwnd(hwnd);
    json msg = {
        {"type", "wallpaper-loaded"},
        {"monitor-id", to_string(monitorId)}};
    std::wstring wjsonString = to_wstring(msg.dump());
    WaitForMainWindowAndDispatch(wjsonString);
}