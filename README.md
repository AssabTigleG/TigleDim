# LumiTray

Ultra-lightweight, zero-CRT native Win32/C++20 multi-monitor brightness and contrast utility inspired by [Monitorian](https://github.com/emoacht/monitorian).

## Features

- **External & Internal Displays**: Controls external monitors over **DDC/CI** (`dxva2.dll`) and laptop internal panels (`\\.\LCD` via `DeviceIoControl`), refreshing automatically on display hot-plug and wake.
- **Theme-Aware Tray Flyout**: Left-click the tray icon for a Windows 11/10 dark/light popup docked above the taskbar with custom GDI sliders, mouse-wheel stepping, **Sync All** toggle, and 35 ms DDC/CI write coalescing.
- **Global Hotkeys**: `Ctrl + Alt + Up` / `Ctrl + Alt + Down` (±10% brightness across displays, configurable in `LumiTray.ini`).
- **CLI Support**:
  - `LumiTray.exe /get` — list controllable displays, brightness, and contrast
  - `LumiTray.exe /set [index] <0-100>` — set brightness
  - `LumiTray.exe /contrast [index] <0-100>` — set contrast
  - `LumiTray.exe /delta <+/-N>` — step brightness across all displays
- **Minimal Footprint**: ~28 KB standalone executable, zero CRT DLL dependencies (`/NODEFAULTLIB`), ~1.4 MB private memory, and 0% idle CPU.

## Configuration (`LumiTray.ini`)

Optional INI file placed next to `LumiTray.exe`:

```ini
[LumiTray]
HotkeyUp=Ctrl+Alt+Up
HotkeyDown=Ctrl+Alt+Down
Step=10
SyncAll=0
ShowContrast=1
```

## Build

```cmd
build.bat
```

Output: `bin\LumiTray.exe`
