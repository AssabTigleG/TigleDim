#include <windows.h>
#include <shellapi.h>

#include "config.hpp"
#include "flyout.hpp"
#include "monitors.hpp"
#include "resource.h"
#include "strutil.hpp"
#include "tray.hpp"

namespace {

constexpr int HOTKEY_UP_ID = 201;
constexpr int HOTKEY_DOWN_ID = 202;
constexpr int HOTKEY_CONTRAST_UP_ID = 203;
constexpr int HOTKEY_CONTRAST_DOWN_ID = 204;
constexpr int HOTKEY_BOTH_UP_ID = 205;
constexpr int HOTKEY_BOTH_DOWN_ID = 206;
constexpr int HOTKEY_WARMTH_UP_ID = 207;
constexpr int HOTKEY_WARMTH_DOWN_ID = 208;
constexpr UINT_PTR SCHEDULE_TIMER_ID = 1;
constexpr wchar_t MAIN_CLASS[] = L"TigleDimMessageWindowClass";

enum class WarmthPauseMode {
    None,
    OneHour,
    UntilSunrise
};

TigleDim::AppConfig g_config;
TigleDim::MonitorList g_monitors;
HWND g_hwndFlyout = nullptr;
int g_lastAppliedHour = -1;
WarmthPauseMode g_warmthPause = WarmthPauseMode::None;

void WriteStdout(const wchar_t* text) {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!hOut || hOut == INVALID_HANDLE_VALUE) return;

    char utf8[1024] = {};
    int bytes = WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8, sizeof(utf8) - 1, nullptr, nullptr);
    if (bytes > 1) {
        DWORD written = 0;
        WriteFile(hOut, utf8, static_cast<DWORD>(bytes - 1), &written, nullptr);
    }
}

