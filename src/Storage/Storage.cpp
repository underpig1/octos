#include <Shlwapi.h>
#include <vector>
#include <shlobj.h>
#include <shobjidl.h>
#include <comdef.h>
#include <iostream>
#include <fstream>
#include <cwctype>
#include <urlmon.h>
#include <winrt/Windows.Storage.h>

#include "Storage.h"
#include "../Bridge/Bridge.h"
#include "../main.h"
#include "../TrayIcon/TrayIcon.h"

std::vector<ConfigParams> g_allParams;

std::wstring to_wstring(const std::string &utf8str)
{
    if (utf8str.empty())
        return L"";
    int sizeNeeded = MultiByteToWideChar(CP_UTF8, 0, utf8str.data(), static_cast<int>(utf8str.size()), nullptr, 0);
    if (sizeNeeded <= 0)
        return L"";
    std::wstring result(sizeNeeded, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8str.data(), static_cast<int>(utf8str.size()), result.data(), sizeNeeded);
    return result;
}

std::string to_string(const std::wstring &utf16str)
{
    if (utf16str.empty())
        return "";
    int sizeNeeded = WideCharToMultiByte(CP_UTF8, 0, utf16str.data(), static_cast<int>(utf16str.size()), nullptr, 0, nullptr, nullptr);
    if (sizeNeeded <= 0)
        return "";
    std::string result(sizeNeeded, '\0');
    WideCharToMultiByte(CP_UTF8, 0, utf16str.data(), static_cast<int>(utf16str.size()), result.data(), sizeNeeded, nullptr, nullptr);
    return result;
}

std::wstring GetAppPath()
{
    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    PathRemoveFileSpecW(exePath);
    return std::wstring(exePath);
}

std::wstring NormalizePath(std::wstring path)
{
    for (auto &ch : path)
        if (ch == L'/')
            ch = L'\\';
    return path;
}

std::wstring CombinePaths(std::wstring firstPath, std::wstring secondPath)
{
    return NormalizePath(firstPath + L"\\" + secondPath);
}

std::wstring AddFileScheme(std::wstring path)
{
    for (auto &ch : path)
        if (ch == L'\\')
            ch = L'/';
    return L"file:///" + path;
}

std::wstring ResolvePath(std::wstring relativePath, bool includeFileScheme)
{
    std::wstring exePath = GetAppPath();
    std::wstring fullPath = CombinePaths(exePath, relativePath);
    std::wstring url = fullPath;
    if (includeFileScheme)
        url = AddFileScheme(fullPath);
    return url;
}

#include <appmodel.h>

fs::path GetAppLocalDir()
{
    // auto localFolder = winrt::Windows::Storage::ApplicationData::Current().LocalFolder();
    // return localFolder.Path().c_str();

    UINT32 length = 0;
    LONG rc = GetCurrentPackageFullName(&length, nullptr);
    if (rc == APPMODEL_ERROR_NO_PACKAGE)
    {
        wchar_t appDataPath[MAX_PATH] = {0};
        if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, appDataPath)))
            return L"";
        return fs::path(appDataPath) / L"Octos";
    }
    else
    {
        std::vector<wchar_t> buffer(length);
        if (GetCurrentPackageFullName(&length, buffer.data()) == ERROR_SUCCESS)
        {
            wchar_t path[MAX_PATH];
            if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, path)))
            {
                return fs::path(path) / L"Packages" / buffer.data() / L"LocalState";
            }
        }
    }
    return L"";
}

void CopyInitialWallpapers()
{
    std::thread([]()
                {
    fs::path wallpapers = GetWallpapersDir();
        fs::path initialWallpapers = fs::path(GetAppPath()) / L"wallpapers";
        fs::copy(initialWallpapers, wallpapers, fs::copy_options::recursive | fs::copy_options::skip_existing);
        std::wstring message = IterateWallpapersAsJsonString();
        WaitForMainWindowAndDispatch(message); })
        .detach();
}

