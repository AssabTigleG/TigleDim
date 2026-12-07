#pragma once
#include <windows.h>

namespace LumiTray {

constexpr int kMaxMonitors = 8;

enum class MonitorBackend {
    DdcCi,
    InternalLcd
};

struct MonitorInfo {
    MonitorBackend backend = MonitorBackend::DdcCi;
    HANDLE handle = nullptr; // Physical monitor handle (DdcCi) or \\.\LCD handle (InternalLcd)
    wchar_t name[128] = {};

    bool supportsBrightness = false;
    int brightness = 0;       // 0..100
    DWORD minBrightness = 0;
    DWORD maxBrightness = 100;

    bool supportsContrast = false;
    int contrast = 0;         // 0..100
    DWORD minContrast = 0;
    DWORD maxContrast = 100;
};

struct MonitorList {
    MonitorInfo items[kMaxMonitors] = {};
    int count = 0;
};

// Enumerates all controllable DDC/CI external monitors and internal LCD panel (if present).
void EnumerateControllableMonitors(MonitorList* list);

// Releases all physical monitor / device handles in list.
void ReleaseMonitors(MonitorList* list);

// Sets brightness (0..100) for a single monitor and updates its cached value.
bool SetMonitorBrightnessPct(MonitorInfo* mon, int pct);

// Sets contrast (0..100) for a single monitor and updates its cached value.
bool SetMonitorContrastPct(MonitorInfo* mon, int pct);

} // namespace LumiTray