int RunCli(int argc, wchar_t** argv) {
    AttachConsole(ATTACH_PARENT_PROCESS);

    TigleDim::MonitorList list;
    TigleDim::EnumerateControllableMonitors(&list);

    int exitCode = 0;
    const wchar_t* cmd = argv[1];

    if (TigleDim::StrEqI(cmd, L"/get") || TigleDim::StrEqI(cmd, L"-get")) {
        if (list.count == 0) {
            WriteStdout(L"No controllable monitors found.\r\n");
        } else {
            for (int i = 0; i < list.count; ++i) {
                const auto& m = list.items[i];
                wchar_t line[256] = {};
                wsprintfW(line, L"[%d] %s", i, m.name);
                if (m.supportsBrightness) {
                    wchar_t part[48] = {};
                    wsprintfW(part, L" | Brightness: %d%%", m.brightness);
                    TigleDim::StrCopy(line + TigleDim::StrLen(line), _countof(line) - TigleDim::StrLen(line), part);
                }
                if (m.supportsContrast) {
                    wchar_t part[48] = {};
                    wsprintfW(part, L" | Contrast: %d%%", m.contrast);
                    TigleDim::StrCopy(line + TigleDim::StrLen(line), _countof(line) - TigleDim::StrLen(line), part);
                }
                if (m.supportsWarmth) {
                    wchar_t part[48] = {};
                    wsprintfW(part, L" | Warmth: %d%% (%dK)", m.warmth, TigleDim::WarmthPctToKelvin(m.warmth));
                    TigleDim::StrCopy(line + TigleDim::StrLen(line), _countof(line) - TigleDim::StrLen(line), part);
                }
                TigleDim::StrCopy(line + TigleDim::StrLen(line), _countof(line) - TigleDim::StrLen(line), L"\r\n");
                WriteStdout(line);
            }
        }
    } else if (TigleDim::StrEqI(cmd, L"/set") || TigleDim::StrEqI(cmd, L"-set")) {
        bool ok1 = false, ok2 = false;
        if (argc == 3) {
            int val = TigleDim::ParseInt(argv[2], &ok1);
            if (!ok1) {
                exitCode = 1;
            } else {
                for (int i = 0; i < list.count; ++i) {
                    if (!TigleDim::SetMonitorBrightnessPct(&list.items[i], val)) {
                        exitCode = 1;
                    }
                }
            }
        } else if (argc >= 4) {
            int idx = TigleDim::ParseInt(argv[2], &ok1);
            int val = TigleDim::ParseInt(argv[3], &ok2);
            if (!ok1 || !ok2 || idx < 0 || idx >= list.count) {
                exitCode = 1;
            } else {
                TigleDim::SetMonitorBrightnessPct(&list.items[idx], val);
            }
        } else {
            exitCode = 1;
        }
    } else if (TigleDim::StrEqI(cmd, L"/contrast") || TigleDim::StrEqI(cmd, L"-contrast")) {
        bool ok1 = false, ok2 = false;
        if (argc == 3) {
            int val = TigleDim::ParseInt(argv[2], &ok1);
            if (!ok1) {
                exitCode = 1;
            } else {
                for (int i = 0; i < list.count; ++i) {
                    TigleDim::SetMonitorContrastPct(&list.items[i], val);
                }
            }
        } else if (argc >= 4) {
            int idx = TigleDim::ParseInt(argv[2], &ok1);
            int val = TigleDim::ParseInt(argv[3], &ok2);
            if (!ok1 || !ok2 || idx < 0 || idx >= list.count) {
                exitCode = 1;
            } else {
                TigleDim::SetMonitorContrastPct(&list.items[idx], val);
            }
        } else {
            exitCode = 1;
        }
    } else if (TigleDim::StrEqI(cmd, L"/delta") || TigleDim::StrEqI(cmd, L"-delta")) {
        bool ok = false;
        int delta = (argc >= 3) ? TigleDim::ParseInt(argv[2], &ok) : 0;
        if (!ok) {
            exitCode = 1;
        } else {
            for (int i = 0; i < list.count; ++i) {
                TigleDim::SetMonitorBrightnessPct(&list.items[i], list.items[i].brightness + delta);
            }
        }
    } else if (TigleDim::StrEqI(cmd, L"/contrast-delta") || TigleDim::StrEqI(cmd, L"-contrast-delta")) {
        bool ok = false;
        int delta = (argc >= 3) ? TigleDim::ParseInt(argv[2], &ok) : 0;
        if (!ok) {
            exitCode = 1;
        } else {
            for (int i = 0; i < list.count; ++i) {
                TigleDim::SetMonitorContrastPct(&list.items[i], list.items[i].contrast + delta);
            }
        }
    } else if (TigleDim::StrEqI(cmd, L"/warmth") || TigleDim::StrEqI(cmd, L"-warmth")) {
        bool ok1 = false, ok2 = false;
        if (argc == 3) {
            int val = TigleDim::ParseInt(argv[2], &ok1);
            if (!ok1) {
                exitCode = 1;
            } else {
                for (int i = 0; i < list.count; ++i) {
                    TigleDim::SetMonitorWarmthPct(&list.items[i], val);
                }
            }
        } else if (argc >= 4) {
            int idx = TigleDim::ParseInt(argv[2], &ok1);
            int val = TigleDim::ParseInt(argv[3], &ok2);
            if (!ok1 || !ok2 || idx < 0 || idx >= list.count) {
                exitCode = 1;
            } else {
                TigleDim::SetMonitorWarmthPct(&list.items[idx], val);
            }
        } else {
            exitCode = 1;
        }
    } else if (TigleDim::StrEqI(cmd, L"/warmth-delta") || TigleDim::StrEqI(cmd, L"-warmth-delta")) {
        bool ok = false;
        int delta = (argc >= 3) ? TigleDim::ParseInt(argv[2], &ok) : 0;
        if (!ok) {
            exitCode = 1;
        } else {
            for (int i = 0; i < list.count; ++i) {
                TigleDim::SetMonitorWarmthPct(&list.items[i], list.items[i].warmth + delta);
            }
        }
    } else {
        WriteStdout(L"Usage: TigleDim.exe [/get | /set [index] <0-100> | /contrast [index] <0-100> | /warmth [index] <0-100> | /delta <+/-N> | /contrast-delta <+/-N> | /warmth-delta <+/-N>]\r\n");
        exitCode = 1;
    }

    TigleDim::ReleaseMonitors(&list);
    return exitCode;
}

