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

    int stepPercent = 10;
    int contrastStepPercent = 10;
    bool syncAll = false;
    bool showContrast = true;
};

void LoadConfig(AppConfig* cfg);
bool SaveConfigBool(const wchar_t* key, bool value);

} // namespace TigleDim