std::wstring GetWallpapersDir()
{
    fs::path appLocal = GetAppLocalDir();
    if (appLocal.empty())
        return L"";
    fs::path path = appLocal / L"wallpapers";
    if (!fs::exists(path))
    {
        fs::create_directories(path);
        CopyInitialWallpapers();
    }
    return path.wstring();

    // std::wstring path = ResolvePath(L"wallpapers");
    // fs::create_directories(path);
    // return path;
}

std::wstring GetTempDir()
{
    wchar_t tempPath[MAX_PATH];
    DWORD len = GetTempPathW(MAX_PATH, tempPath);
    if (len == 0 || len > MAX_PATH)
        return L"";
    return std::wstring(tempPath);
}

std::wstring GetWebViewDir()
{
    // std::wstring path = ResolvePath(L"WebView2UserData");
    // fs::create_directories(path);
    // return path;

    // fs::path appLocal = GetAppLocalDir();
    // if (appLocal.empty()) return L"";
    // fs::path path = appLocal / L"WebView2UserData";
    // fs::create_directories(path);
    // return path.wstring();

    fs::path temp = GetTempDir();
    if (temp.empty())
        return L"";
    fs::path path = temp / L"WebView2UserData";
    fs::create_directories(path);
    return path.wstring();
}

std::wstring GetUIDir()
{
    return ResolvePath(L"app");
}

std::wstring GetPrefsPath()
{
    // return ResolvePath(L"preferences.json");

    fs::path appLocal = GetAppLocalDir();
    if (appLocal.empty())
        return L"";
    fs::path path = appLocal / L"preferences.json";
    fs::create_directories(appLocal);
    return path.wstring();
}

#include <miniz/miniz.h>
#include <fstream>
#include <cwctype>

bool ExtractZip(const std::wstring &zipPath, const std::wstring &destFolder)
{
    std::string zipUtf8 = to_string(zipPath);
    std::string destUtf8 = to_string(destFolder);
    mz_zip_archive zipArchive;
    memset(&zipArchive, 0, sizeof(zipArchive));
    if (!mz_zip_reader_init_file(&zipArchive, zipUtf8.c_str(), 0))
    {
        return false;
    }
    mz_uint numFiles = mz_zip_reader_get_num_files(&zipArchive);
    fs::create_directories(destFolder);
    constexpr mz_uint64 kMaxEntryBytes = 256ULL * 1024ULL * 1024ULL;
    constexpr mz_uint64 kMaxArchiveBytes = 512ULL * 1024ULL * 1024ULL;
    mz_uint64 totalExtracted = 0;
    for (mz_uint i = 0; i < numFiles; ++i)
    {
        mz_zip_archive_file_stat fileStat;
        if (!mz_zip_reader_file_stat(&zipArchive, i, &fileStat))
            continue;
        std::string filename(fileStat.m_filename);
        fs::path outPath = (fs::path(destFolder) / filename).lexically_normal();
        fs::path destNorm = fs::path(destFolder).lexically_normal();
        std::wstring normStr = outPath.wstring();
        std::wstring destStr = destNorm.wstring();
        if (!destStr.empty() && destStr.back() != L'\\' && destStr.back() != L'/')
            destStr += L'\\';
        if (normStr.size() < destStr.size() || normStr.compare(0, destStr.size(), destStr) != 0)
            continue;
        fs::create_directories(outPath.parent_path());
        if (fileStat.m_uncomp_size > kMaxEntryBytes ||
            fileStat.m_uncomp_size > kMaxArchiveBytes - totalExtracted)
        {
            mz_zip_reader_end(&zipArchive);
            return false;
        }
        totalExtracted += fileStat.m_uncomp_size;
        size_t uncompressedSize = static_cast<size_t>(fileStat.m_uncomp_size);
        if (uncompressedSize == 0)
        {
            std::ofstream ofs(outPath, std::ios::binary);
            continue;
        }
        std::vector<char> buffer(uncompressedSize);
        if (!mz_zip_reader_extract_to_mem(&zipArchive, i, buffer.data(), uncompressedSize, 0))
            continue;
        std::ofstream ofs(outPath, std::ios::binary);
        ofs.write(buffer.data(), buffer.size());
    }
    mz_zip_reader_end(&zipArchive);
    return true;
}

