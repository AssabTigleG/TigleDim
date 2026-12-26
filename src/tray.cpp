#include "tray.hpp"
#include "resource.h"
#include "strutil.hpp"
#include <shellapi.h>

#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")

namespace TigleDim {

constexpr UINT TRAY_ICON_UID = 1;
constexpr wchar_t RUN_KEY_PATH[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t RUN_VALUE_NAME[] = L"TigleDim";
constexpr wchar_t APP_KEY_PATH[] = L"Software\\TigleDim";
constexpr wchar_t STARTUP_INIT_VALUE[] = L"StartupConfigured";

static bool SetStartupEnabled(bool enable) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY_PATH, 0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS) {
        return false;
    }

    bool ok = false;
    if (!enable) {
        LSTATUS status = RegDeleteValueW(hKey, RUN_VALUE_NAME);
        ok = (status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND);
    } else {
        wchar_t exePath[MAX_PATH] = {};
        DWORD len = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        if (len > 0 && len < MAX_PATH) {
            wchar_t quotedPath[MAX_PATH + 4] = {};
            wsprintfW(quotedPath, L"\"%s\"", exePath);
            DWORD byteSize = static_cast<DWORD>((StrLen(quotedPath) + 1) * sizeof(wchar_t));
            ok = (RegSetValueExW(hKey, RUN_VALUE_NAME, 0, REG_SZ,
                                 reinterpret_cast<const BYTE*>(quotedPath), byteSize) == ERROR_SUCCESS);
        }
    }

    RegCloseKey(hKey);
    return ok;
}

bool IsStartupEnabled() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY_PATH, 0, KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0, size = 0;
    LSTATUS status = RegQueryValueExW(hKey, RUN_VALUE_NAME, nullptr, &type, nullptr, &size);
    RegCloseKey(hKey);
    return (status == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ) && size > sizeof(wchar_t));
}

bool ToggleStartup() {
    return SetStartupEnabled(!IsStartupEnabled());
}

void EnsureDefaultStartup() {
    HKEY hAppKey = nullptr;
    DWORD disp = 0;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, APP_KEY_PATH, 0, nullptr, 0,
                        KEY_QUERY_VALUE | KEY_SET_VALUE, nullptr, &hAppKey, &disp) != ERROR_SUCCESS) {
        return;
    }

    DWORD configured = 0, size = sizeof(configured), type = 0;
    bool alreadyConfigured = (RegQueryValueExW(hAppKey, STARTUP_INIT_VALUE, nullptr, &type,
                                               reinterpret_cast<BYTE*>(&configured), &size) == ERROR_SUCCESS &&
                              type == REG_DWORD && configured == 1);

    if (!alreadyConfigured) {
        if (SetStartupEnabled(true)) {
            DWORD one = 1;
            RegSetValueExW(hAppKey, STARTUP_INIT_VALUE, 0, REG_DWORD,
                           reinterpret_cast<const BYTE*>(&one), sizeof(one));
        }
    } else if (IsStartupEnabled()) {
        SetStartupEnabled(true);
    }

    RegCloseKey(hAppKey);
}

bool AddTrayIcon(HWND hwnd) {
    NOTIFYICONDATAW nid = { sizeof(nid) };
    nid.hWnd = hwnd;
    nid.uID = TRAY_ICON_UID;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = WM_TRAYICON;

    HICON hCustom = static_cast<HICON>(LoadImageW(
        GetModuleHandleW(nullptr),
        MAKEINTRESOURCEW(IDI_TIGLEDIM),
        IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON),
        GetSystemMetrics(SM_CYSMICON),
        LR_DEFAULTCOLOR));
    nid.hIcon = hCustom ? hCustom : LoadIconW(nullptr, IDI_APPLICATION);
    StrCopy(nid.szTip, _countof(nid.szTip), L"TigleDim (Click for sliders)");

    return Shell_NotifyIconW(NIM_ADD, &nid) == TRUE;
}

void RemoveTrayIcon(HWND hwnd) {
    NOTIFYICONDATAW nid = { sizeof(nid) };
    nid.hWnd = hwnd;
    nid.uID = TRAY_ICON_UID;
    Shell_NotifyIconW(NIM_DELETE, &nid);
}

static HMENU BuildStepSubmenu(UINT baseId, int currentStep) {
    HMENU hSub = CreatePopupMenu();
    if (!hSub) return nullptr;
    static const int kSteps[] = { 5, 10, 15, 20 };
    for (int i = 0; i < 4; ++i) {
        wchar_t label[16] = {};
        wsprintfW(label, L"%d%%", kSteps[i]);
        UINT flags = MF_STRING | (currentStep == kSteps[i] ? MF_CHECKED : MF_UNCHECKED);
        AppendMenuW(hSub, flags, baseId + static_cast<UINT>(i), label);
    }
    return hSub;
}

