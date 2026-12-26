#include "config.hpp"
#include "strutil.hpp"

namespace TigleDim {

static void TrimWhitespace(wchar_t* str) {
    if (!str) return;
    wchar_t* start = str;
    while (*start == L' ' || *start == L'\t') ++start;
    size_t len = StrLen(start);
    while (len > 0 && (start[len - 1] == L' ' || start[len - 1] == L'\t')) {
        --len;
    }
    if (start != str) {
        for (size_t i = 0; i < len; ++i) {
            str[i] = start[i];
        }
    }
    str[len] = L'\0';
}

static UINT ParseVirtualKey(const wchar_t* token) {
    if (!token || token[0] == L'\0') return 0;

    if (token[1] == L'\0') {
        wchar_t ch = ToUpperAscii(token[0]);
        if ((ch >= L'0' && ch <= L'9') || (ch >= L'A' && ch <= L'Z')) {
            return static_cast<UINT>(ch);
        }
        return 0;
    }

    if (token[0] == L'F' || token[0] == L'f') {
        bool ok = false;
        int fn = ParseInt(token + 1, &ok);
        if (ok && fn >= 1 && fn <= 24) {
            return static_cast<UINT>(VK_F1 + (fn - 1));
        }
    }

    if (StrEqI(token, L"Up")) return VK_UP;
    if (StrEqI(token, L"Down")) return VK_DOWN;
    if (StrEqI(token, L"Left")) return VK_LEFT;
    if (StrEqI(token, L"Right")) return VK_RIGHT;
    if (StrEqI(token, L"PageUp") || StrEqI(token, L"PgUp")) return VK_PRIOR;
    if (StrEqI(token, L"PageDown") || StrEqI(token, L"PgDn")) return VK_NEXT;
    if (StrEqI(token, L"Plus") || StrEqI(token, L"Add")) return VK_OEM_PLUS;
    if (StrEqI(token, L"Minus") || StrEqI(token, L"Subtract")) return VK_OEM_MINUS;

    return 0;
}

static bool ParseHotkeyString(const wchar_t* spec, UINT* outMods, UINT* outVk) {
    if (!spec || spec[0] == L'\0') return false;

    wchar_t buf[64] = {};
    StrCopy(buf, _countof(buf), spec);

    UINT mods = 0;
    UINT vk = 0;
    wchar_t* p = buf;
    while (*p != L'\0') {
        wchar_t* sep = p;
        while (*sep != L'\0' && *sep != L'+') ++sep;
        bool hasMore = (*sep == L'+');
        *sep = L'\0';

        TrimWhitespace(p);
        if (StrEqI(p, L"Ctrl") || StrEqI(p, L"Control")) {
            mods |= MOD_CONTROL;
        } else if (StrEqI(p, L"Alt")) {
            mods |= MOD_ALT;
        } else if (StrEqI(p, L"Shift")) {
            mods |= MOD_SHIFT;
        } else if (StrEqI(p, L"Win")) {
            mods |= MOD_WIN;
        } else if (*p != L'\0') {
            vk = ParseVirtualKey(p);
        }

        p = hasMore ? (sep + 1) : sep;
    }

    if (mods == 0 || vk == 0) return false;
    *outMods = mods;
    *outVk = vk;
    return true;
}

static bool GetIniPath(wchar_t* outPath, size_t outCount) {
    if (!outPath || outCount == 0) return false;
    DWORD len = GetModuleFileNameW(nullptr, outPath, static_cast<DWORD>(outCount));
    if (len == 0 || len >= outCount) return false;

    wchar_t* lastSlash = StrFindLast(outPath, L'\\');
    if (!lastSlash) return false;
    StrCopy(lastSlash + 1, outCount - static_cast<size_t>((lastSlash + 1) - outPath), L"TigleDim.ini");
    return true;
}

static void SetDefaultPresets(AppConfig* cfg) {
    struct Def { const wchar_t* n; int b; int c; int w; };
    static const Def kDefaults[] = {
        { L"Coding",  70, 50,  0 },
        { L"Movie",   50, 60, 20 },
        { L"Reading", 45, 40, 50 },
        { L"Night",   20, 30, 85 }
    };
    cfg->presetCount = 4;
    for (int i = 0; i < 4; ++i) {
        StrCopy(cfg->presets[i].name, _countof(cfg->presets[i].name), kDefaults[i].n);
        cfg->presets[i].brightness = kDefaults[i].b;
        cfg->presets[i].contrast = kDefaults[i].c;
        cfg->presets[i].warmth = kDefaults[i].w;
    }
}

static void LoadPresetsFromIni(AppConfig* cfg, const wchar_t* iniPath) {
    SetDefaultPresets(cfg);
    if (!iniPath) return;

    wchar_t listBuf[256] = {};
    GetPrivateProfileStringW(L"TigleDim", L"Presets", L"", listBuf, _countof(listBuf), iniPath);
    TrimWhitespace(listBuf);

    if (listBuf[0] != L'\0') {
        cfg->presetCount = 0;
        wchar_t* p = listBuf;
        while (*p != L'\0' && cfg->presetCount < kMaxPresets) {
            wchar_t* sep = p;
            while (*sep != L'\0' && *sep != L',') ++sep;
            bool hasMore = (*sep == L',');
            *sep = L'\0';
            TrimWhitespace(p);
            if (*p != L'\0') {
                PresetProfile& pr = cfg->presets[cfg->presetCount++];
                pr = PresetProfile{};
                pr.brightness = -1;
                pr.contrast = -1;
                pr.warmth = -1;
                StrCopy(pr.name, _countof(pr.name), p);
            }
            p = hasMore ? (sep + 1) : sep;
        }
    }

    for (int i = 0; i < cfg->presetCount; ++i) {
        PresetProfile& pr = cfg->presets[i];
        wchar_t sec[64] = {};
        wsprintfW(sec, L"Preset.%s", pr.name);
        int b = static_cast<int>(GetPrivateProfileIntW(sec, L"Brightness", pr.brightness, iniPath));
        int c = static_cast<int>(GetPrivateProfileIntW(sec, L"Contrast", pr.contrast, iniPath));
        int w = static_cast<int>(GetPrivateProfileIntW(sec, L"Warmth", pr.warmth, iniPath));
        pr.brightness = (b >= 0) ? ClampInt(b, 0, 100) : -1;
        pr.contrast   = (c >= 0) ? ClampInt(c, 0, 100) : -1;
        pr.warmth     = (w >= 0) ? ClampInt(w, 0, 100) : -1;
    }
}

static void InitConfigDefaults(AppConfig* cfg) {
    SecureZeroMemory(cfg, sizeof(*cfg));
    cfg->upModifiers = MOD_CONTROL | MOD_ALT;
    cfg->upVk = VK_UP;
    StrCopy(cfg->upLabel, _countof(cfg->upLabel), L"Ctrl + Alt + Up");

    cfg->downModifiers = MOD_CONTROL | MOD_ALT;
    cfg->downVk = VK_DOWN;
    StrCopy(cfg->downLabel, _countof(cfg->downLabel), L"Ctrl + Alt + Down");

    cfg->contrastUpModifiers = MOD_CONTROL | MOD_ALT;
    cfg->contrastUpVk = VK_RIGHT;
    StrCopy(cfg->contrastUpLabel, _countof(cfg->contrastUpLabel), L"Ctrl + Alt + Right");

    cfg->contrastDownModifiers = MOD_CONTROL | MOD_ALT;
    cfg->contrastDownVk = VK_LEFT;
    StrCopy(cfg->contrastDownLabel, _countof(cfg->contrastDownLabel), L"Ctrl + Alt + Left");

    cfg->bothUpModifiers = MOD_CONTROL | MOD_SHIFT | MOD_ALT;
    cfg->bothUpVk = VK_UP;
    StrCopy(cfg->bothUpLabel, _countof(cfg->bothUpLabel), L"Ctrl + Shift + Alt + Up");

    cfg->bothDownModifiers = MOD_CONTROL | MOD_SHIFT | MOD_ALT;
    cfg->bothDownVk = VK_DOWN;
    StrCopy(cfg->bothDownLabel, _countof(cfg->bothDownLabel), L"Ctrl + Shift + Alt + Down");

    cfg->warmthUpModifiers = MOD_CONTROL | MOD_ALT;
    cfg->warmthUpVk = VK_PRIOR;
    StrCopy(cfg->warmthUpLabel, _countof(cfg->warmthUpLabel), L"Ctrl + Alt + PageUp");

    cfg->warmthDownModifiers = MOD_CONTROL | MOD_ALT;
    cfg->warmthDownVk = VK_NEXT;
    StrCopy(cfg->warmthDownLabel, _countof(cfg->warmthDownLabel), L"Ctrl + Alt + PageDown");

    cfg->stepPercent = 10;
    cfg->contrastStepPercent = 10;
    cfg->warmthStepPercent = 10;
    cfg->showContrast = true;
    cfg->showWarmth = true;
    cfg->autoBrightness = true;
    cfg->autoContrast = true;
    cfg->autoWarmth = true;
    cfg->autoIntervalMin = 30;
    cfg->fadeSeconds = 30;
    cfg->useSeasonalSun = true;
    cfg->latitudeX100 = 3400;
    cfg->longitudeX100 = 7200;
    cfg->locationName[0] = L'\0';
    cfg->dayStartHour = 7;
    cfg->sunsetHour = 17;
    cfg->nightStartHour = 19;
    cfg->dayBrightness = 70;
    cfg->dayContrast = 50;
    cfg->nightBrightness = 25;
    cfg->nightContrast = 30;
    cfg->nightWarmth = 90;

    for (int i = 0; i < kMaxMonitors; ++i) {
        cfg->minBrightness[i] = 0;
        cfg->maxBrightness[i] = 100;
    }
    SetDefaultPresets(cfg);
}

void LoadConfig(AppConfig* cfg) {
    if (!cfg) return;
    InitConfigDefaults(cfg);

    wchar_t iniPath[MAX_PATH] = {};
    if (!GetIniPath(iniPath, MAX_PATH) || GetFileAttributesW(iniPath) == INVALID_FILE_ATTRIBUTES) {
        return;
    }

    wchar_t buf[64] = {};
    UINT mods = 0, vk = 0;

    GetPrivateProfileStringW(L"TigleDim", L"HotkeyUp", L"Ctrl+Alt+Up", buf, _countof(buf), iniPath);
    if (ParseHotkeyString(buf, &mods, &vk)) {
        cfg->upModifiers = mods;
        cfg->upVk = vk;
        StrCopy(cfg->upLabel, _countof(cfg->upLabel), buf);
    }

    GetPrivateProfileStringW(L"TigleDim", L"HotkeyDown", L"Ctrl+Alt+Down", buf, _countof(buf), iniPath);
    if (ParseHotkeyString(buf, &mods, &vk)) {
        cfg->downModifiers = mods;
        cfg->downVk = vk;
        StrCopy(cfg->downLabel, _countof(cfg->downLabel), buf);
    }

    GetPrivateProfileStringW(L"TigleDim", L"ContrastHotkeyUp", L"Ctrl+Alt+Right", buf, _countof(buf), iniPath);
    if (ParseHotkeyString(buf, &mods, &vk)) {
        cfg->contrastUpModifiers = mods;
        cfg->contrastUpVk = vk;
        StrCopy(cfg->contrastUpLabel, _countof(cfg->contrastUpLabel), buf);
    }

    GetPrivateProfileStringW(L"TigleDim", L"ContrastHotkeyDown", L"Ctrl+Alt+Left", buf, _countof(buf), iniPath);
    if (ParseHotkeyString(buf, &mods, &vk)) {
        cfg->contrastDownModifiers = mods;
        cfg->contrastDownVk = vk;
        StrCopy(cfg->contrastDownLabel, _countof(cfg->contrastDownLabel), buf);
    }

    GetPrivateProfileStringW(L"TigleDim", L"BothHotkeyUp", L"Ctrl+Shift+Alt+Up", buf, _countof(buf), iniPath);
    if (ParseHotkeyString(buf, &mods, &vk)) {
        cfg->bothUpModifiers = mods;
        cfg->bothUpVk = vk;
        StrCopy(cfg->bothUpLabel, _countof(cfg->bothUpLabel), buf);
    }

    GetPrivateProfileStringW(L"TigleDim", L"BothHotkeyDown", L"Ctrl+Shift+Alt+Down", buf, _countof(buf), iniPath);
    if (ParseHotkeyString(buf, &mods, &vk)) {
        cfg->bothDownModifiers = mods;
        cfg->bothDownVk = vk;
        StrCopy(cfg->bothDownLabel, _countof(cfg->bothDownLabel), buf);
    }

    GetPrivateProfileStringW(L"TigleDim", L"WarmthHotkeyUp", L"Ctrl+Alt+PageUp", buf, _countof(buf), iniPath);
    if (ParseHotkeyString(buf, &mods, &vk)) {
        cfg->warmthUpModifiers = mods;
        cfg->warmthUpVk = vk;
        StrCopy(cfg->warmthUpLabel, _countof(cfg->warmthUpLabel), buf);
    }

    GetPrivateProfileStringW(L"TigleDim", L"WarmthHotkeyDown", L"Ctrl+Alt+PageDown", buf, _countof(buf), iniPath);
    if (ParseHotkeyString(buf, &mods, &vk)) {
        cfg->warmthDownModifiers = mods;
        cfg->warmthDownVk = vk;
        StrCopy(cfg->warmthDownLabel, _countof(cfg->warmthDownLabel), buf);
    }

    int step = static_cast<int>(GetPrivateProfileIntW(L"TigleDim", L"Step", 10, iniPath));
    cfg->stepPercent = ClampInt(step, 1, 50);
    int cStep = static_cast<int>(GetPrivateProfileIntW(L"TigleDim", L"ContrastStep", cfg->stepPercent, iniPath));
    cfg->contrastStepPercent = ClampInt(cStep, 1, 50);
    int wStep = static_cast<int>(GetPrivateProfileIntW(L"TigleDim", L"WarmthStep", 10, iniPath));
    cfg->warmthStepPercent = ClampInt(wStep, 1, 50);
    cfg->syncAll = (GetPrivateProfileIntW(L"TigleDim", L"SyncAll", 0, iniPath) != 0);
    cfg->showContrast = (GetPrivateProfileIntW(L"TigleDim", L"ShowContrast", 1, iniPath) != 0);
    cfg->showWarmth = (GetPrivateProfileIntW(L"TigleDim", L"ShowWarmth", 1, iniPath) != 0);
    cfg->linkBoth = (GetPrivateProfileIntW(L"TigleDim", L"LinkBoth", 0, iniPath) != 0);

    cfg->autoSchedule = (GetPrivateProfileIntW(L"TigleDim", L"AutoSchedule", 0, iniPath) != 0);
    cfg->autoBrightness = (GetPrivateProfileIntW(L"TigleDim", L"AutoBrightness", 1, iniPath) != 0);
    cfg->autoContrast = (GetPrivateProfileIntW(L"TigleDim", L"AutoContrast", 1, iniPath) != 0);
    cfg->autoWarmth = (GetPrivateProfileIntW(L"TigleDim", L"AutoWarmth", 1, iniPath) != 0);
    cfg->autoIntervalMin = ClampInt(static_cast<int>(GetPrivateProfileIntW(L"TigleDim", L"AutoIntervalMin", 30, iniPath)), 1, 60);
    cfg->fadeSeconds = ClampInt(static_cast<int>(GetPrivateProfileIntW(L"TigleDim", L"FadeSeconds", 30, iniPath)), 0, 120);
    cfg->useSeasonalSun = (GetPrivateProfileIntW(L"TigleDim", L"AutoSun", 1, iniPath) != 0);
    GetPrivateProfileStringW(L"TigleDim", L"Latitude", L"34", buf, _countof(buf), iniPath);
    int parsedCoord = 0;
    if (ParseCoordX100(buf, &parsedCoord)) {
        cfg->latitudeX100 = ClampInt(parsedCoord, -6500, 6500);
    }
    GetPrivateProfileStringW(L"TigleDim", L"Longitude", L"72", buf, _countof(buf), iniPath);
    if (ParseCoordX100(buf, &parsedCoord)) {
        cfg->longitudeX100 = ClampInt(parsedCoord, -18000, 18000);
    }
    GetPrivateProfileStringW(L"TigleDim", L"LocationName", L"", cfg->locationName, _countof(cfg->locationName), iniPath);
    TrimWhitespace(cfg->locationName);
    cfg->dayStartHour = ClampInt(static_cast<int>(GetPrivateProfileIntW(L"TigleDim", L"DayStartHour", 7, iniPath)), 0, 23);
    cfg->sunsetHour = ClampInt(static_cast<int>(GetPrivateProfileIntW(L"TigleDim", L"SunsetHour", 17, iniPath)), 0, 23);
    cfg->nightStartHour = ClampInt(static_cast<int>(GetPrivateProfileIntW(L"TigleDim", L"NightStartHour", 19, iniPath)), 0, 23);
    cfg->dayBrightness = ClampInt(static_cast<int>(GetPrivateProfileIntW(L"TigleDim", L"DayBrightness", 70, iniPath)), 0, 100);
    cfg->dayContrast = ClampInt(static_cast<int>(GetPrivateProfileIntW(L"TigleDim", L"DayContrast", 50, iniPath)), 0, 100);
    cfg->dayWarmth = ClampInt(static_cast<int>(GetPrivateProfileIntW(L"TigleDim", L"DayWarmth", 0, iniPath)), 0, 100);
    cfg->nightBrightness = ClampInt(static_cast<int>(GetPrivateProfileIntW(L"TigleDim", L"NightBrightness", 25, iniPath)), 0, 100);
    cfg->nightContrast = ClampInt(static_cast<int>(GetPrivateProfileIntW(L"TigleDim", L"NightContrast", 30, iniPath)), 0, 100);
    cfg->nightWarmth = ClampInt(static_cast<int>(GetPrivateProfileIntW(L"TigleDim", L"NightWarmth", 90, iniPath)), 0, 100);

    for (int i = 0; i < kMaxMonitors; ++i) {
        wchar_t keyMin[32] = {};
        wchar_t keyMax[32] = {};
        wsprintfW(keyMin, L"MinBrightness%d", i);
        wsprintfW(keyMax, L"MaxBrightness%d", i);
        int lo = ClampInt(static_cast<int>(GetPrivateProfileIntW(L"TigleDim", keyMin, 0, iniPath)), 0, 95);
        int hi = ClampInt(static_cast<int>(GetPrivateProfileIntW(L"TigleDim", keyMax, 100, iniPath)), lo + 5, 100);
        cfg->minBrightness[i] = lo;
        cfg->maxBrightness[i] = hi;
    }

    LoadPresetsFromIni(cfg, iniPath);
}

bool SaveConfigBool(const wchar_t* key, bool value) {
    if (!key) return false;
    wchar_t iniPath[MAX_PATH] = {};
    if (!GetIniPath(iniPath, MAX_PATH)) return false;
    return WritePrivateProfileStringW(L"TigleDim", key, value ? L"1" : L"0", iniPath) == TRUE;
}

bool SaveConfigInt(const wchar_t* key, int value) {
    if (!key) return false;
    wchar_t iniPath[MAX_PATH] = {};
    if (!GetIniPath(iniPath, MAX_PATH)) return false;
    wchar_t buf[16] = {};
    wsprintfW(buf, L"%d", value);
    return WritePrivateProfileStringW(L"TigleDim", key, buf, iniPath) == TRUE;
}

bool SaveConfigString(const wchar_t* key, const wchar_t* value) {
    if (!key) return false;
    wchar_t iniPath[MAX_PATH] = {};
    if (!GetIniPath(iniPath, MAX_PATH)) return false;
    return WritePrivateProfileStringW(L"TigleDim", key, value ? value : L"", iniPath) == TRUE;
}

bool SaveConfigCoordX100(const wchar_t* key, int valX100) {
    wchar_t buf[24] = {};
    FormatCoordX100(valX100, buf, _countof(buf));
    return SaveConfigString(key, buf);
}

} // namespace TigleDim