bool InstallWallpaper(const std::wstring &zipPath)
{
    wprintf(L"[Storage] Installing from: %ws\n", zipPath.c_str());
    if (fs::exists(zipPath) && fs::path(zipPath).extension() == L".zip")
    {
        std::wstring destFolder = (GetWallpapersDir() / fs::path(zipPath).stem()).wstring();
        fs::create_directories(destFolder);
        wprintf(L"[Storage] Unzipping\n");
        bool success = ExtractZip(zipPath, destFolder);
        if (success)
        {
            wprintf(L"[Storage] Unzipped successfully\n");
            // flatten if only one folder at top level
            size_t count = 0;
            fs::directory_entry sourceFolder;
            for (const auto &entry : fs::directory_iterator(destFolder))
            {
                ++count;
                if (count > 1)
                    break;
                sourceFolder = entry;
            }
            if (count == 1 && sourceFolder.is_directory())
            {
                for (const auto &entry : fs::recursive_directory_iterator(sourceFolder))
                {
                    fs::path relative = fs::relative(entry.path(), sourceFolder);
                    fs::path newPath = fs::path(destFolder) / relative;

                    if (entry.is_directory())
                    {
                        fs::create_directories(newPath);
                    }
                    else if (entry.is_regular_file())
                    {
                        fs::create_directories(newPath.parent_path());
                        fs::copy_file(entry.path(), newPath, fs::copy_options::overwrite_existing);
                    }
                }
                fs::remove_all(sourceFolder);
            }
        }
        return success;
    }
    wprintf(L"[Storage] Unsupported input path: not a .zip or directory\n");
    return false;
}

bool DownloadWallpaper(const std::wstring url)
{
    if (url.rfind(L"http://", 0) != 0 && url.rfind(L"https://", 0) != 0)
        return false;
    bool result = false;
    wchar_t tempPath[MAX_PATH];
    DWORD pathLen = GetTempPathW(MAX_PATH, tempPath);
    if (pathLen == 0 || pathLen >= MAX_PATH)
        return false;
    std::wstring cleanUrl = url.substr(0, url.find_first_of(L"?#"));
    fs::path filename = fs::path(cleanUrl).filename();
    if (filename.empty() || filename.extension() != L".zip")
        return false;
    fs::path zipPath = fs::path(tempPath) / filename;
    wprintf(L"DOWNLOADING WALLPAPER %ws %ws\n", zipPath.c_str(), url.c_str());
    HRESULT hr = URLDownloadToFileW(nullptr, url.c_str(), zipPath.c_str(), 0, nullptr);
    if (SUCCEEDED(hr))
    {
        wprintf(L"DOWNLOADED WALLPAPER %ws\n", zipPath.c_str());
        if (fs::exists(zipPath))
        {
            result = InstallWallpaper(zipPath);
            fs::remove(zipPath);
        }
    }
    else
        result = false;
    return result;
}

bool ReadJsonFile(const fs::path &filePath, json &out)
{
    if (!fs::exists(filePath))
        return false;
    std::ifstream inFile(filePath);
    if (!inFile.is_open())
        return false;
    try
    {
        inFile >> out;
        return true;
    }
    catch (const json::parse_error &e)
    {
        return false;
    }
}

std::wstring ToVirtualFolderPath(std::wstring folderName, std::wstring relativePath)
{
    std::wstring path = fs::path(L"https://local.octos") / folderName / relativePath;
    for (auto &ch : path)
        if (ch == L'\\')
            ch = L'/';
    return path;
}