void ShowTrayMenu(HWND hwnd, bool syncAll, bool showContrast, bool showWarmth, bool linkBoth,
                  bool autoSchedule, bool autoBrightness, bool autoContrast, bool autoWarmth,
                  bool pause1h, bool pauseSunrise, int brightStep, int contrastStep,
                  const PresetProfile* presets, int presetCount, const wchar_t* locationName) {
    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);

    HMENU hMenu = CreatePopupMenu();
    if (!hMenu) return;

    AppendMenuW(hMenu, MF_STRING, ID_TRAY_SHOW_FLYOUT, L"Open Brightness Sliders");
    if (presets && presetCount > 0) {
        HMENU hPresets = CreatePopupMenu();
        if (hPresets) {
            for (int i = 0; i < presetCount && i < kMaxPresets; ++i) {
                AppendMenuW(hPresets, MF_STRING, ID_TRAY_PRESET_BASE + static_cast<UINT>(i), presets[i].name);
            }
            AppendMenuW(hMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hPresets), L"Presets");
        }
    }
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING | (autoSchedule ? MF_CHECKED : MF_UNCHECKED), ID_TRAY_AUTO_SCHEDULE, L"Auto Schedule");
    HMENU hAutoCtrl = CreatePopupMenu();
    if (hAutoCtrl) {
        AppendMenuW(hAutoCtrl, MF_STRING | (autoBrightness ? MF_CHECKED : MF_UNCHECKED), ID_TRAY_AUTO_BRIGHTNESS, L"Brightness");
        AppendMenuW(hAutoCtrl, MF_STRING | (autoContrast ? MF_CHECKED : MF_UNCHECKED), ID_TRAY_AUTO_CONTRAST, L"Contrast");
        AppendMenuW(hAutoCtrl, MF_STRING | (autoWarmth ? MF_CHECKED : MF_UNCHECKED), ID_TRAY_AUTO_WARMTH, L"Warmth");
        AppendMenuW(hMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hAutoCtrl), L"Auto Controls");
    }
    wchar_t locLabel[96] = L"Set Location...";
    if (locationName && locationName[0] != L'\0') {
        wsprintfW(locLabel, L"Set Location (%s)...", locationName);
    }
    AppendMenuW(hMenu, MF_STRING, ID_TRAY_SET_LOCATION, locLabel);
    AppendMenuW(hMenu, MF_STRING | (pause1h ? MF_CHECKED : MF_UNCHECKED), ID_TRAY_WARMTH_PAUSE_1H, L"Disable Warmth for 1 Hour");
    AppendMenuW(hMenu, MF_STRING | (pauseSunrise ? MF_CHECKED : MF_UNCHECKED), ID_TRAY_WARMTH_PAUSE_SUNRISE, L"Disable Warmth Until Sunrise");
    AppendMenuW(hMenu, MF_STRING | (syncAll ? MF_CHECKED : MF_UNCHECKED), ID_TRAY_SYNC_ALL, L"Sync All Monitors");
    AppendMenuW(hMenu, MF_STRING | (linkBoth ? MF_CHECKED : MF_UNCHECKED), ID_TRAY_LINK_BOTH, L"Link Brightness && Contrast");
    AppendMenuW(hMenu, MF_STRING | (showContrast ? MF_CHECKED : MF_UNCHECKED), ID_TRAY_SHOW_CONTRAST, L"Show Contrast");
    AppendMenuW(hMenu, MF_STRING | (showWarmth ? MF_CHECKED : MF_UNCHECKED), ID_TRAY_SHOW_WARMTH, L"Show Warmth");
    AppendMenuW(hMenu, MF_STRING, ID_TRAY_RESET_WARMTH, L"Reset Warmth (6500K)");

    HMENU hBrightStep = BuildStepSubmenu(ID_TRAY_BSTEP_5, brightStep);
    if (hBrightStep) {
        AppendMenuW(hMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hBrightStep), L"Brightness Step");
    }
    HMENU hContrastStep = BuildStepSubmenu(ID_TRAY_CSTEP_5, contrastStep);
    if (hContrastStep) {
        AppendMenuW(hMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hContrastStep), L"Contrast Step");
    }

    AppendMenuW(hMenu, MF_STRING, ID_TRAY_REFRESH, L"Refresh Monitors");
    AppendMenuW(hMenu, MF_STRING | (IsStartupEnabled() ? MF_CHECKED : MF_UNCHECKED), ID_TRAY_STARTUP, L"Start with Windows");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, ID_TRAY_RELOAD_CONFIG, L"Reload Config");
    AppendMenuW(hMenu, MF_STRING, ID_TRAY_EXIT, L"Exit TigleDim");

    TrackPopupMenu(hMenu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, hwnd, nullptr);
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(hMenu);
}

} // namespace TigleDim
