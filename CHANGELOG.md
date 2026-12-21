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
- Hardened GitHub Actions workflows with explicit `permissions`, `concurrency`, `actions/checkout@v4`, `setup-node@v4`, `npm ci`, tag-gated `npm publish`, manual `upload-artifact@v4`, and `generate_release_notes: true`.
- Versioned release asset filenames (`OctosSetup-v<version>.exe` / `.msixbundle`) in `.github/workflows/release.yml`.
- Portable `Octos-v<version>-win64.zip` archive in `.github/workflows/release.yml` (closes #5).
- Keyboard event forwarding via `WH_KEYBOARD_LL` + `ToUnicode` + JSON-escaped `ExecuteScript` supporting `input`, `textarea`, and `contenteditable` typing while leaving OS shortcuts intact (closes #12, #14, #7).
- Uninstall now removes `{localappdata}\Octos\preferences.json` while preserving user `wallpapers\` (addresses #3).
- Replaced deprecated `std::wstring_convert` with Win32 `MultiByteToWideChar` / `WideCharToMultiByte` in `Storage.cpp`.
- Added `.github/dependabot.yml` for weekly `npm` and `github-actions` updates.
- Ran `npm audit fix --package-lock-only` (15 → 4 devDependency vulnerabilities; 0 critical).
- Restored `img/white-arrow-down.png`, `img/white-checkmark.png`, and `white-space` properties corrupted during CSS tokenization.
- Removed duplicate `padding: 0` override on `button` (keeping `#set-wallpaper` split-button flush) and added hover transition in `assets/app/styles.css`.
- Removed `--allow-file-access-from-files` from `WebView.cpp` (wallpapers already use `https://local.octos/`).
- Added 512 MB total archive extraction cap in `ExtractZip` (`Storage.cpp`).
- Pointed `release.yml` `body_path` to `./CHANGELOG.md` and copied (instead of moved) `OctosSetup.exe` so both versioned and `README.md` unversioned links work.
- Fixed minimize/maximize/restore window handling: added `WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX`, clamped maximized `WM_NCCALCSIZE` to monitor `rcWork`, removed recursive `ShowWindow(SW_RESTORE)` from `WM_SIZE`, and handled `SIZE_MINIMIZED`/`SIZE_MAXIMIZED`/`SIZE_RESTORED` for `app_hwnd` only.
- Added silent OTA auto-updater: checks `releases/latest`, prompts via modal, downloads `OctosSetup-v*.exe` from GitHub only, verifies SHA-256 in constant time via CryptoAPI, runs `/SILENT /CLOSEAPPLICATIONS /RESTARTAPPLICATIONS`, and injects `OCTOS_VERSION` in `release.yml`.
- Fixed `app_hwnd` getting stuck on the loading icon: reset `g_appHwndAttached` on WebView2 attach failure, set `data->loaded = true` + `InvalidateRect` on attach, and retry `AttachWebViewController` in `ReattachMainWindow()` when already visible.
- Added hover states to `.nav-item` and `.action-icon` and aligned `.nav-highlight` step (`52px` → `54px`) to match `42px` + `12px` spacing in `assets/app/styles.css`.
- Added `PrepareToInstall` in `OctosSetup.iss` to automatically terminate running `Octos.exe` before updating files.
- Improved tray UX: left-click opens Octos, right-click opens menu with bold **Open**, version tooltip (`Octos v<version>`), **Reload wallpapers**, **Open mods folder**, and **Check for updates**.
- Added native tray checkbox toggles for **Pause wallpaper** and a **Preferences** submenu (**Run on startup**, **Disable mouse input**, **Allow notifications**).
- Styled `.checkbox-input` checkboxes as animated pill toggle switches in `assets/app/styles.css`.
- Fixed Settings scrollbar position (moved `max-width: 640px` to `.settings-main > *` so `#settings-scrollbox` spans full width) and cleaned up `hr` (`width: 100%`, hairline border).
- Synced maximize/restore button state (`window-state` event from `Bridge.cpp` / `WM_SIZE`) with a crisp CSS restore double-square icon and dynamic `aria-label`.
- Made the bottom-left footer logo clickable (`showAboutModal()`): shows version tooltip + About modal with manual update check and hover opacity feedback.

### Fixed
- Path traversal / zip-slip separator check and 256 MB entry-size cap in `ExtractZip`.
- Validation for `open-external-link`, `open-folder`, `DownloadWallpaper`, `DumpConfig`, `RemoveWallpaper`, and `OpenFile`.
- Null checks for `data`, `g_dcompDevice`, `FindMonitorWindowById`, `ms[0]`, and `get_Source`.
- `lastNotif` thread synchronization in `Bridge.cpp`.
- Duplicate `requestId.is_string()` check (now validates `requestType`) and `CoTaskMemFree(uri)` leak in `API.cpp`.
- Memory/COM leaks in `GetAppLocalDir`, `SelectAndInstallWallpaper`, `ReattachMainWindow`, and `ParseCommandLineArgs`.
- `LoadAndHandleAppPrefs()` now calls `AddToStartup()` when `Pref::RunOnStartup` is `true`.
- Removed dead `|| false` in `API.cpp`, dead `result != NULL` branch in `Bridge.cpp`, and stray semicolon in `Storage.cpp`.
- `RemoveAudioSubscription` race condition, IEEE float vs PCM16 conversion, and `AUDCLNT_BUFFERFLAGS_SILENT` handling in `Audio.cpp`.
- Null HWND guards before `GetClassNameW`, dead branch removal, and `KeyboardEventProc` hook handle / `GetCursorPos` fixes in `Event.cpp`.
- `g_initializing` reset on failure, trailing NUL trim in `Base64Encode`, and 10 MB thumbnail cap in `Media.cpp`.
- Consistent `super._off()` calls in `MonitorBridge.js` and `UserOptions.js`.
- `UnsubscribeToSessionChange` wrong event (`CurrentSessionChanged`), null `session`/`oldSession` guards, 32-bit overflow in `SetPlaybackPosition`, `mediaSubsMutex` locking, and `double` return type for `GetMediaPlaybackRate` in `Media.cpp`.
- Synced `enableSandboxing` (`true`) and `allowNotifs` defaults across `index.html`/`index.js`, cloned `appOptionsDefaults`, escaped `exec` values with `JSON.stringify`, added null guards in `index.js`, and rejected missing WebView2 bridge in `Interface._request()`.
- Restored saved wallpapers directly in C++ (`RestoreSavedWallpapers`) so `--startup` loads them without opening the UI; guarded `g_webviewEnvironment` and `Progman`; switched `WM_RECREATEHWND` to pass `HMONITOR` instead of raw `&mw`; prevented `SetWallpaperVisibility(true)` from showing empty monitors; fixed uninitialized `GetSiblingMonitorIds`.
- Fixed `"recieving"` typo, `justify-content: baseline` CSS bug, added `aria-label`/`alt`/`role="button"`/`tabindex`, `:focus-visible` outlines, and `prefers-reduced-motion` fallback in `assets/app/`.
- Polished card surfaces (8px radius, soft diffuse shadow, bottom gradient scrim, `2px` focus outline), dashed `.upload-card` hover state, Windows-native red Close hover, `.settings-main` spacing, custom scrollbar/selection/caret tokens, and Enter/Space keyboard activation for `role="button"` controls.
- Resolved all 80 Hallmark Floor `sloplint` failures in `assets/app/` (tokenized all colors/fonts, added Hallmark stamp, `overflow-x: clip`, compositor-only `.nav-highlight` `transform` transition, `html.js`-scoped hidden states, `:disabled` styles, and modal placeholder `src`/`alt`).
- Aligned spacing in `assets/app/styles.css` to the 4px scale (0 `REFLEX`), added `text-wrap: balance`, surface `color` pairs, `<meta name="description">`, and typographic quotes/ellipsis (`sloplint: 0 FAIL, 0 REFLEX, 1 WARN` — remaining `WARN F21` is inside a commented-out HTML block).
- Fixed `h1` `line-height: 10px` → `1.2`, `.preview` hover/active scale, invalid `cursor: arrow` → `default`, rigid `button` width → `padding: 0 16px`, and `'Loading preview…'` ellipsis in `assets/app/styles.css`.
- Replaced legacy float-based `.scrollbox`/`.sidebar`/`.card` layout inside `.tab-content` with Flexbox (`align-content: start`, `min-width: 0`).
- Fixed CSS specificity bug where `html.js .tab-content` / `html.js .search` overrode `.active`, leaving all tabs blank at `opacity: 0`.
- Redesigned `.text-input` / `.number-input` controls (flex column, 32px height matching buttons, 1px border, clean hover and non-clipped `:focus-visible` ring).
