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
constexpr UINT_PTR FADE_TIMER_ID = 2;
constexpr int kFadeTotalSteps = 40; // 40 * 250 ms = 10 s smooth transition
constexpr wchar_t MAIN_CLASS[] = L"TigleDimMessageWindowClass";

enum class WarmthPauseMode {
    None,
    OneHour,
    UntilSunrise
};

struct FadeState {
    bool active = false;
    int step = 0;
    int startB[TigleDim::kMaxMonitors] = {};
    int startC[TigleDim::kMaxMonitors] = {};
    int startW[TigleDim::kMaxMonitors] = {};
    int targetB = 0;
    int targetC = 0;
    int targetW = 0;
};

TigleDim::AppConfig g_config;
TigleDim::MonitorList g_monitors;
HWND g_hwndFlyout = nullptr;
int g_lastAppliedHour = -1;
WarmthPauseMode g_warmthPause = WarmthPauseMode::None;
FadeState g_fade;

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

void ApplyPresetProfile(TigleDim::MonitorList* list, const TigleDim::PresetProfile& pr) {
    if (!list) return;
    for (int i = 0; i < list->count; ++i) {
        if (pr.brightness >= 0 && list->items[i].supportsBrightness) {
            TigleDim::SetMonitorBrightnessPct(&list->items[i], pr.brightness);
        }
        if (pr.contrast >= 0 && list->items[i].supportsContrast) {
            TigleDim::SetMonitorContrastPct(&list->items[i], pr.contrast);
        }
        if (pr.warmth >= 0 && list->items[i].supportsWarmth) {
            TigleDim::SetMonitorWarmthPct(&list->items[i], pr.warmth);
        }
    }
}

