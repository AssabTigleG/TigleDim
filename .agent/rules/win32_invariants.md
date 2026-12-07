# TigleDim Win32 & Zero-CRT Invariants

1. **Zero-CRT Compilation**: Compile with `/O1 /Oi /GS- /GR- /GL /Gy /NODEFAULTLIB /ENTRY:wWinMainCRTStartup` (`src/crt_stubs.cpp` compiled without `/GL`) and link only OS DLLs (`kernel32`, `user32`, `gdi32`, `dxva2`, `shell32`, `advapi32`).
2. **Monitor Backends**: Support external DDC/CI displays via `dxva2.dll`, internal laptop panels via `\\.\LCD` (`DeviceIoControl`), and universal color warmth via `SetDeviceGammaRamp` (reset on GUI exit), refreshing handles on `WM_DISPLAYCHANGE` and `WM_POWERBROADCAST`.
3. **Non-Blocking Flyout**: Coalesce slider DDC/CI writes on a 35 ms `SetTimer`, flush on `WM_LBUTTONUP` / `WA_INACTIVE`, and read `AppsUseLightTheme` on open.
4. **Resource & Idle Budget**: Keep the main loop blocking on `GetMessageW` (0% idle CPU), trim working set after startup (`SetProcessWorkingSetSize(-1, -1)`), and keep binary imports free of CRT DLLs.
5. **Config Persistence**: Persist `SyncAll`, `LinkBoth`, `ShowContrast`, `ShowWarmth`, `Step`, and `ContrastStep` to `TigleDim.ini` via `SaveConfigBool` and `SaveConfigInt`.
