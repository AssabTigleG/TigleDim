#pragma once
#include <windows.h>

namespace TigleDim {

struct AppConfig {
    UINT upModifiers = MOD_CONTROL | MOD_ALT;
    UINT upVk = VK_UP;
    wchar_t upLabel[64] = L"Ctrl + Alt + Up";

    UINT downModifiers = MOD_CONTROL | MOD_ALT;
    UINT downVk = VK_DOWN;
    wchar_t downLabel[64] = L"Ctrl + Alt + Down";

    UINT contrastUpModifiers = MOD_CONTROL | MOD_ALT;
    UINT contrastUpVk = VK_RIGHT;
    wchar_t contrastUpLabel[64] = L"Ctrl + Alt + Right";

    UINT contrastDownModifiers = MOD_CONTROL | MOD_ALT;
    UINT contrastDownVk = VK_LEFT;
    wchar_t contrastDownLabel[64] = L"Ctrl + Alt + Left";

    UINT bothUpModifiers = MOD_CONTROL | MOD_SHIFT | MOD_ALT;
    UINT bothUpVk = VK_UP;
    wchar_t bothUpLabel[64] = L"Ctrl + Shift + Alt + Up";

    UINT bothDownModifiers = MOD_CONTROL | MOD_SHIFT | MOD_ALT;
    UINT bothDownVk = VK_DOWN;
    wchar_t bothDownLabel[64] = L"Ctrl + Shift + Alt + Down";

    UINT warmthUpModifiers = MOD_CONTROL | MOD_ALT;
    UINT warmthUpVk = VK_PRIOR;
    wchar_t warmthUpLabel[64] = L"Ctrl + Alt + PageUp";

    UINT warmthDownModifiers = MOD_CONTROL | MOD_ALT;
    UINT warmthDownVk = VK_NEXT;
    wchar_t warmthDownLabel[64] = L"Ctrl + Alt + PageDown";

    int stepPercent = 10;
    int contrastStepPercent = 10;
    int warmthStepPercent = 10;
    bool syncAll = false;
    bool showContrast = true;
    bool showWarmth = true;
    bool linkBoth = false;

    bool autoSchedule = false;
    bool useSeasonalSun = true;
    int dayStartHour = 7;
    int sunsetHour = 17;
    int nightStartHour = 19;
    int dayBrightness = 70;
    int dayContrast = 50;
    int dayWarmth = 0;
    int nightBrightness = 25;
    int nightContrast = 30;
    int nightWarmth = 90;
};

void LoadConfig(AppConfig* cfg);
bool SaveConfigBool(const wchar_t* key, bool value);
bool SaveConfigInt(const wchar_t* key, int value);

} // namespace TigleDim