ConfigParams ReadConfig(fs::path path, bool toVirtual = true)
{
    json j;
    ConfigParams params;
    if (ReadJsonFile(path, j))
    {
        std::string author = j.value("author", "");
        std::string name = j.value("name", "");
        std::string description = j.value("description", "");
        std::string authorsite = j.value("authorsite", "");
        params.author = to_wstring(author);
        params.name = to_wstring(name);
        params.description = to_wstring(description);
        params.authorsite = to_wstring(authorsite);

        std::wstring folderName = path.parent_path().filename();
        if (j.contains("image"))
        {
            std::string image = j.value("image", "");
            std::wstring imagePath = path.parent_path() / NormalizePath(to_wstring(image));
            if (fs::exists(imagePath))
            {
                if (toVirtual)
                    params.imagePath = ToVirtualFolderPath(folderName, to_wstring(image));
                else
                    params.imagePath = AddFileScheme(imagePath);
            }
        }
        if (j.contains("entry"))
        {
            std::string entryPath = j.value("entry", "");
            if (entryPath.rfind("http://", 0) == 0 || entryPath.rfind("https://", 0) == 0)
                params.entryPath = to_wstring(entryPath);
            else
            {
                std::wstring normalEntryPath = path.parent_path() / NormalizePath(to_wstring(entryPath));
                if (fs::exists(normalEntryPath))
                {
                    if (toVirtual)
                        params.entryPath = ToVirtualFolderPath(folderName, to_wstring(entryPath));
                    else
                        params.entryPath = AddFileScheme(normalEntryPath);
                }
            }
        }
        if (j.contains("options") && j["options"].is_object())
        {
            std::string options = j["options"].dump();
            params.options = to_wstring(options);
        }
        else if (j.contains("prefs") && j["prefs"].is_object())
        {
            std::string options = j["prefs"].dump();
            params.options = to_wstring(options);
        }
        return params;
    }
    return params;
}

fs::path GetFolderConfigPath(fs::directory_entry path)
{
    fs::path configPath = path.path() / L"octos.json";
    if (!fs::exists(configPath))
        configPath = path.path() / L"mod.json";
    return configPath;
}

json GetRawFolderConfig(fs::directory_entry path)
{
    fs::path configPath = GetFolderConfigPath(path);
    if (fs::exists(configPath))
    {
        json j;
        if (ReadJsonFile(configPath, j))
        {
            return j;
        }
    }
    return json{};
}

void DumpJson(const fs::path path, const json j)
{
    if (!fs::is_directory(path) && path.extension().wstring() == L".json")
    {
        std::ofstream out(path);
        if (!out)
            return;
        out << j.dump();
    }
}

void DumpConfig(std::wstring path, json data)
{
    fs::path p = fs::path(path).lexically_normal();
    std::wstring name = p.filename().wstring();
    if (name != L"octos.json" && name != L"mod.json")
        return;
    DumpJson(p, data);
}

ConfigParams GetFolderConfigParams(fs::directory_entry path, bool toVirtual)
{
    std::wstring name = path.path().filename().wstring();
    ConfigParams params;
    fs::path configPath = GetFolderConfigPath(path);
    if (fs::exists(configPath))
    {
        params = ReadConfig(configPath, toVirtual);
        params.configPath = configPath.wstring();
    }
    if (params.name.empty())
        params.name = name;
    else
        name = params.name;
    if (params.entryPath.empty())
    {
        std::wstring entryCandidate = L"";
        for (const auto &file : fs::directory_iterator(path))
        {
            if (file.is_regular_file())
            {
                if (file.path().extension() == L".html")
                {
                    bool isIndex = file.path().filename() == L"index.html";
                    if (entryCandidate.empty() || isIndex)
                        entryCandidate = file.path().filename().wstring();
                    if (isIndex)
                        break;
                }
            }
        }
        if (entryCandidate.empty())
            params.entryPath = L"";
        else
        {
            if (toVirtual)
                params.entryPath = ToVirtualFolderPath(fs::path(path).filename(), entryCandidate);
            else
                params.entryPath = AddFileScheme(fs::path(path) / NormalizePath(entryCandidate));
        }

        wprintf(L"\n--- ConfigParams ---\n");
        wprintf(L"Author      : %s\n", params.author.c_str());
        wprintf(L"Name        : %s\n", params.name.c_str());
        wprintf(L"Description : %s\n", params.description.c_str());
        wprintf(L"Folder Path : %s\n", params.folderPath.c_str());
        wprintf(L"Config Path : %s\n", params.configPath.c_str());
        wprintf(L"Image Path  : %s\n", params.imagePath.c_str());
        wprintf(L"Entry Path  : %s\n", params.entryPath.c_str());
        wprintf(L"Options     : %s\n", params.options.c_str());
        wprintf(L"---------------------\n");
    }
    params.folderPath = path.path().wstring();
    return params;
}

