#pragma once
#include <windows.h>

namespace LumiTray {

struct AppConfig {
    UINT upModifiers = MOD_CONTROL | MOD_ALT;
    UINT upVk = VK_UP;
    wchar_t upLabel[64] = L"Ctrl + Alt + Up";

    UINT downModifiers = MOD_CONTROL | MOD_ALT;
    UINT downVk = VK_DOWN;
    wchar_t downLabel[64] = L"Ctrl + Alt + Down";

    int stepPercent = 10;
    bool syncAll = false;
    bool showContrast = true;
};

void LoadConfig(AppConfig* cfg);
bool SaveConfigBool(const wchar_t* key, bool value);

} // namespace LumiTray