int RunCli(int argc, wchar_t** argv) {
    AttachConsole(ATTACH_PARENT_PROCESS);

    TigleDim::AppConfig cfg;
    TigleDim::LoadConfig(&cfg);

    TigleDim::MonitorList list;
    TigleDim::EnumerateControllableMonitors(&list);
    TigleDim::ApplyMonitorBrightnessBounds(&list, cfg.minBrightness, cfg.maxBrightness, TigleDim::kMaxMonitors);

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
    } else if (TigleDim::StrEqI(cmd, L"/preset") || TigleDim::StrEqI(cmd, L"-preset")) {
        if (argc < 3) {
            exitCode = 1;
        } else {
            bool found = false;
            for (int i = 0; i < cfg.presetCount; ++i) {
                if (TigleDim::StrEqI(argv[2], cfg.presets[i].name)) {
                    ApplyPresetProfile(&list, cfg.presets[i]);
                    found = true;
                    break;
                }
            }
            if (!found) exitCode = 1;
        }
    } else {
        WriteStdout(L"Usage: TigleDim.exe [/get | /set [index] <0-100> | /contrast [index] <0-100> | /warmth [index] <0-100> | /delta <+/-N> | /contrast-delta <+/-N> | /warmth-delta <+/-N> | /preset <name>]\r\n");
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

// Quarter-wave cosine table (0..90 deg) scaled by 10000 for pure-integer solar calculation.
int CosDeg10000(int deg) {
    static const short kCos[91] = {
        10000, 9998, 9994, 9986, 9976, 9962, 9945, 9925, 9903, 9877,
         9848, 9816, 9781, 9744, 9703, 9659, 9613, 9563, 9511, 9455,
         9397, 9336, 9272, 9205, 9135, 9063, 8988, 8910, 8829, 8746,
         8660, 8572, 8480, 8387, 8290, 8192, 8090, 7986, 7880, 7771,
         7660, 7547, 7431, 7314, 7193, 7071, 6947, 6820, 6691, 6561,
         6428, 6293, 6157, 6018, 5878, 5736, 5592, 5446, 5299, 5150,
         5000, 4848, 4695, 4540, 4384, 4226, 4067, 3907, 3746, 3584,
         3420, 3256, 3090, 2924, 2756, 2588, 2419, 2250, 2079, 1908,
         1736, 1564, 1392, 1219, 1045,  872,  698,  523,  349,  175, 0
    };
    deg %= 360;
    if (deg < 0) deg += 360;
    if (deg <= 90) return kCos[deg];
    if (deg <= 180) return -kCos[180 - deg];
    if (deg <= 270) return -kCos[deg - 180];
    return kCos[360 - deg];
}

int SinDeg10000(int deg) {
    return CosDeg10000(deg - 90);
}

int DayOfYear(const SYSTEMTIME& st) {
    static const int kMonthStart[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    int m = TigleDim::ClampInt(st.wMonth, 1, 12);
    int doy = kMonthStart[m - 1] + st.wDay;
    bool leap = ((st.wYear % 4 == 0 && st.wYear % 100 != 0) || (st.wYear % 400 == 0));
    if (leap && m > 2) ++doy;
    return doy;
}

void GetEffectiveSunHours(const SYSTEMTIME& st, int* outDay, int* outSunset, int* outNight) {
    if (!g_config.useSeasonalSun) {
        *outDay = g_config.dayStartHour;
        *outSunset = g_config.sunsetHour;
        *outNight = g_config.nightStartHour;
        return;
    }

    int doy = DayOfYear(st);
    int phaseDeg = ((doy + 10) * 360) / 365;
    // tan(declination) ~ -tan(23.44 deg) * cos(phase), scaled by 10000
    long long tanDecl = -(4336LL * CosDeg10000(phaseDeg)) / 10000LL;
    int lat = TigleDim::ClampInt(g_config.latitude, -65, 65);
    long long tanLat = (static_cast<long long>(SinDeg10000(lat)) * 10000LL) / CosDeg10000(lat);
    int cosOmega = TigleDim::ClampInt(static_cast<int>(-(tanLat * tanDecl) / 10000LL), -9999, 9999);

    int omegaDeg = 90;
    for (int d = 0; d <= 180; ++d) {
        if (CosDeg10000(d) <= cosOmega) {
            omegaDeg = d;
            break;
        }
    }

    int sunrise = TigleDim::ClampInt((720 - 4 * omegaDeg + 30) / 60, 4, 9);
    int sunset  = TigleDim::ClampInt((720 + 4 * omegaDeg + 30) / 60, 16, 21);
    *outDay = sunrise;
    *outSunset = sunset;
    *outNight = TigleDim::ClampInt(sunset + 2, 18, 23);
}

// Returns 0 (Day) .. 1000 (Full Night) with gradual hourly sunset ramp between sunsetHour and nightStartHour.
int ComputeNightPermille(const SYSTEMTIME& st) {
    int day = 7, sunset = 17, night = 19;
    GetEffectiveSunHours(st, &day, &sunset, &night);
    int hour = st.wHour;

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

void StopFade(HWND hwnd) {
    if (g_fade.active) {
        KillTimer(hwnd, FADE_TIMER_ID);
        g_fade.active = false;
    }
}

void StepFadeTick(HWND hwnd) {
    if (!g_fade.active) {
        KillTimer(hwnd, FADE_TIMER_ID);
        return;
    }

    ++g_fade.step;
    int permille = TigleDim::ClampInt((g_fade.step * 1000) / kFadeTotalSteps, 0, 1000);

    for (int i = 0; i < g_monitors.count; ++i) {
        auto& m = g_monitors.items[i];
        if (m.supportsBrightness) {
            int val = LerpInt(g_fade.startB[i], g_fade.targetB, permille);
            if (val != m.brightness) TigleDim::SetMonitorBrightnessPct(&m, val);
        }
        if (m.supportsContrast) {
            int val = LerpInt(g_fade.startC[i], g_fade.targetC, permille);
            if (val != m.contrast) TigleDim::SetMonitorContrastPct(&m, val);
        }
        if (m.supportsWarmth) {
            int val = LerpInt(g_fade.startW[i], g_fade.targetW, permille);
            if (val != m.warmth) TigleDim::SetMonitorWarmthPct(&m, val);
        }
    }

    if (TigleDim::IsFlyoutVisible(g_hwndFlyout)) {
        TigleDim::RefreshFlyout(g_hwndFlyout);
    }

    if (g_fade.step >= kFadeTotalSteps) {
        StopFade(hwnd);
    }
}

void ApplyAutoSchedule(HWND hwnd, bool forceApply) {
    SYSTEMTIME st = {};
    GetLocalTime(&st);
    int permille = ComputeNightPermille(st);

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
        StopFade(hwnd);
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

        if (forceApply) {
            StopFade(hwnd);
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
        } else {
            g_fade.active = true;
            g_fade.step = 0;
            g_fade.targetB = targetB;
            g_fade.targetC = targetC;
            g_fade.targetW = targetW;
            for (int i = 0; i < g_monitors.count; ++i) {
                g_fade.startB[i] = g_monitors.items[i].brightness;
                g_fade.startC[i] = g_monitors.items[i].contrast;
                g_fade.startW[i] = g_monitors.items[i].warmth;
            }
            SetTimer(hwnd, FADE_TIMER_ID, 250, nullptr);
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
                                       g_config.stepPercent, g_config.contrastStepPercent,
                                       g_config.presets, g_config.presetCount);
            }
            return 0;
        }

        case WM_TIMER: {
            if (wParam == SCHEDULE_TIMER_ID) {
                ApplyAutoSchedule(hwnd, false);
            } else if (wParam == FADE_TIMER_ID) {
                StepFadeTick(hwnd);
            }
            return 0;
        }

        case WM_DISPLAYCHANGE: {
            TigleDim::EnumerateControllableMonitors(&g_monitors);
            TigleDim::ApplyMonitorBrightnessBounds(&g_monitors, g_config.minBrightness, g_config.maxBrightness, TigleDim::kMaxMonitors);
            if (TigleDim::IsFlyoutVisible(g_hwndFlyout)) {
                TigleDim::RefreshFlyout(g_hwndFlyout);
            }
            return 0;
        }

        case WM_POWERBROADCAST: {
            if (wParam == PBT_APMRESUMEAUTOMATIC || wParam == PBT_APMRESUMESUSPEND) {
                TigleDim::EnumerateControllableMonitors(&g_monitors);
                TigleDim::ApplyMonitorBrightnessBounds(&g_monitors, g_config.minBrightness, g_config.maxBrightness, TigleDim::kMaxMonitors);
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
                    TigleDim::ApplyMonitorBrightnessBounds(&g_monitors, g_config.minBrightness, g_config.maxBrightness, TigleDim::kMaxMonitors);
                    if (TigleDim::IsFlyoutVisible(g_hwndFlyout)) {
                        TigleDim::RefreshFlyout(g_hwndFlyout);
                    }
                    break;
                case TigleDim::ID_TRAY_STARTUP:
                    TigleDim::ToggleStartup();
                    break;
                case TigleDim::ID_TRAY_RELOAD_CONFIG:
                    TigleDim::LoadConfig(&g_config);
                    TigleDim::ApplyMonitorBrightnessBounds(&g_monitors, g_config.minBrightness, g_config.maxBrightness, TigleDim::kMaxMonitors);
                    RegisterHotkeys(hwnd);
                    ApplyAutoSchedule(hwnd, true);
                    if (TigleDim::IsFlyoutVisible(g_hwndFlyout)) {
                        TigleDim::RefreshFlyout(g_hwndFlyout);
                    }
                    break;
                case TigleDim::ID_TRAY_EXIT:
                    DestroyWindow(hwnd);
                    break;
                default: {
                    UINT cmdId = LOWORD(wParam);
                    if (cmdId >= TigleDim::ID_TRAY_PRESET_BASE &&
                        cmdId < TigleDim::ID_TRAY_PRESET_BASE + static_cast<UINT>(g_config.presetCount)) {
                        StopFade(hwnd);
                        ApplyPresetProfile(&g_monitors, g_config.presets[cmdId - TigleDim::ID_TRAY_PRESET_BASE]);
                        if (TigleDim::IsFlyoutVisible(g_hwndFlyout)) {
                            TigleDim::RefreshFlyout(g_hwndFlyout);
                        }
                    }
                    break;
                }
            }
            return 0;
        }

        case WM_DESTROY: {
            KillTimer(hwnd, SCHEDULE_TIMER_ID);
            StopFade(hwnd);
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
    TigleDim::ApplyMonitorBrightnessBounds(&g_monitors, g_config.minBrightness, g_config.maxBrightness, TigleDim::kMaxMonitors);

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