void RegisterHotkeys(HWND hwnd) {
    UnregisterHotKey(hwnd, HOTKEY_UP_ID);
    UnregisterHotKey(hwnd, HOTKEY_DOWN_ID);
    UnregisterHotKey(hwnd, HOTKEY_CONTRAST_UP_ID);
    UnregisterHotKey(hwnd, HOTKEY_CONTRAST_DOWN_ID);
    UnregisterHotKey(hwnd, HOTKEY_BOTH_UP_ID);
    UnregisterHotKey(hwnd, HOTKEY_BOTH_DOWN_ID);
    UnregisterHotKey(hwnd, HOTKEY_WARMTH_UP_ID);
    UnregisterHotKey(hwnd, HOTKEY_WARMTH_DOWN_ID);
    RegisterHotKey(hwnd, HOTKEY_UP_ID, g_config.upModifiers, g_config.upVk);
    RegisterHotKey(hwnd, HOTKEY_DOWN_ID, g_config.downModifiers, g_config.downVk);
    RegisterHotKey(hwnd, HOTKEY_CONTRAST_UP_ID, g_config.contrastUpModifiers, g_config.contrastUpVk);
    RegisterHotKey(hwnd, HOTKEY_CONTRAST_DOWN_ID, g_config.contrastDownModifiers, g_config.contrastDownVk);
    RegisterHotKey(hwnd, HOTKEY_BOTH_UP_ID, g_config.bothUpModifiers, g_config.bothUpVk);
    RegisterHotKey(hwnd, HOTKEY_BOTH_DOWN_ID, g_config.bothDownModifiers, g_config.bothDownVk);
    RegisterHotKey(hwnd, HOTKEY_WARMTH_UP_ID, g_config.warmthUpModifiers, g_config.warmthUpVk);
    RegisterHotKey(hwnd, HOTKEY_WARMTH_DOWN_ID, g_config.warmthDownModifiers, g_config.warmthDownVk);
}

void StepBrightnessAll(int delta) {
    for (int i = 0; i < g_monitors.count; ++i) {
        if (g_monitors.items[i].supportsBrightness) {
            TigleDim::SetMonitorBrightnessPct(&g_monitors.items[i], g_monitors.items[i].brightness + delta);
        }
    }
    if (TigleDim::IsFlyoutVisible(g_hwndFlyout)) {
        TigleDim::RefreshFlyout(g_hwndFlyout);
    }
}

void StepContrastAll(int delta) {
    for (int i = 0; i < g_monitors.count; ++i) {
        if (g_monitors.items[i].supportsContrast) {
            TigleDim::SetMonitorContrastPct(&g_monitors.items[i], g_monitors.items[i].contrast + delta);
        }
    }
    if (TigleDim::IsFlyoutVisible(g_hwndFlyout)) {
        TigleDim::RefreshFlyout(g_hwndFlyout);
    }
}

void StepBothAll(int brightDelta, int contrastDelta) {
    for (int i = 0; i < g_monitors.count; ++i) {
        if (g_monitors.items[i].supportsBrightness) {
            TigleDim::SetMonitorBrightnessPct(&g_monitors.items[i], g_monitors.items[i].brightness + brightDelta);
        }
        if (g_monitors.items[i].supportsContrast) {
            TigleDim::SetMonitorContrastPct(&g_monitors.items[i], g_monitors.items[i].contrast + contrastDelta);
        }
    }
    if (TigleDim::IsFlyoutVisible(g_hwndFlyout)) {
        TigleDim::RefreshFlyout(g_hwndFlyout);
    }
}

void StepWarmthAll(int delta) {
    for (int i = 0; i < g_monitors.count; ++i) {
        if (g_monitors.items[i].supportsWarmth) {
            TigleDim::SetMonitorWarmthPct(&g_monitors.items[i], g_monitors.items[i].warmth + delta);
        }
    }
    if (TigleDim::IsFlyoutVisible(g_hwndFlyout)) {
        TigleDim::RefreshFlyout(g_hwndFlyout);
    }
}

