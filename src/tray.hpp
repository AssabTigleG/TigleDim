#pragma once
#include <windows.h>
#include "config.hpp"

namespace TigleDim {

constexpr UINT WM_TRAYICON = WM_APP + 1;
constexpr UINT ID_TRAY_SHOW_FLYOUT = 1001;
constexpr UINT ID_TRAY_SYNC_ALL = 1002;
constexpr UINT ID_TRAY_SHOW_CONTRAST = 1003;
constexpr UINT ID_TRAY_REFRESH = 1004;
constexpr UINT ID_TRAY_STARTUP = 1005;
constexpr UINT ID_TRAY_RELOAD_CONFIG = 1006;
constexpr UINT ID_TRAY_EXIT = 1007;
constexpr UINT ID_TRAY_LINK_BOTH = 1008;
constexpr UINT ID_TRAY_SHOW_WARMTH = 1009;
constexpr UINT ID_TRAY_RESET_WARMTH = 1010;
constexpr UINT ID_TRAY_AUTO_SCHEDULE = 1011;
constexpr UINT ID_TRAY_WARMTH_PAUSE_1H = 1012;
constexpr UINT ID_TRAY_WARMTH_PAUSE_SUNRISE = 1013;
constexpr UINT ID_TRAY_SET_LOCATION = 1014;
constexpr UINT ID_TRAY_AUTO_BRIGHTNESS = 1015;
constexpr UINT ID_TRAY_AUTO_CONTRAST = 1016;
constexpr UINT ID_TRAY_AUTO_WARMTH = 1017;

constexpr UINT ID_TRAY_BSTEP_5  = 1101;
constexpr UINT ID_TRAY_BSTEP_10 = 1102;
constexpr UINT ID_TRAY_BSTEP_15 = 1103;
constexpr UINT ID_TRAY_BSTEP_20 = 1104;

constexpr UINT ID_TRAY_CSTEP_5  = 1111;
constexpr UINT ID_TRAY_CSTEP_10 = 1112;
constexpr UINT ID_TRAY_CSTEP_15 = 1113;
constexpr UINT ID_TRAY_CSTEP_20 = 1114;

constexpr UINT ID_TRAY_PRESET_BASE = 1200;

bool AddTrayIcon(HWND hwnd);
void RemoveTrayIcon(HWND hwnd);
void ShowTrayMenu(HWND hwnd, bool syncAll, bool showContrast, bool showWarmth, bool linkBoth,
                  bool autoSchedule, bool autoBrightness, bool autoContrast, bool autoWarmth,
                  bool pause1h, bool pauseSunrise, int brightStep, int contrastStep,
                  const PresetProfile* presets, int presetCount, const wchar_t* locationName);
bool IsStartupEnabled();
bool ToggleStartup();
void EnsureDefaultStartup();

} // namespace TigleDim
