#pragma once
#include <windows.h>
#include "monitors.hpp"

namespace TigleDim {

constexpr int kMaxPresets = 8;

struct PresetProfile {
    wchar_t name[32];
    int brightness; // -1 = unchanged (set by LoadConfig)
    int contrast;
    int warmth;
};

struct AppConfig {
    UINT upModifiers;
    UINT upVk;
    wchar_t upLabel[64];

    UINT downModifiers;
    UINT downVk;
    wchar_t downLabel[64];

    UINT contrastUpModifiers;
    UINT contrastUpVk;
    wchar_t contrastUpLabel[64];

    UINT contrastDownModifiers;
    UINT contrastDownVk;
    wchar_t contrastDownLabel[64];

    UINT bothUpModifiers;
    UINT bothUpVk;
    wchar_t bothUpLabel[64];

    UINT bothDownModifiers;
    UINT bothDownVk;
    wchar_t bothDownLabel[64];

    UINT warmthUpModifiers;
    UINT warmthUpVk;
    wchar_t warmthUpLabel[64];

    UINT warmthDownModifiers;
    UINT warmthDownVk;
    wchar_t warmthDownLabel[64];

    int stepPercent;
    int contrastStepPercent;
    int warmthStepPercent;
    bool syncAll;
    bool showContrast;
    bool showWarmth;
    bool linkBoth;

    bool autoSchedule;
    bool autoBrightness;
    bool autoContrast;
    bool autoWarmth;
    int autoIntervalMin;
    int fadeSeconds;
    bool useSeasonalSun;
    int latitudeX100;
    int longitudeX100;
    wchar_t locationName[64];
    int dayStartHour;
    int sunsetHour;
    int nightStartHour;
    int dayBrightness;
    int dayContrast;
    int dayWarmth;
    int nightBrightness;
    int nightContrast;
    int nightWarmth;

    int minBrightness[kMaxMonitors];
    int maxBrightness[kMaxMonitors];

    PresetProfile presets[kMaxPresets];
    int presetCount;
};

void LoadConfig(AppConfig* cfg);
bool SaveConfigBool(const wchar_t* key, bool value);
bool SaveConfigInt(const wchar_t* key, int value);
bool SaveConfigString(const wchar_t* key, const wchar_t* value);
bool SaveConfigCoordX100(const wchar_t* key, int valX100);

} // namespace TigleDim
