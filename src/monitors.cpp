#include "monitors.hpp"
#include "strutil.hpp"
#include <physicalmonitorenumerationapi.h>
#include <highlevelmonitorconfigurationapi.h>
#include <winioctl.h>

#pragma comment(lib, "dxva2.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")

namespace TigleDim {

namespace {

#ifndef FILE_DEVICE_VIDEO
#define FILE_DEVICE_VIDEO 0x00000023
#endif

constexpr DWORD kIoctlQuerySupportedBrightness = CTL_CODE(FILE_DEVICE_VIDEO, 0x125, METHOD_BUFFERED, FILE_ANY_ACCESS);
constexpr DWORD kIoctlQueryDisplayBrightness   = CTL_CODE(FILE_DEVICE_VIDEO, 0x126, METHOD_BUFFERED, FILE_ANY_ACCESS);
constexpr DWORD kIoctlSetDisplayBrightness     = CTL_CODE(FILE_DEVICE_VIDEO, 0x127, METHOD_BUFFERED, FILE_ANY_ACCESS);

struct DisplayBrightness {
    UCHAR ucDisplayPolicy;
    UCHAR ucACBrightness;
    UCHAR ucDCBrightness;
};

int ToPercent(DWORD val, DWORD minVal, DWORD maxVal) {
    if (maxVal <= minVal) return 0;
    if (val <= minVal) return 0;
    if (val >= maxVal) return 100;
    return static_cast<int>(((val - minVal) * 100 + (maxVal - minVal) / 2) / (maxVal - minVal));
}

DWORD FromPercent(int pct, DWORD minVal, DWORD maxVal) {
    pct = ClampInt(pct, 0, 100);
    if (maxVal <= minVal) return minVal;
    return minVal + static_cast<DWORD>((static_cast<unsigned long long>(pct) * (maxVal - minVal) + 50) / 100);
}

void DetectWarmth(MonitorInfo* info) {
    if (!info || info->deviceName[0] == L'\0') return;
    HDC hdc = CreateDCW(L"DISPLAY", info->deviceName, nullptr, nullptr);
    if (!hdc) return;

    WORD ramp[3][256] = {};
    if (GetDeviceGammaRamp(hdc, ramp)) {
        info->supportsWarmth = true;
        // Blue channel at index 255: 10000 (0% / 6500K) -> 5100 (100% / 3400K), safely above Windows 0.50 floor
        int bRatio = static_cast<int>((static_cast<unsigned long long>(ramp[2][255]) * 10000 + 32767) / 65535);
        int pct = (10000 - bRatio + 24) / 49;
        info->warmth = ClampInt(pct, 0, 100);
    }
    DeleteDC(hdc);
}

BOOL CALLBACK MonitorEnumProc(HMONITOR hMonitor, HDC, LPRECT, LPARAM dwData) {
    auto* list = reinterpret_cast<MonitorList*>(dwData);
    if (!list || list->count >= kMaxMonitors) {
        return FALSE;
    }

    MONITORINFOEXW mi = {};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(hMonitor, &mi);

    DWORD physCount = 0;
    if (!GetNumberOfPhysicalMonitorsFromHMONITOR(hMonitor, &physCount) || physCount == 0) {
        return TRUE;
    }

    auto* phys = static_cast<PHYSICAL_MONITOR*>(
        HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, physCount * sizeof(PHYSICAL_MONITOR)));
    if (!phys) {
        return TRUE;
    }

    if (GetPhysicalMonitorsFromHMONITOR(hMonitor, physCount, phys)) {
        for (DWORD i = 0; i < physCount; ++i) {
            if (list->count >= kMaxMonitors) {
                DestroyPhysicalMonitor(phys[i].hPhysicalMonitor);
                continue;
            }

            DWORD minB = 0, curB = 0, maxB = 0;
            bool hasB = (GetMonitorBrightness(phys[i].hPhysicalMonitor, &minB, &curB, &maxB) == TRUE);

            DWORD minC = 0, curC = 0, maxC = 0;
            bool hasC = (GetMonitorContrast(phys[i].hPhysicalMonitor, &minC, &curC, &maxC) == TRUE);

            if (!hasB && !hasC) {
                DestroyPhysicalMonitor(phys[i].hPhysicalMonitor);
                continue;
            }

            MonitorInfo& info = list->items[list->count++];
            info = MonitorInfo{};
            info.backend = MonitorBackend::DdcCi;
            info.handle = phys[i].hPhysicalMonitor;
            info.hasHandle = true;
            StrCopy(info.deviceName, _countof(info.deviceName), mi.szDevice);
            DetectWarmth(&info);

            if (phys[i].szPhysicalMonitorDescription[0] != L'\0') {
                StrCopy(info.name, _countof(info.name), phys[i].szPhysicalMonitorDescription);
            } else {
                wsprintfW(info.name, L"Display %d", list->count);
            }

            if (hasB) {
                info.supportsBrightness = true;
                info.hwMinBrightness = minB;
                info.hwMaxBrightness = maxB;
                info.minBrightness = minB;
                info.maxBrightness = maxB;
                info.rawBrightness = curB;
                info.brightness = ToPercent(curB, minB, maxB);
            }
            if (hasC) {
                info.supportsContrast = true;
                info.minContrast = minC;
                info.maxContrast = maxC;
                info.contrast = ToPercent(curC, minC, maxC);
            }
        }
    }

