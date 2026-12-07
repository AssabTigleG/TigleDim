1. Never include C++ STL headers (`<string>`, `<vector>`, `<filesystem>`) or enable `/EHsc` or `/GR` in TigleDim source files.
2. Never link against CRT libraries (`libcmt`, `msvcrt`) or `delayimp.lib` when `/NODEFAULTLIB` is configured.
3. Never issue synchronous DDC/CI `SetMonitorBrightness` or `SetMonitorContrast` calls on every `WM_MOUSEMOVE` without timer coalescing.
4. Never define unprefixed ALL_CAPS constants that collide with `<windows.h>` macros such as `MAX_MONITORS`.
5. Never call `TrackPopupMenu` without a preceding `SetForegroundWindow(hwnd)` and a trailing `PostMessageW(hwnd, WM_NULL, 0, 0)`.
6. Never use ad-hoc shell scripts (`sed`, `python -c`, PowerShell `-replace`) to modify source files; use `edit_file` or `write_file`.
7. Never use floating-point math in `SetDeviceGammaRamp` calculations under `/NODEFAULTLIB`; use integer fixed-point scaling.
