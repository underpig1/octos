# Changelog

## [Unreleased] - 2026-12-19

### Added
- Silent-to-tray startup via `--startup` flag (`HasStartupArg`, `CreateMainWindow(bool show)`), wired into `AddToStartup()` and `OctosSetup.iss`.
- `.gitattributes` and `CHANGELOG.md` for repository hygiene.

### Changed
- Defaulted `Pref::EnableSandboxing` to `true` and fixed the inverted `--no-sandbox` condition in `WebView.cpp`.
- Replaced detached watchdog thread holding raw `&mw` with a UI-thread timer map in `Watchdog.cpp`.
- Replaced manual JSON string building in `IterateWallpapersAsJsonString` and `RaiseErrorBox` with `nlohmann::json`.
- Removed `[UninstallDelete]` from `OctosSetup.iss` so uninstalling preserves `{localappdata}\Octos`.
- Updated `.gitignore` to exclude `.env*` and `*.log`.

### Fixed
- Path traversal / zip-slip separator check and 256 MB entry-size cap in `ExtractZip`.
- Validation for `open-external-link`, `open-folder`, `DownloadWallpaper`, `DumpConfig`, `RemoveWallpaper`, and `OpenFile`.
- Null checks for `data`, `g_dcompDevice`, `FindMonitorWindowById`, `ms[0]`, and `get_Source`.
- `lastNotif` thread synchronization in `Bridge.cpp`.
- Duplicate `requestId.is_string()` check (now validates `requestType`) and `CoTaskMemFree(uri)` leak in `API.cpp`.
- Memory/COM leaks in `GetAppLocalDir`, `SelectAndInstallWallpaper`, `ReattachMainWindow`, and `ParseCommandLineArgs`.
- `LoadAndHandleAppPrefs()` now calls `AddToStartup()` when `Pref::RunOnStartup` is `true`.
- Removed dead `|| false` in `API.cpp`, dead `result != NULL` branch in `Bridge.cpp`, and stray semicolon in `Storage.cpp`.
