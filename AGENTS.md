# AGENTS.md — TigleDim

Ultra-lightweight native Win32/C++20 multi-monitor brightness, contrast, & warmth utility (`bin/TigleDim.exe`, ~38 KB, zero CRT DLL dependencies, 0% idle CPU).

---

## Mandatory Engineering Invariants

1. **Zero-CRT & Minimal Footprint**: Never introduce C++ STL (`<string>`, `<vector>`, `<filesystem>`), `/EHsc`, `/GR`, or CRT runtime DLLs; use `strutil.hpp`, `crt_stubs.cpp`, and Win32 APIs.
2. **Verify Every Change**: Every code edit must compile cleanly with zero warnings via `.\build.bat`, pass `dumpbin /imports` verification (OS DLLs only, zero CRT DLLs), and pass `.\bin\TigleDim.exe /get | Out-String`.
3. **Preserve User Governance**: Read `.agent/learning.md` and `.agent/rules/` before modifying monitor, flyout, tray, or build files.

---

## Critical Commands

| Task | Command |
| :--- | :--- |
| **Build Release (`TigleDim.exe`)** | `.\build.bat` |
| **CMake Build** | `cmake -B build && cmake --build build --config Release` |
| **Check Binary Size** | `Get-Item bin\TigleDim.exe \| Select-Object Name, Length` |
| **Verify Zero-CRT Imports** | `dumpbin /imports bin\TigleDim.exe \| findstr /i .dll` |
| **Test Hardware CLI** | `.\bin\TigleDim.exe /get \| Out-String` |

---

## Architectural Rules Index

| Rule File | Scope |
| :--- | :--- |
| [`.agent/rules/code_intelligence.md`](file:///c:/Users/AssabTigle/Documents/GitHub/C++%20Projects/TigleDim/.agent/rules/code_intelligence.md) | File editing tools, AST-first refactors, non-redundant reading |
| [`.agent/rules/concise_communication.md`](file:///c:/Users/AssabTigle/Documents/GitHub/C++%20Projects/TigleDim/.agent/rules/concise_communication.md) | Ultra-concise responses, clickable `file:///` links, zero fluff |
| [`.agent/rules/win32_invariants.md`](file:///c:/Users/AssabTigle/Documents/GitHub/C++%20Projects/TigleDim/.agent/rules/win32_invariants.md) | Zero-CRT `/NODEFAULTLIB`, DDC/CI throttling, `\\.\LCD`, flyout & CLI contracts |
| [`.agent/learning.md`](file:///c:/Users/AssabTigle/Documents/GitHub/C++%20Projects/TigleDim/.agent/learning.md) | Chronological engineering lessons |
| [`AI_SLOP.md`](file:///c:/Users/AssabTigle/Documents/GitHub/C++%20Projects/TigleDim/AI_SLOP.md) | Prohibited code and build anti-patterns |

---

## Module Architecture

- `src/main.cpp` — `wWinMainCRTStartup`, CLI (`/get`, `/set`, `/contrast`, `/warmth`, `*-delta`), hotkeys, `WM_DISPLAYCHANGE` / `WM_POWERBROADCAST`.
- `src/monitors.cpp` — External DDC/CI (`dxva2.dll`), internal `\\.\LCD` (`DeviceIoControl`), and `SetDeviceGammaRamp` warmth control.
- `src/flyout.cpp` — Theme-aware docked popup, custom GDI sliders, **Sync All** pill, and 35 ms DDC/CI write coalescing.
- `src/tray.cpp` — Tray icon (`IDI_TIGLEDIM`), right-click menu with step submenus, and `HKCU\...\Run` startup management.
- `src/config.cpp` — Optional `TigleDim.ini` reader/writer (`GetPrivateProfile*` / `WritePrivateProfileStringW`).
- `src/strutil.hpp` & `src/crt_stubs.cpp` — Inline Win32 string helpers and non-`/GL` `memset`/`memcpy` stubs.
