#pragma once
#include <windows.h>

namespace TigleDim {

constexpr int kMaxMonitors = 8;

enum class MonitorBackend {
    DdcCi,
    InternalLcd
};

struct MonitorInfo {
    MonitorBackend backend = MonitorBackend::DdcCi;
    HANDLE handle = nullptr; // Physical monitor handle (DdcCi, can be 0) or \\.\LCD handle
    bool hasHandle = false;
    wchar_t name[128] = {};
    wchar_t deviceName[32] = {};

    bool supportsBrightness = false;
    int brightness = 0;       // 0..100 (mapped to [minBrightness, maxBrightness])
    DWORD hwMinBrightness = 0;
    DWORD hwMaxBrightness = 100;
    DWORD minBrightness = 0;
    DWORD maxBrightness = 100;
    DWORD rawBrightness = 0;

    bool supportsContrast = false;
    int contrast = 0;         // 0..100
    DWORD minContrast = 0;
    DWORD maxContrast = 100;

    bool supportsWarmth = false;
    int warmth = 0;           // 0..100 (0 = 6500K neutral, 100 = 3400K halogen)
};

// Converts warmth percentage (0..100) to approximate color temperature in Kelvin (6500..3400).
inline int WarmthPctToKelvin(int pct) {
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    return 6500 - pct * 31;
}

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

// Sets color warmth (0..100) via software gamma ramp and updates cached value.
bool SetMonitorWarmthPct(MonitorInfo* mon, int pct);

// Resets warmth to 0% (neutral 6500K) on all monitors with warmth > 0.
void ResetAllWarmth(MonitorList* list);

// Applies per-monitor min/max brightness percentage clamping onto hardware bounds.
void ApplyMonitorBrightnessBounds(MonitorList* list, const int* minPct, const int* maxPct, int count);

} // namespace TigleDim
