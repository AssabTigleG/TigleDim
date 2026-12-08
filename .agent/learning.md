# Learnings

Engineering conventions distilled from TigleDim development and verification. Points are strictly chronological, single-sentence imperatives without categorical subheadings.

## 2026-12-07

1. Prefix Win32-adjacent constants with `k` (e.g. `kMaxMonitors`) instead of uppercase macro-like names (`MAX_MONITORS`) to avoid collisions with `<windows.h>` preprocessor macros.
2. Compile `src/crt_stubs.cpp` without `/GL` and declare `memset`/`memcpy` before `#pragma function(...)` to prevent MSVC `error C2268` and `error C2169` under `/NODEFAULTLIB`.
3. Compile with `/GR-` and avoid C++ STL headers and `/EHsc` so `type_info::`vftable`` and CRT exception machinery are never referenced under `/NODEFAULTLIB`.
4. Coalesce DDC/CI `SetMonitorBrightness` and `SetMonitorContrast` calls behind a 35 ms `SetTimer` during slider drags so slow I2C hardware writes never stall UI painting.
5. Define `IOCTL_VIDEO_QUERY_SUPPORTED_BRIGHTNESS` (`0x125`), `IOCTL_VIDEO_QUERY_DISPLAY_BRIGHTNESS` (`0x126`), and `IOCTL_VIDEO_SET_DISPLAY_BRIGHTNESS` (`0x127`) via `CTL_CODE` with `<winioctl.h>` rather than depending on WDK `<ntddvdeo.h>`.
6. In `/SUBSYSTEM:WINDOWS` binaries with CLI flags, call `AttachConsole(ATTACH_PARENT_PROCESS)` and write UTF-8 via `WideCharToMultiByte` + `WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), ...)` so both consoles and piped shells receive output.
7. Always call `PostMessageW(hwnd, WM_NULL, 0, 0)` immediately after `TrackPopupMenu` so the tray context menu dismisses reliably on outside clicks.
8. Compute `SetDeviceGammaRamp` RGB scales using 64-bit integer fixed-point math (`10000 - 26 * pct` and `10000 - 49 * pct`) so zero floating-point CRT intrinsics are pulled in under `/NODEFAULTLIB`.
9. Always call `ResetAllWarmth(&g_monitors)` in `WM_DESTROY` during GUI daemon exit while leaving warmth applied after single-shot CLI `/warmth` invocations.
10. Stop any running `TigleDim.exe` instance before running `build.bat` so `link.exe` does not fail with `LNK1104` on `bin\TigleDim.exe`.
11. Keep `SetDeviceGammaRamp` blue-channel scaling at or above `5100` (`0.51`, `3400K`) so stock Windows WDDM drivers accept all `0–100%` warmth values without `GdiICMGammaRange` registry edits.
12. Schedule `AutoSchedule` with a single top-of-hour `SetTimer` (`(60 - st.wMinute) * 60000 - st.wSecond * 1000`) and a 12-month seasonal sun table (`AutoSun=1`) rather than 60-second polling.
13. Dispatch flyout pill clicks (`Auto`, `Link`, `Pause 1h`, `Reset 6500K`) to `hwndOwner` via `WM_COMMAND` and render them with a shared `DrawPill` helper so tray and flyout share one state machine.

## 2026-12-08

14. Never use `!mon->handle` to validate `dxva2.dll` `PHYSICAL_MONITOR` handles because `hPhysicalMonitor` is a 0-based index whose first monitor handle is `0` (`NULL`); track validity with an explicit `bool hasHandle` flag.
15. Always verify `.\bin\TigleDim.exe /set` and `/get` on live hardware before pushing `main` and attaching `bin\TigleDim.exe` to a GitHub release via `gh release create`.