std::vector<ConfigParams> IterateWallpapersDir()
{
    wprintf(L"\nTERATING WALLPAPERS\n\n");
    std::vector<ConfigParams> allParams;
    std::wstring path = GetWallpapersDir();
    if (!path.empty())
        for (const auto &entry : fs::directory_iterator(path))
        {
            if (entry.is_directory())
            {
                ConfigParams params = GetFolderConfigParams(entry);
                if (!params.entryPath.empty())
                    allParams.push_back(params);
            }
        }
    g_allParams = allParams;
    return allParams;
}

std::wstring ParamsAsJsonString(ConfigParams p)
{
    json j = {
        {"author", to_string(p.author)},
        {"name", to_string(p.name)},
        {"description", to_string(p.description)},
        {"folderPath", to_string(p.folderPath)},
        {"imagePath", to_string(p.imagePath)},
        {"configPath", to_string(p.configPath)},
        {"entryPath", to_string(p.entryPath)},
        {"authorsite", to_string(p.authorsite)},
        {"options", p.options.empty() ? "" : json::parse(to_string(p.options))}};
    std::string dump = j.dump();
    // wprintf(L"DUMP %hs\n", dump.c_str());
    return to_wstring(dump);
}

std::wstring IterateWallpapersAsJsonString()
{
    json arr = json::array();
    std::vector<ConfigParams> allParams = IterateWallpapersDir();
    for (auto &p : allParams)
    {
        arr.push_back(json::parse(to_string(ParamsAsJsonString(p))));
    }
    json payload = {
        {"type", "wallpaper-data"},
        {"data", arr}};
    std::wstring jsonString = to_wstring(payload.dump());
    wprintf(L"%s", jsonString.c_str());
    return jsonString;
}

std::wstring SelectFolder()
{
    std::wstring result = L"";
    IFileOpenDialog *pFileOpen = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, NULL, CLSCTX_ALL,
                                  IID_IFileOpenDialog, reinterpret_cast<void **>(&pFileOpen));
    if (SUCCEEDED(hr))
    {
        pFileOpen->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
        HRESULT hr = pFileOpen->Show(NULL);
        if (SUCCEEDED(hr))
        {
            IShellItem *pItem;
            if (SUCCEEDED(pFileOpen->GetResult(&pItem)))
            {
                PWSTR pszFilePath = nullptr;
                if (SUCCEEDED(pItem->GetDisplayName(SIGDN_FILESYSPATH, &pszFilePath)))
                {
                    result = pszFilePath;
                    CoTaskMemFree(pszFilePath);
                }
                pItem->Release();
            }
        }
        pFileOpen->Release();
    }
    return result;
}

std::wstring SelectFolderAndGetConfigAsJsonString()
{
    std::wstring result = SelectFolder();
    if (!result.empty())
    {
        fs::path dirPath = result;
        if (fs::exists(dirPath) && fs::is_directory(dirPath))
        {
            return GetConfigFromFolderAsJsonString(dirPath);
        }
    }
    return L"";
}