void GetEffectiveSunHours(int month, int* outDay, int* outSunset, int* outNight) {
    if (!g_config.useSeasonalSun || month < 1 || month > 12) {
        *outDay = g_config.dayStartHour;
        *outSunset = g_config.sunsetHour;
        *outNight = g_config.nightStartHour;
        return;
    }

    // Monthly sunrise / sunset / night hours (~34N)
    static const int kDay[12]    = { 7, 7, 6, 6, 5, 5, 5, 6, 6, 6, 7, 7 };
    static const int kSunset[12] = { 17, 18, 18, 18, 19, 19, 19, 19, 18, 17, 17, 17 };
    static const int kNight[12]  = { 19, 20, 20, 20, 21, 21, 21, 21, 20, 19, 19, 19 };
    *outDay = kDay[month - 1];
    *outSunset = kSunset[month - 1];
    *outNight = kNight[month - 1];
}

// Returns 0 (Day) .. 1000 (Full Night) with gradual hourly sunset ramp between sunsetHour and nightStartHour.
int ComputeNightPermille(int month, int hour) {
    int day = 7, sunset = 17, night = 19;
    GetEffectiveSunHours(month, &day, &sunset, &night);

    if (day < sunset && sunset <= night) {
        if (hour >= day && hour < sunset) return 0;
        if (hour >= night || hour < day) return 1000;
        int span = night - sunset;
        if (span <= 0) return 1000;
        int step = (hour - sunset) + 1;
        return TigleDim::ClampInt((step * 1000) / (span + 1), 0, 1000);
    }

    if (day < night) {
        return (hour < day || hour >= night) ? 1000 : 0;
    }
    if (day > night) {
        return (hour >= night && hour < day) ? 1000 : 0;
    }
    return 0;
}

int LerpInt(int a, int b, int permille) {
    return a + ((b - a) * permille + (b >= a ? 500 : -500)) / 1000;
}

void ApplyAutoSchedule(HWND hwnd, bool forceApply) {
    SYSTEMTIME st = {};
    GetLocalTime(&st);
    int permille = ComputeNightPermille(st.wMonth, st.wHour);

    if (!forceApply && g_warmthPause == WarmthPauseMode::OneHour) {
        g_warmthPause = WarmthPauseMode::None;
        forceApply = true;
    } else if (g_warmthPause == WarmthPauseMode::UntilSunrise && permille == 0) {
        g_warmthPause = WarmthPauseMode::None;
        forceApply = true;
    }

    if (!g_config.autoSchedule) {
        if (g_warmthPause == WarmthPauseMode::None) {
            KillTimer(hwnd, SCHEDULE_TIMER_ID);
        }
        g_lastAppliedHour = -1;
        return;
    }

    if (forceApply || st.wHour != g_lastAppliedHour) {
        g_lastAppliedHour = st.wHour;
        int targetB = LerpInt(g_config.dayBrightness, g_config.nightBrightness, permille);
        int targetC = LerpInt(g_config.dayContrast, g_config.nightContrast, permille);
        int targetW = (g_warmthPause != WarmthPauseMode::None)
            ? 0
            : LerpInt(g_config.dayWarmth, g_config.nightWarmth, permille);

        for (int i = 0; i < g_monitors.count; ++i) {
            if (g_monitors.items[i].supportsBrightness) {
                TigleDim::SetMonitorBrightnessPct(&g_monitors.items[i], targetB);
            }
            if (g_monitors.items[i].supportsContrast) {
                TigleDim::SetMonitorContrastPct(&g_monitors.items[i], targetC);
            }
            if (g_monitors.items[i].supportsWarmth) {
                TigleDim::SetMonitorWarmthPct(&g_monitors.items[i], targetW);
            }
        }
        if (TigleDim::IsFlyoutVisible(g_hwndFlyout)) {
            TigleDim::RefreshFlyout(g_hwndFlyout);
        }
    }

    // Wake up once at the next top of the hour (:00)
    int remainingMs = (60 - st.wMinute) * 60000 - st.wSecond * 1000 - st.wMilliseconds;
    if (remainingMs < 1000 || remainingMs > 3600000) {
        remainingMs = 3600000;
    }
    SetTimer(hwnd, SCHEDULE_TIMER_ID, static_cast<UINT>(remainingMs), nullptr);
}