    HeapFree(GetProcessHeap(), 0, phys);
    return TRUE;
}

void TryAddInternalLcd(MonitorList* list) {
    if (!list || list->count >= kMaxMonitors) return;

    HANDLE hLcd = CreateFileW(
        L"\\\\.\\LCD",
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        0,
        nullptr);
    if (hLcd == INVALID_HANDLE_VALUE) {
        return;
    }

    BYTE supported[256] = {};
    DWORD bytesReturned = 0;
    DisplayBrightness db = {};
    if (DeviceIoControl(hLcd, kIoctlQuerySupportedBrightness, nullptr, 0, supported, sizeof(supported), &bytesReturned, nullptr) &&
        bytesReturned > 0 &&
        DeviceIoControl(hLcd, kIoctlQueryDisplayBrightness, nullptr, 0, &db, sizeof(db), &bytesReturned, nullptr)) {

        SYSTEM_POWER_STATUS sps = {};
        bool onAc = (GetSystemPowerStatus(&sps) && sps.ACLineStatus == 1);
        UCHAR curLevel = onAc ? db.ucACBrightness : db.ucDCBrightness;

        MonitorInfo& info = list->items[list->count++];
        info = MonitorInfo{};
        info.backend = MonitorBackend::InternalLcd;
        info.handle = hLcd;
        info.hasHandle = true;
        StrCopy(info.name, _countof(info.name), L"Internal Display");

        DISPLAY_DEVICEW dd = {};
        dd.cb = sizeof(dd);
        for (DWORD idx = 0; EnumDisplayDevicesW(nullptr, idx, &dd, 0); ++idx) {
            if (dd.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) {
                StrCopy(info.deviceName, _countof(info.deviceName), dd.DeviceName);
                break;
            }
        }
        DetectWarmth(&info);
        info.supportsBrightness = true;
        info.hwMinBrightness = 0;
        info.hwMaxBrightness = 100;
        info.minBrightness = 0;
        info.maxBrightness = 100;
        info.rawBrightness = static_cast<DWORD>(ClampInt(static_cast<int>(curLevel), 0, 100));
        info.brightness = static_cast<int>(info.rawBrightness);
        info.supportsContrast = false;
        return;
    }

    CloseHandle(hLcd);
}

} // namespace

void EnumerateControllableMonitors(MonitorList* list) {
    if (!list) return;
    ReleaseMonitors(list);

    EnumDisplayMonitors(nullptr, nullptr, MonitorEnumProc, reinterpret_cast<LPARAM>(list));
    TryAddInternalLcd(list);
}

void ReleaseMonitors(MonitorList* list) {
    if (!list) return;
    for (int i = 0; i < list->count; ++i) {
        if (list->items[i].hasHandle) {
            if (list->items[i].backend == MonitorBackend::DdcCi) {
                DestroyPhysicalMonitor(list->items[i].handle);
            } else {
                CloseHandle(list->items[i].handle);
            }
            list->items[i].handle = nullptr;
            list->items[i].hasHandle = false;
        }
    }
    list->count = 0;
}

