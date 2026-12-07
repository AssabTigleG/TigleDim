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
constexpr wchar_t MAIN_CLASS[] = L"LumiTrayMessageWindowClass";

LumiTray::AppConfig g_config;
LumiTray::MonitorList g_monitors;
HWND g_hwndFlyout = nullptr;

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

int RunCli(int argc, wchar_t** argv) {
    AttachConsole(ATTACH_PARENT_PROCESS);

    LumiTray::MonitorList list;
    LumiTray::EnumerateControllableMonitors(&list);

    int exitCode = 0;
    const wchar_t* cmd = argv[1];

    if (LumiTray::StrEqI(cmd, L"/get") || LumiTray::StrEqI(cmd, L"-get")) {
        if (list.count == 0) {
            WriteStdout(L"No controllable monitors found.\r\n");
        } else {
            for (int i = 0; i < list.count; ++i) {
                const auto& m = list.items[i];
                wchar_t line[256] = {};
                if (m.supportsContrast) {
                    wsprintfW(line, L"[%d] %s | Brightness: %d%% | Contrast: %d%%\r\n",
                              i, m.name, m.brightness, m.contrast);
                } else {
                    wsprintfW(line, L"[%d] %s | Brightness: %d%%\r\n", i, m.name, m.brightness);
                }
                WriteStdout(line);
            }
        }
    } else if (LumiTray::StrEqI(cmd, L"/set") || LumiTray::StrEqI(cmd, L"-set")) {
        bool ok1 = false, ok2 = false;
        if (argc == 3) {
            int val = LumiTray::ParseInt(argv[2], &ok1);
            if (!ok1) {
                exitCode = 1;
            } else {
                for (int i = 0; i < list.count; ++i) {
                    LumiTray::SetMonitorBrightnessPct(&list.items[i], val);
                }
            }
        } else if (argc >= 4) {
            int idx = LumiTray::ParseInt(argv[2], &ok1);
            int val = LumiTray::ParseInt(argv[3], &ok2);
            if (!ok1 || !ok2 || idx < 0 || idx >= list.count) {
                exitCode = 1;
            } else {
                LumiTray::SetMonitorBrightnessPct(&list.items[idx], val);
            }
        } else {
            exitCode = 1;
        }
    } else if (LumiTray::StrEqI(cmd, L"/contrast") || LumiTray::StrEqI(cmd, L"-contrast")) {
        bool ok1 = false, ok2 = false;
        if (argc == 3) {
            int val = LumiTray::ParseInt(argv[2], &ok1);
            if (!ok1) {
                exitCode = 1;
            } else {
                for (int i = 0; i < list.count; ++i) {
                    LumiTray::SetMonitorContrastPct(&list.items[i], val);
                }
            }
        } else if (argc >= 4) {
            int idx = LumiTray::ParseInt(argv[2], &ok1);
            int val = LumiTray::ParseInt(argv[3], &ok2);
            if (!ok1 || !ok2 || idx < 0 || idx >= list.count) {
                exitCode = 1;
            } else {
                LumiTray::SetMonitorContrastPct(&list.items[idx], val);
            }
        } else {
            exitCode = 1;
        }
    } else if (LumiTray::StrEqI(cmd, L"/delta") || LumiTray::StrEqI(cmd, L"-delta")) {
        bool ok = false;
        int delta = (argc >= 3) ? LumiTray::ParseInt(argv[2], &ok) : 0;
        if (!ok) {
            exitCode = 1;
        } else {
            for (int i = 0; i < list.count; ++i) {
                LumiTray::SetMonitorBrightnessPct(&list.items[i], list.items[i].brightness + delta);
            }
        }
    } else {
        WriteStdout(L"Usage: LumiTray.exe [/get | /set [index] <0-100> | /contrast [index] <0-100> | /delta <+/-N>]\r\n");
        exitCode = 1;
    }

    LumiTray::ReleaseMonitors(&list);
    return exitCode;
}

void RegisterHotkeys(HWND hwnd) {
    UnregisterHotKey(hwnd, HOTKEY_UP_ID);
    UnregisterHotKey(hwnd, HOTKEY_DOWN_ID);
    RegisterHotKey(hwnd, HOTKEY_UP_ID, g_config.upModifiers, g_config.upVk);
    RegisterHotKey(hwnd, HOTKEY_DOWN_ID, g_config.downModifiers, g_config.downVk);
}

void StepBrightnessAll(int delta) {
    for (int i = 0; i < g_monitors.count; ++i) {
        if (g_monitors.items[i].supportsBrightness) {
            LumiTray::SetMonitorBrightnessPct(&g_monitors.items[i], g_monitors.items[i].brightness + delta);
        }
    }
    if (LumiTray::IsFlyoutVisible(g_hwndFlyout)) {
        LumiTray::RefreshFlyout(g_hwndFlyout);
    }
}

