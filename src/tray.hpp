#pragma once
#include <windows.h>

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

bool AddTrayIcon(HWND hwnd);
void RemoveTrayIcon(HWND hwnd);
void ShowTrayMenu(HWND hwnd, bool syncAll, bool showContrast, bool linkBoth);
bool IsStartupEnabled();
bool ToggleStartup();
void EnsureDefaultStartup();

} // namespace TigleDim