bool SetMonitorBrightnessPct(MonitorInfo* mon, int pct) {
    if (!mon || !mon->supportsBrightness || !mon->hasHandle) return false;
    pct = ClampInt(pct, 0, 100);

    if (mon->backend == MonitorBackend::DdcCi) {
        DWORD raw = FromPercent(pct, mon->minBrightness, mon->maxBrightness);
        BOOL ok = SetMonitorBrightness(mon->handle, raw);
        if (!ok) {
            Sleep(20);
            ok = SetMonitorBrightness(mon->handle, raw);
        }
        if (ok) {
            mon->rawBrightness = raw;
            mon->brightness = pct;
            return true;
        }
        return false;
    }

    DWORD raw = FromPercent(pct, mon->minBrightness, mon->maxBrightness);
    DisplayBrightness db = {};
    db.ucDisplayPolicy = 0x03; // Apply to both AC and DC
    db.ucACBrightness = static_cast<UCHAR>(raw);
    db.ucDCBrightness = static_cast<UCHAR>(raw);
    DWORD bytesReturned = 0;
    if (DeviceIoControl(mon->handle, kIoctlSetDisplayBrightness, &db, sizeof(db), nullptr, 0, &bytesReturned, nullptr)) {
        mon->rawBrightness = raw;
        mon->brightness = pct;
        return true;
    }
    return false;
}

bool SetMonitorContrastPct(MonitorInfo* mon, int pct) {
    if (!mon || !mon->supportsContrast || !mon->hasHandle || mon->backend != MonitorBackend::DdcCi) {
        return false;
    }
    pct = ClampInt(pct, 0, 100);
    DWORD raw = FromPercent(pct, mon->minContrast, mon->maxContrast);
    BOOL ok = SetMonitorContrast(mon->handle, raw);
    if (!ok) {
        Sleep(20);
        ok = SetMonitorContrast(mon->handle, raw);
    }
    if (ok) {
        mon->contrast = pct;
        return true;
    }
    return false;
}

bool SetMonitorWarmthPct(MonitorInfo* mon, int pct) {
    if (!mon || !mon->supportsWarmth || mon->deviceName[0] == L'\0') {
        return false;
    }
    pct = ClampInt(pct, 0, 100);

    HDC hdc = CreateDCW(L"DISPLAY", mon->deviceName, nullptr, nullptr);
    if (!hdc) return false;

    // Keep bScale >= 5100 (0.51) so Windows WDDM SetDeviceGammaRamp accepts all 0..100% values without registry unlock
    const unsigned long long gScale = static_cast<unsigned long long>(10000 - 26 * pct);
    const unsigned long long bScale = static_cast<unsigned long long>(10000 - 49 * pct);

    WORD ramp[3][256] = {};
    for (int i = 0; i < 256; ++i) {
        unsigned long long base = static_cast<unsigned long long>(i) * 257ULL;
        ramp[0][i] = static_cast<WORD>(base);
        ramp[1][i] = static_cast<WORD>((base * gScale + 5000ULL) / 10000ULL);
        ramp[2][i] = static_cast<WORD>((base * bScale + 5000ULL) / 10000ULL);
    }

    BOOL ok = SetDeviceGammaRamp(hdc, ramp);
    DeleteDC(hdc);

    if (ok) {
        mon->warmth = pct;
        return true;
    }
    return false;
}

void ResetAllWarmth(MonitorList* list) {
    if (!list) return;
    for (int i = 0; i < list->count; ++i) {
        if (list->items[i].supportsWarmth && list->items[i].warmth > 0) {
            SetMonitorWarmthPct(&list->items[i], 0);
        }
    }
}

void ApplyMonitorBrightnessBounds(MonitorList* list, const int* minPct, const int* maxPct, int count) {
    if (!list || !minPct || !maxPct) return;
    int n = (list->count < count) ? list->count : count;
    for (int i = 0; i < n; ++i) {
        MonitorInfo& m = list->items[i];
        if (!m.supportsBrightness || m.hwMaxBrightness <= m.hwMinBrightness) continue;

        int lo = ClampInt(minPct[i], 0, 95);
        int hi = ClampInt(maxPct[i], lo + 5, 100);
        DWORD span = m.hwMaxBrightness - m.hwMinBrightness;
        m.minBrightness = m.hwMinBrightness + static_cast<DWORD>((static_cast<unsigned long long>(lo) * span + 50) / 100);
        m.maxBrightness = m.hwMinBrightness + static_cast<DWORD>((static_cast<unsigned long long>(hi) * span + 50) / 100);
        if (m.maxBrightness <= m.minBrightness) {
            m.maxBrightness = m.minBrightness + 1;
        }
        m.brightness = ToPercent(m.rawBrightness, m.minBrightness, m.maxBrightness);
    }
}

} // namespace TigleDim
