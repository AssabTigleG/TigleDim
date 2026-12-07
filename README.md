# TigleDim

Ultra-lightweight, zero-CRT native Win32/C++20 multi-monitor brightness and contrast utility inspired by [Monitorian](https://github.com/emoacht/monitorian).

## Features

- **External & Internal Displays**: Controls external monitors over **DDC/CI** (`dxva2.dll`), laptop internal panels (`\\.\LCD` via `DeviceIoControl`), and f.lux-style color warmth (`SetDeviceGammaRamp`, `6500K` -> `3400K`), refreshing automatically on display hot-plug and wake.
- **Theme-Aware Tray Flyout**: Left-click the tray icon for a Windows 11/10 dark/light popup docked above the taskbar with **Auto**, **Link**, **Sync All** header pills, custom GDI sliders for **Brightness**, **Contrast**, and **Warmth (`6500K`–`3400K`)**, mouse-wheel stepping, **Pause 1h** / **Reset 6500K** footer buttons, and 35 ms DDC/CI write coalescing.
- **Global Hotkeys**:
  - `Ctrl + Alt + Up` / `Down`: Step brightness (±10% by default, or both if *Link Brightness & Contrast* is enabled)
  - `Ctrl + Alt + Right` / `Left`: Step contrast
  - `Ctrl + Alt + PageUp` / `PageDown`: Step warmth
  - `Ctrl + Shift + Alt + Up` / `Down`: Step both brightness and contrast simultaneously
- **Tray Controls**: Right-click for *Auto Schedule (Hourly)*, *Disable Warmth for 1 Hour*, *Disable Warmth Until Sunrise*, *Sync All Monitors*, *Link Brightness & Contrast*, *Show Contrast*, *Show Warmth*, *Reset Warmth (6500K)*, *Brightness Step* / *Contrast Step* (`5% / 10% / 15% / 20%`), *Start with Windows*, and *Reload Config*.
- **Hourly Auto Schedule**: Wakes once per hour at `:00` (and on wake) using a 12-month seasonal sunrise/sunset table (`AutoSun=1`, e.g. `17:00` -> `19:00` in winter, `19:00` -> `21:00` in summer) or manual `DayStartHour`/`SunsetHour`/`NightStartHour` overrides.
- **CLI Support**:
  - `TigleDim.exe /get` — list controllable displays, brightness, contrast, and warmth
  - `TigleDim.exe /set [index] <0-100>` — set brightness
  - `TigleDim.exe /contrast [index] <0-100>` — set contrast
  - `TigleDim.exe /warmth [index] <0-100>` — set color warmth
  - `TigleDim.exe /delta <+/-N>` — step brightness across all displays
  - `TigleDim.exe /contrast-delta <+/-N>` — step contrast across all displays
  - `TigleDim.exe /warmth-delta <+/-N>` — step warmth across all displays
- **Minimal Footprint**: ~29 KB standalone executable, zero CRT DLL dependencies (`/NODEFAULTLIB`), ~1.4 MB private memory, and 0% idle CPU.

## Configuration (`TigleDim.ini`)

Optional INI file placed next to `TigleDim.exe`:

```ini
[TigleDim]
HotkeyUp=Ctrl+Alt+Up
HotkeyDown=Ctrl+Alt+Down
ContrastHotkeyUp=Ctrl+Alt+Right
ContrastHotkeyDown=Ctrl+Alt+Left
BothHotkeyUp=Ctrl+Shift+Alt+Up
BothHotkeyDown=Ctrl+Shift+Alt+Down
Step=10
ContrastStep=10
SyncAll=0
LinkBoth=0
ShowContrast=1
ShowWarmth=1
AutoSchedule=0
AutoSun=1
DayStartHour=7
SunsetHour=17
NightStartHour=19
DayBrightness=70
DayContrast=50
DayWarmth=0
NightBrightness=25
NightContrast=30
NightWarmth=90
```

## Build

```cmd
build.bat
```

Output: `bin\TigleDim.exe`