LRESULT CALLBACK MainWndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_HOTKEY: {
            if (wParam == HOTKEY_UP_ID) {
                if (g_config.linkBoth) {
                    StepBothAll(g_config.stepPercent, g_config.contrastStepPercent);
                } else {
                    StepBrightnessAll(g_config.stepPercent);
                }
            } else if (wParam == HOTKEY_DOWN_ID) {
                if (g_config.linkBoth) {
                    StepBothAll(-g_config.stepPercent, -g_config.contrastStepPercent);
                } else {
                    StepBrightnessAll(-g_config.stepPercent);
                }
            } else if (wParam == HOTKEY_CONTRAST_UP_ID) {
                StepContrastAll(g_config.contrastStepPercent);
            } else if (wParam == HOTKEY_CONTRAST_DOWN_ID) {
                StepContrastAll(-g_config.contrastStepPercent);
            } else if (wParam == HOTKEY_BOTH_UP_ID) {
                StepBothAll(g_config.stepPercent, g_config.contrastStepPercent);
            } else if (wParam == HOTKEY_BOTH_DOWN_ID) {
                StepBothAll(-g_config.stepPercent, -g_config.contrastStepPercent);
            } else if (wParam == HOTKEY_WARMTH_UP_ID) {
                StepWarmthAll(g_config.warmthStepPercent);
            } else if (wParam == HOTKEY_WARMTH_DOWN_ID) {
                StepWarmthAll(-g_config.warmthStepPercent);
            }
            return 0;
        }

        case TigleDim::WM_TRAYICON: {
            if (lParam == WM_LBUTTONUP) {
                TigleDim::ToggleFlyout(g_hwndFlyout);
            } else if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) {
                TigleDim::ShowTrayMenu(hwnd, g_config.syncAll, g_config.showContrast, g_config.showWarmth,
                                       g_config.linkBoth, g_config.autoSchedule,
                                       g_warmthPause == WarmthPauseMode::OneHour,
                                       g_warmthPause == WarmthPauseMode::UntilSunrise,
                                       g_config.stepPercent, g_config.contrastStepPercent);
            }
            return 0;
        }

        case WM_TIMER: {
            if (wParam == SCHEDULE_TIMER_ID) {
                ApplyAutoSchedule(hwnd, false);
            }
            return 0;
        }

        case WM_DISPLAYCHANGE: {
            TigleDim::EnumerateControllableMonitors(&g_monitors);
            if (TigleDim::IsFlyoutVisible(g_hwndFlyout)) {
                TigleDim::RefreshFlyout(g_hwndFlyout);
            }
            return 0;
        }

        case WM_POWERBROADCAST: {
            if (wParam == PBT_APMRESUMEAUTOMATIC || wParam == PBT_APMRESUMESUSPEND) {
                TigleDim::EnumerateControllableMonitors(&g_monitors);
                ApplyAutoSchedule(hwnd, false);
            }
            return TRUE;
        }

        case WM_COMMAND: {
            switch (LOWORD(wParam)) {
                case TigleDim::ID_TRAY_SHOW_FLYOUT:
                    TigleDim::ToggleFlyout(g_hwndFlyout);
                    break;
                case TigleDim::ID_TRAY_AUTO_SCHEDULE:
                    g_config.autoSchedule = !g_config.autoSchedule;
                    TigleDim::SaveConfigBool(L"AutoSchedule", g_config.autoSchedule);
                    ApplyAutoSchedule(hwnd, true);
                    break;
                case TigleDim::ID_TRAY_WARMTH_PAUSE_1H:
                    g_warmthPause = (g_warmthPause == WarmthPauseMode::OneHour)
                        ? WarmthPauseMode::None : WarmthPauseMode::OneHour;
                    if (g_warmthPause != WarmthPauseMode::None) {
                        TigleDim::ResetAllWarmth(&g_monitors);
                        SetTimer(hwnd, SCHEDULE_TIMER_ID, 3600000, nullptr);
                    } else {
                        ApplyAutoSchedule(hwnd, true);
                    }
                    if (TigleDim::IsFlyoutVisible(g_hwndFlyout)) {
                        TigleDim::RefreshFlyout(g_hwndFlyout);
                    }
                    break;
                case TigleDim::ID_TRAY_WARMTH_PAUSE_SUNRISE:
                    g_warmthPause = (g_warmthPause == WarmthPauseMode::UntilSunrise)
                        ? WarmthPauseMode::None : WarmthPauseMode::UntilSunrise;
                    if (g_warmthPause != WarmthPauseMode::None) {
                        TigleDim::ResetAllWarmth(&g_monitors);
                    } else {
                        ApplyAutoSchedule(hwnd, true);
                    }
                    if (TigleDim::IsFlyoutVisible(g_hwndFlyout)) {
                        TigleDim::RefreshFlyout(g_hwndFlyout);
                    }
                    break;
                case TigleDim::ID_TRAY_SYNC_ALL:
                    g_config.syncAll = !g_config.syncAll;
                    TigleDim::SaveConfigBool(L"SyncAll", g_config.syncAll);
                    if (TigleDim::IsFlyoutVisible(g_hwndFlyout)) {
                        TigleDim::RefreshFlyout(g_hwndFlyout);
                    }
                    break;
                case TigleDim::ID_TRAY_LINK_BOTH:
                    g_config.linkBoth = !g_config.linkBoth;
                    TigleDim::SaveConfigBool(L"LinkBoth", g_config.linkBoth);
                    break;
                case TigleDim::ID_TRAY_BSTEP_5:
                case TigleDim::ID_TRAY_BSTEP_10:
                case TigleDim::ID_TRAY_BSTEP_15:
                case TigleDim::ID_TRAY_BSTEP_20: {
                    static const int kSteps[] = { 5, 10, 15, 20 };
                    g_config.stepPercent = kSteps[LOWORD(wParam) - TigleDim::ID_TRAY_BSTEP_5];
                    TigleDim::SaveConfigInt(L"Step", g_config.stepPercent);
                    break;
                }
                case TigleDim::ID_TRAY_CSTEP_5:
                case TigleDim::ID_TRAY_CSTEP_10:
                case TigleDim::ID_TRAY_CSTEP_15:
                case TigleDim::ID_TRAY_CSTEP_20: {
                    static const int kSteps[] = { 5, 10, 15, 20 };
                    g_config.contrastStepPercent = kSteps[LOWORD(wParam) - TigleDim::ID_TRAY_CSTEP_5];
                    TigleDim::SaveConfigInt(L"ContrastStep", g_config.contrastStepPercent);
                    break;
                }
                case TigleDim::ID_TRAY_SHOW_CONTRAST:
                    g_config.showContrast = !g_config.showContrast;
                    TigleDim::SaveConfigBool(L"ShowContrast", g_config.showContrast);
                    if (TigleDim::IsFlyoutVisible(g_hwndFlyout)) {
                        TigleDim::RefreshFlyout(g_hwndFlyout);
                    }
                    break;
                case TigleDim::ID_TRAY_SHOW_WARMTH:
                    g_config.showWarmth = !g_config.showWarmth;
                    TigleDim::SaveConfigBool(L"ShowWarmth", g_config.showWarmth);
                    if (TigleDim::IsFlyoutVisible(g_hwndFlyout)) {
                        TigleDim::RefreshFlyout(g_hwndFlyout);
                    }
                    break;
                case TigleDim::ID_TRAY_RESET_WARMTH:
                    TigleDim::ResetAllWarmth(&g_monitors);
                    if (TigleDim::IsFlyoutVisible(g_hwndFlyout)) {
                        TigleDim::RefreshFlyout(g_hwndFlyout);
                    }
                    break;
                case TigleDim::ID_TRAY_REFRESH:
                    TigleDim::EnumerateControllableMonitors(&g_monitors);
                    if (TigleDim::IsFlyoutVisible(g_hwndFlyout)) {
                        TigleDim::RefreshFlyout(g_hwndFlyout);
                    }
                    break;
                case TigleDim::ID_TRAY_STARTUP:
                    TigleDim::ToggleStartup();
                    break;
                case TigleDim::ID_TRAY_RELOAD_CONFIG:
                    TigleDim::LoadConfig(&g_config);
                    RegisterHotkeys(hwnd);
                    ApplyAutoSchedule(hwnd, true);
                    if (TigleDim::IsFlyoutVisible(g_hwndFlyout)) {
                        TigleDim::RefreshFlyout(g_hwndFlyout);
                    }
                    break;
                case TigleDim::ID_TRAY_EXIT:
                    DestroyWindow(hwnd);
                    break;
            }
            return 0;
        }

        case WM_DESTROY: {
            KillTimer(hwnd, SCHEDULE_TIMER_ID);
            TigleDim::RemoveTrayIcon(hwnd);
            UnregisterHotKey(hwnd, HOTKEY_UP_ID);
            UnregisterHotKey(hwnd, HOTKEY_DOWN_ID);
            UnregisterHotKey(hwnd, HOTKEY_CONTRAST_UP_ID);
            UnregisterHotKey(hwnd, HOTKEY_CONTRAST_DOWN_ID);
            UnregisterHotKey(hwnd, HOTKEY_BOTH_UP_ID);
            UnregisterHotKey(hwnd, HOTKEY_BOTH_DOWN_ID);
            UnregisterHotKey(hwnd, HOTKEY_WARMTH_UP_ID);
            UnregisterHotKey(hwnd, HOTKEY_WARMTH_DOWN_ID);
            if (g_hwndFlyout) {
                DestroyWindow(g_hwndFlyout);
                g_hwndFlyout = nullptr;
            }
            TigleDim::ResetAllWarmth(&g_monitors);
            TigleDim::ReleaseMonitors(&g_monitors);
            PostQuitMessage(0);
            return 0;
        }
    }

    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv && argc > 1) {
        int code = RunCli(argc, argv);
        LocalFree(argv);
        return code;
    }
    if (argv) {
        LocalFree(argv);
    }

    HANDLE hMutex = CreateMutexW(nullptr, TRUE, L"Local\\TigleDim_SingleInstance_Mutex");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }

    TigleDim::LoadConfig(&g_config);
    TigleDim::EnumerateControllableMonitors(&g_monitors);

    WNDCLASSEXW wc = { sizeof(wc) };
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_TIGLEDIM));
    wc.hIconSm = wc.hIcon;
    wc.lpszClassName = MAIN_CLASS;
    if (!RegisterClassExW(&wc)) {
        TigleDim::ReleaseMonitors(&g_monitors);
        CloseHandle(hMutex);
        return 1;
    }

    HWND hwnd = CreateWindowExW(0, MAIN_CLASS, L"TigleDim", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, hInstance, nullptr);
    if (!hwnd) {
        TigleDim::ReleaseMonitors(&g_monitors);
        CloseHandle(hMutex);
        return 1;
    }

    g_hwndFlyout = TigleDim::CreateFlyoutWindow(hInstance, hwnd, &g_monitors, &g_config,
                                                reinterpret_cast<const int*>(&g_warmthPause));
    RegisterHotkeys(hwnd);
    ApplyAutoSchedule(hwnd, true);
    TigleDim::EnsureDefaultStartup();
    TigleDim::AddTrayIcon(hwnd);

    SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (hMutex) {
        ReleaseMutex(hMutex);
        CloseHandle(hMutex);
    }

    return static_cast<int>(msg.wParam);
}

extern "C" void WINAPI wWinMainCRTStartup() {
    int exitCode = wWinMain(GetModuleHandleW(nullptr), nullptr, nullptr, SW_SHOWDEFAULT);
    ExitProcess(static_cast<UINT>(exitCode));
}