bool CreateNewWallpaper(fs::path dirPath)
{
    fs::path newConfigPath = dirPath / L"octos.json";
    fs::path newEntryPath = dirPath / L"index.html";

    if (!fs::exists(newConfigPath))
    {
        std::wstring name = dirPath.filename();
        json newConfig = {
            {"name", to_string(name)},
            {"entry", to_string(fs::relative(newEntryPath, dirPath))}};
        DumpConfig(newConfigPath, newConfig);
    }

    if (!fs::exists(newEntryPath))
    {
        std::ofstream file(newEntryPath);
        if (!file.is_open())
            return false;
        file << "<!DOCTYPE html>\n";
        file << "<html lang=\"en\">\n";
        file << "<head>\n";
        file << "  <meta charset=\"UTF-8\">\n";
        file << "  <title>My Mod</title>\n";
        file << "  <style>html, body { margin: 0; user-select: none; width: 100%; height: 100%; background-color: #e52e2e; overflow: hidden; text-align: center; align-content: center; font-family: \"Segoe UI\"; color: white;}</style>\n";
        file << "</head>\n";
        file << "<body>\n";
        file << "  <h1>Hello, world!</h1>\n";
        file << "  <h3>You can edit me at " + to_string(dirPath) + "</h3>\n";
        file << "</body>\n";
        file << "</html>\n";
        file.close();
    }

    return true;
}

std::wstring SelectFolderToCreateWallpaper()
{
    std::wstring result = SelectFolder();
    if (!result.empty())
    {
        fs::path dirPath = result;
        if (fs::exists(dirPath) && fs::is_directory(dirPath))
        {
            CreateNewWallpaper(dirPath);
            return GetConfigFromFolderAsJsonString(dirPath);
        }
    }
    return L"";
}

std::wstring GetConfigFromFolderAsJsonString(std::wstring dirPath, std::string type)
{
    if (fs::exists(dirPath) && fs::is_directory(dirPath))
    {
        ConfigParams params = GetFolderConfigParams(fs::directory_entry(dirPath));
        json sendJson = {
            {"type", type},
            {"data", json::parse(ParamsAsJsonString(params))}};
        sendJson["data"]["config"] = GetRawFolderConfig(fs::directory_entry(dirPath));
        std::wstring jsonString = to_wstring(sendJson.dump());
        return jsonString;
    }
    return L"";
}

bool SelectAndInstallWallpaper()
{
    std::wstring result;
    IFileOpenDialog *pFileOpen = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, NULL, CLSCTX_ALL,
                                  IID_IFileOpenDialog, reinterpret_cast<void **>(&pFileOpen));
    if (SUCCEEDED(hr))
    {
        COMDLG_FILTERSPEC zipFilter[] = {
            {L"ZIP Archives", L"*.zip"},
            {L"All Files", L"*.*"}};
        pFileOpen->SetFileTypes(ARRAYSIZE(zipFilter), zipFilter);
        pFileOpen->SetOptions(FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_FILEMUSTEXIST);

        HRESULT hr = pFileOpen->Show(NULL);
        if (SUCCEEDED(hr))
        {
            IShellItem *pItem;
            if (SUCCEEDED(pFileOpen->GetResult(&pItem)))
            {
                PWSTR pszFilePath = nullptr;
                if (SUCCEEDED(pItem->GetDisplayName(SIGDN_FILESYSPATH, &pszFilePath)))
                {
                    result = pszFilePath;
                    CoTaskMemFree(pszFilePath);
                }
                pItem->Release();
            }
        }
        else if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED))
        {
            pFileOpen->Release();
            return false;
        }
        pFileOpen->Release();
    }
    bool succeeded = false;
    if (!result.empty())
    {
        fs::path filePath = result;
        if (fs::exists(filePath) && filePath.extension() == L".zip")
            succeeded = InstallWallpaper(filePath);
    }
    return succeeded;
}

