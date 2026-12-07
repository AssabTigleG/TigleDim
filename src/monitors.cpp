#include "monitors.hpp"
#include "strutil.hpp"
#include <physicalmonitorenumerationapi.h>
#include <highlevelmonitorconfigurationapi.h>
#include <winioctl.h>

#pragma comment(lib, "dxva2.lib")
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

BOOL CALLBACK MonitorEnumProc(HMONITOR hMonitor, HDC, LPRECT, LPARAM dwData) {
    auto* list = reinterpret_cast<MonitorList*>(dwData);
    if (!list || list->count >= kMaxMonitors) {
        return FALSE;
    }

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

            if (phys[i].szPhysicalMonitorDescription[0] != L'\0') {
                StrCopy(info.name, _countof(info.name), phys[i].szPhysicalMonitorDescription);
            } else {
                wsprintfW(info.name, L"Display %d", list->count);
            }

            if (hasB) {
                info.supportsBrightness = true;
                info.minBrightness = minB;
                info.maxBrightness = maxB;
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
        StrCopy(info.name, _countof(info.name), L"Internal Display");
        info.supportsBrightness = true;
        info.minBrightness = 0;
        info.maxBrightness = 100;
        info.brightness = ClampInt(static_cast<int>(curLevel), 0, 100);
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
        if (list->items[i].handle) {
            if (list->items[i].backend == MonitorBackend::DdcCi) {
                DestroyPhysicalMonitor(list->items[i].handle);
            } else {
                CloseHandle(list->items[i].handle);
            }
            list->items[i].handle = nullptr;
        }
    }
    list->count = 0;
}

bool SetMonitorBrightnessPct(MonitorInfo* mon, int pct) {
    if (!mon || !mon->supportsBrightness || !mon->handle) return false;
    pct = ClampInt(pct, 0, 100);

    if (mon->backend == MonitorBackend::DdcCi) {
        DWORD raw = FromPercent(pct, mon->minBrightness, mon->maxBrightness);
        if (SetMonitorBrightness(mon->handle, raw)) {
            mon->brightness = pct;
            return true;
        }
        return false;
    }

    DisplayBrightness db = {};
    db.ucDisplayPolicy = 0x03; // Apply to both AC and DC
    db.ucACBrightness = static_cast<UCHAR>(pct);
    db.ucDCBrightness = static_cast<UCHAR>(pct);
    DWORD bytesReturned = 0;
    if (DeviceIoControl(mon->handle, kIoctlSetDisplayBrightness, &db, sizeof(db), nullptr, 0, &bytesReturned, nullptr)) {
        mon->brightness = pct;
        return true;
    }
    return false;
}

bool SetMonitorContrastPct(MonitorInfo* mon, int pct) {
    if (!mon || !mon->supportsContrast || !mon->handle || mon->backend != MonitorBackend::DdcCi) {
        return false;
    }
    pct = ClampInt(pct, 0, 100);
    DWORD raw = FromPercent(pct, mon->minContrast, mon->maxContrast);
    if (SetMonitorContrast(mon->handle, raw)) {
        mon->contrast = pct;
        return true;
    }
    return false;
}

} // namespace TigleDim
