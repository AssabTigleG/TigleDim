#pragma once
#include <windows.h>
#include "config.hpp"
#include "monitors.hpp"

namespace TigleDim {

// Creates the hidden flyout popup window (shown on demand via ToggleFlyout).
HWND CreateFlyoutWindow(HINSTANCE hInstance, HWND hwndOwner, MonitorList* monitors, AppConfig* config,
                        const int* warmthPauseMode = nullptr);

// Toggles the flyout visibility, refreshing layout and positioning above the taskbar.
void ToggleFlyout(HWND hwndFlyout);

// Refreshes flyout size/layout and repaints (e.g., after monitor hot-plug or hotkey change).
void RefreshFlyout(HWND hwndFlyout);

// Returns true if the flyout is currently visible.
bool IsFlyoutVisible(HWND hwndFlyout);

} // namespace TigleDim