LRESULT CALLBACK MainWndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_HOTKEY: {
            if (wParam == HOTKEY_UP_ID) {
                StepBrightnessAll(g_config.stepPercent);
            } else if (wParam == HOTKEY_DOWN_ID) {
                StepBrightnessAll(-g_config.stepPercent);
            }
            return 0;
        }

        case LumiTray::WM_TRAYICON: {
            if (lParam == WM_LBUTTONUP) {
                LumiTray::ToggleFlyout(g_hwndFlyout);
            } else if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) {
                LumiTray::ShowTrayMenu(hwnd, g_config.syncAll, g_config.showContrast);
            }
            return 0;
        }

        case WM_DISPLAYCHANGE: {
            LumiTray::EnumerateControllableMonitors(&g_monitors);
            if (LumiTray::IsFlyoutVisible(g_hwndFlyout)) {
                LumiTray::RefreshFlyout(g_hwndFlyout);
            }
            return 0;
        }

        case WM_POWERBROADCAST: {
            if (wParam == PBT_APMRESUMEAUTOMATIC || wParam == PBT_APMRESUMESUSPEND) {
                LumiTray::EnumerateControllableMonitors(&g_monitors);
            }
            return TRUE;
        }

        case WM_COMMAND: {
            switch (LOWORD(wParam)) {
                case LumiTray::ID_TRAY_SHOW_FLYOUT:
                    LumiTray::ToggleFlyout(g_hwndFlyout);
                    break;
                case LumiTray::ID_TRAY_SYNC_ALL:
                    g_config.syncAll = !g_config.syncAll;
                    LumiTray::SaveConfigBool(L"SyncAll", g_config.syncAll);
                    if (LumiTray::IsFlyoutVisible(g_hwndFlyout)) {
                        LumiTray::RefreshFlyout(g_hwndFlyout);
                    }
                    break;
                case LumiTray::ID_TRAY_SHOW_CONTRAST:
                    g_config.showContrast = !g_config.showContrast;
                    LumiTray::SaveConfigBool(L"ShowContrast", g_config.showContrast);
                    if (LumiTray::IsFlyoutVisible(g_hwndFlyout)) {
                        LumiTray::RefreshFlyout(g_hwndFlyout);
                    }
                    break;
                case LumiTray::ID_TRAY_REFRESH:
                    LumiTray::EnumerateControllableMonitors(&g_monitors);
                    if (LumiTray::IsFlyoutVisible(g_hwndFlyout)) {
                        LumiTray::RefreshFlyout(g_hwndFlyout);
                    }
                    break;
                case LumiTray::ID_TRAY_STARTUP:
                    LumiTray::ToggleStartup();
                    break;
                case LumiTray::ID_TRAY_RELOAD_CONFIG:
                    LumiTray::LoadConfig(&g_config);
                    RegisterHotkeys(hwnd);
                    if (LumiTray::IsFlyoutVisible(g_hwndFlyout)) {
                        LumiTray::RefreshFlyout(g_hwndFlyout);
                    }
                    break;
                case LumiTray::ID_TRAY_EXIT:
                    DestroyWindow(hwnd);
                    break;
            }
            return 0;
        }

        case WM_DESTROY: {
            LumiTray::RemoveTrayIcon(hwnd);
            UnregisterHotKey(hwnd, HOTKEY_UP_ID);
            UnregisterHotKey(hwnd, HOTKEY_DOWN_ID);
            if (g_hwndFlyout) {
                DestroyWindow(g_hwndFlyout);
                g_hwndFlyout = nullptr;
            }
            LumiTray::ReleaseMonitors(&g_monitors);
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

    HANDLE hMutex = CreateMutexW(nullptr, TRUE, L"Local\\LumiTray_SingleInstance_Mutex");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }

    LumiTray::LoadConfig(&g_config);
    LumiTray::EnumerateControllableMonitors(&g_monitors);

    WNDCLASSEXW wc = { sizeof(wc) };
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_LUMITRAY));
    wc.hIconSm = wc.hIcon;
    wc.lpszClassName = MAIN_CLASS;
    if (!RegisterClassExW(&wc)) {
        LumiTray::ReleaseMonitors(&g_monitors);
        CloseHandle(hMutex);
        return 1;
    }

    HWND hwnd = CreateWindowExW(0, MAIN_CLASS, L"LumiTray", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, hInstance, nullptr);
    if (!hwnd) {
        LumiTray::ReleaseMonitors(&g_monitors);
        CloseHandle(hMutex);
        return 1;
    }

    g_hwndFlyout = LumiTray::CreateFlyoutWindow(hInstance, hwnd, &g_monitors, &g_config);
    RegisterHotkeys(hwnd);
    LumiTray::EnsureDefaultStartup();
    LumiTray::AddTrayIcon(hwnd);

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