void RemoveWallpaper(std::wstring folderPath)
{
    std::error_code ec;
    fs::path base = fs::weakly_canonical(GetWallpapersDir(), ec);
    if (ec || base.empty())
    {
        RaiseErrorBox(L"Failed to uninstall", L"Please try again.");
        return;
    }
    fs::path target = fs::weakly_canonical(folderPath, ec);
    if (ec)
    {
        RaiseErrorBox(L"Failed to uninstall", L"Please try again.");
        return;
    }
    std::wstring baseStr = base.wstring();
    if (!baseStr.empty() && baseStr.back() != L'\\' && baseStr.back() != L'/')
        baseStr += L'\\';
    std::wstring targetStr = target.wstring();
    if (targetStr.size() <= baseStr.size() || targetStr.compare(0, baseStr.size(), baseStr) != 0)
    {
        RaiseErrorBox(L"Failed to uninstall", L"Invalid wallpaper path.");
        return;
    }
    fs::remove_all(target, ec);
    if (ec)
        RaiseErrorBox(L"Failed to uninstall", L"Please try again.");
}

json LoadPrefs()
{
    const fs::path prefsPath = GetPrefsPath();
    if (fs::exists(prefsPath))
    {
        std::ifstream in(prefsPath);
        if (!in)
            return json{};
        try
        {
            json prefs;
            in >> prefs;
            return prefs;
        }
        catch (const json::parse_error &)
        {
            return json{};
        }
    }
    return json{};
}

std::wstring LoadPrefsAsJsonString()
{
    json prefs = LoadPrefs();
    return L"{\"type\":\"prefs\",\"data\":" + to_wstring(prefs.dump()) + L"}";
}

void HandlePrefsChange(const json prefs)
{
    if (prefs.contains("appOptions") && prefs["appOptions"].is_object())
    {
        const auto &appOptions = prefs["appOptions"];
        auto setPrefOnChange = [&](const char *key, Pref prefId, std::function<void(bool result)> onChanged = {})
        {
            if (appOptions.contains(key) && appOptions[key].is_boolean())
            {
                bool value = appOptions[key];
                if (GetPref(prefId) != value)
                {
                    SetPref(prefId, value);
                    if (onChanged)
                        onChanged(value);
                }
            }
        };
        setPrefOnChange("disableMouseInput", Pref::DisableMouseInput);
        setPrefOnChange("memorySaver", Pref::MemorySaver);
        setPrefOnChange("enableGPU", Pref::EnableGPU);
        setPrefOnChange("runOnStartup", Pref::RunOnStartup, [](bool result)
                        {
            if (result) AddToStartup();
            else RemoveFromStartup(); });
        setPrefOnChange("enableSandboxing", Pref::EnableSandboxing);
        setPrefOnChange("allowNotifs", Pref::AllowNotifs);
    }
}

void DumpPrefs(const json prefs)
{
    const fs::path prefsPath = GetPrefsPath();
    wprintf(L"\n*** DUMPING PREFS TO %ws\n", prefsPath.c_str());
    wprintf(L"\n*** PREFS ARE %hs\n", prefs.dump().c_str());
    DumpJson(prefsPath, prefs);
    HandlePrefsChange(prefs);
}

void LoadAndHandleAppPrefs()
{
    json prefs = LoadPrefs();
    wprintf(L"prefs %hs", prefs.dump().c_str());
    if (!prefs.empty())
        HandlePrefsChange(prefs);
    if (GetPref(Pref::RunOnStartup))
        AddToStartup();
}

void OpenFile(std::string path)
{
    std::error_code ec;
    fs::path p(path);
    if (!fs::is_regular_file(p, ec))
        return;
    std::wstring ext = p.extension().wstring();
    for (auto &ch : ext)
        ch = towlower(ch);
    if (ext == L".exe" || ext == L".bat" || ext == L".cmd" || ext == L".ps1" ||
        ext == L".vbs" || ext == L".msi" || ext == L".scr" || ext == L".com")
        return;
    ShellExecuteA(NULL, "open", path.c_str(), NULL, NULL, SW_SHOWDEFAULT);
}