#include "flyout.hpp"
#include "location.hpp"
#include "strutil.hpp"
#include "tray.hpp"

#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "advapi32.lib")

namespace TigleDim {

namespace {

constexpr wchar_t FLYOUT_CLASS[] = L"TigleDimFlyoutClass";
constexpr UINT_PTR APPLY_TIMER_ID = 1;
constexpr int MAX_SLIDERS = kMaxMonitors * 3;

enum class SliderKind {
    Brightness,
    Contrast,
    Warmth
};

struct SliderHit {
    int monitorIndex = -1;
    SliderKind kind = SliderKind::Brightness;
    RECT trackRect = {};
};

struct FlyoutState {
    HWND hwndOwner = nullptr;
    MonitorList* monitors = nullptr;
    AppConfig* config = nullptr;
    const int* warmthPauseMode = nullptr;
    bool darkMode = true;
    int dpi = 96;

    RECT autoRect = {};
    RECT linkRect = {};
    RECT syncRect = {};
    RECT pauseRect = {};
    RECT resetRect = {};
    RECT locRect = {};
    SliderHit sliders[MAX_SLIDERS] = {};
    int sliderCount = 0;

    int activeSlider = -1;
    bool dirtyBrightness[kMaxMonitors] = {};
    bool dirtyContrast[kMaxMonitors] = {};
    bool dirtyWarmth[kMaxMonitors] = {};
    bool timerActive = false;
};

int Scale(const FlyoutState* st, int px) {
    return MulDiv(px, st ? st->dpi : 96, 96);
}

bool IsSystemDarkMode() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                      0, KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS) {
        return true;
    }
    DWORD val = 0, size = sizeof(val), type = 0;
    bool light = (RegQueryValueExW(hKey, L"AppsUseLightTheme", nullptr, &type,
                                   reinterpret_cast<BYTE*>(&val), &size) == ERROR_SUCCESS &&
                  type == REG_DWORD && val == 1);
    RegCloseKey(hKey);
    return !light;
}

void ComputeLayout(HWND hwnd, FlyoutState* st, int* outW, int* outH) {
    st->dpi = static_cast<int>(GetDpiForWindow(hwnd));
    if (st->dpi <= 0) st->dpi = 96;

    const int width = Scale(st, 336);
    const int pad = Scale(st, 16);
    const int headerH = Scale(st, 36);
    const int labelH = Scale(st, 22);
    const int rowH = Scale(st, 28);
    const int monGap = Scale(st, 8);
    const int pillGap = Scale(st, 6);
    const int pillTop = Scale(st, 10);
    const int pillBot = Scale(st, 32);

    int syncW = Scale(st, 62);
    int linkW = Scale(st, 42);
    int autoW = Scale(st, 44);
    st->syncRect = { width - pad - syncW, pillTop, width - pad, pillBot };
    st->linkRect = { st->syncRect.left - pillGap - linkW, pillTop, st->syncRect.left - pillGap, pillBot };
    st->autoRect = { st->linkRect.left - pillGap - autoW, pillTop, st->linkRect.left - pillGap, pillBot };
    st->sliderCount = 0;

    int y = headerH + Scale(st, 8);
    if (!st->monitors || st->monitors->count == 0) {
        y += Scale(st, 40);
    } else {
        for (int i = 0; i < st->monitors->count; ++i) {
            const MonitorInfo& m = st->monitors->items[i];
            y += labelH;

            if (m.supportsBrightness && st->sliderCount < MAX_SLIDERS) {
                SliderHit& sh = st->sliders[st->sliderCount++];
                sh.monitorIndex = i;
                sh.kind = SliderKind::Brightness;
                sh.trackRect = { pad + Scale(st, 22), y, width - pad - Scale(st, 48), y + rowH };
                y += rowH;
            }
            if (st->config && st->config->showContrast && m.supportsContrast && st->sliderCount < MAX_SLIDERS) {
                SliderHit& sh = st->sliders[st->sliderCount++];
                sh.monitorIndex = i;
                sh.kind = SliderKind::Contrast;
                sh.trackRect = { pad + Scale(st, 22), y, width - pad - Scale(st, 48), y + rowH };
                y += rowH;
            }
            if (st->config && st->config->showWarmth && m.supportsWarmth && st->sliderCount < MAX_SLIDERS) {
                SliderHit& sh = st->sliders[st->sliderCount++];
                sh.monitorIndex = i;
                sh.kind = SliderKind::Warmth;
                sh.trackRect = { pad + Scale(st, 22), y, width - pad - Scale(st, 48), y + rowH };
                y += rowH;
            }
            y += monGap;
        }
    }

    int footerTop = y + Scale(st, 2);
    int footerBot = footerTop + Scale(st, 24);
    int btnGap = Scale(st, 6);
    int thirdW = (width - 2 * pad - 2 * btnGap) / 3;
    st->pauseRect = { pad, footerTop, pad + thirdW, footerBot };
    st->resetRect = { st->pauseRect.right + btnGap, footerTop, st->pauseRect.right + btnGap + thirdW, footerBot };
    st->locRect   = { st->resetRect.right + btnGap, footerTop, width - pad, footerBot };

    int sunInfoH = (st->config && st->config->useSeasonalSun) ? Scale(st, 20) : 0;
    *outW = width;
    *outH = footerBot + sunInfoH + Scale(st, 10);
}

void FlushDirtyMonitors(HWND hwnd, FlyoutState* st) {
    if (!st || !st->monitors) return;
    for (int i = 0; i < st->monitors->count; ++i) {
        if (st->dirtyBrightness[i]) {
            st->dirtyBrightness[i] = false;
            SetMonitorBrightnessPct(&st->monitors->items[i], st->monitors->items[i].brightness);
        }
        if (st->dirtyContrast[i]) {
            st->dirtyContrast[i] = false;
            SetMonitorContrastPct(&st->monitors->items[i], st->monitors->items[i].contrast);
        }
        if (st->dirtyWarmth[i]) {
            st->dirtyWarmth[i] = false;
            SetMonitorWarmthPct(&st->monitors->items[i], st->monitors->items[i].warmth);
        }
    }
    if (st->timerActive) {
        KillTimer(hwnd, APPLY_TIMER_ID);
        st->timerActive = false;
    }
}

void ApplySliderValueFromX(HWND hwnd, FlyoutState* st, int sliderIdx, int x) {
    if (sliderIdx < 0 || sliderIdx >= st->sliderCount || !st->monitors) return;
    const SliderHit& sh = st->sliders[sliderIdx];
    int trackW = sh.trackRect.right - sh.trackRect.left;
    if (trackW <= 0) return;

    int pct = ((x - sh.trackRect.left) * 100 + trackW / 2) / trackW;
    pct = ClampInt(pct, 0, 100);

    bool sync = (st->config && st->config->syncAll);
    bool linkBoth = (st->config && st->config->linkBoth);

    if (sh.kind == SliderKind::Brightness) {
        if (sync) {
            for (int i = 0; i < st->monitors->count; ++i) {
                if (st->monitors->items[i].supportsBrightness && st->monitors->items[i].brightness != pct) {
                    st->monitors->items[i].brightness = pct;
                    st->dirtyBrightness[i] = true;
                }
                if (linkBoth && st->monitors->items[i].supportsContrast && st->monitors->items[i].contrast != pct) {
                    st->monitors->items[i].contrast = pct;
                    st->dirtyContrast[i] = true;
                }
            }
        } else {
            MonitorInfo& m = st->monitors->items[sh.monitorIndex];
            if (m.brightness != pct) {
                m.brightness = pct;
                st->dirtyBrightness[sh.monitorIndex] = true;
            }
            if (linkBoth && m.supportsContrast && m.contrast != pct) {
                m.contrast = pct;
                st->dirtyContrast[sh.monitorIndex] = true;
            }
        }
    } else if (sh.kind == SliderKind::Contrast) {
        MonitorInfo& m = st->monitors->items[sh.monitorIndex];
        if (m.contrast != pct) {
            m.contrast = pct;
            st->dirtyContrast[sh.monitorIndex] = true;
        }
    } else {
        if (sync) {
            for (int i = 0; i < st->monitors->count; ++i) {
                if (st->monitors->items[i].supportsWarmth && st->monitors->items[i].warmth != pct) {
                    st->monitors->items[i].warmth = pct;
                    st->dirtyWarmth[i] = true;
                }
            }
        } else {
            MonitorInfo& m = st->monitors->items[sh.monitorIndex];
            if (m.warmth != pct) {
                m.warmth = pct;
                st->dirtyWarmth[sh.monitorIndex] = true;
            }
        }
    }

    if (!st->timerActive) {
        SetTimer(hwnd, APPLY_TIMER_ID, 35, nullptr);
        st->timerActive = true;
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

void DrawPill(HDC hdc, const RECT& rc, const wchar_t* label, bool active,
              COLORREF accentCol, COLORREF pillBg, COLORREF textCol, int radius) {
    HBRUSH hPill = CreateSolidBrush(active ? accentCol : pillBg);
    HPEN hNullPen = static_cast<HPEN>(GetStockObject(NULL_PEN));
    HGDIOBJ oldPen = SelectObject(hdc, hNullPen);
    HGDIOBJ oldBrush = SelectObject(hdc, hPill);
    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, radius, radius);
    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
    DeleteObject(hPill);

    SetTextColor(hdc, active ? RGB(255, 255, 255) : textCol);
    RECT textRc = rc;
    InflateRect(&textRc, -4, 0);
    DrawTextW(hdc, label, -1, &textRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

void DrawFlyout(HWND hwnd, HDC hdc, const FlyoutState* st) {
    RECT rcClient = {};
    GetClientRect(hwnd, &rcClient);
    int w = rcClient.right;
    int h = rcClient.bottom;
    if (w <= 0 || h <= 0) return;

    HDC hdcBack = CreateCompatibleDC(hdc);
    HBITMAP hbmBack = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ oldBm = SelectObject(hdcBack, hbmBack);

    COLORREF bgCol     = st->darkMode ? RGB(31, 31, 31)   : RGB(249, 249, 249);
    COLORREF borderCol = st->darkMode ? RGB(60, 60, 60)   : RGB(212, 212, 212);
    COLORREF textCol   = st->darkMode ? RGB(243, 243, 243): RGB(26, 26, 26);
    COLORREF mutedCol  = st->darkMode ? RGB(170, 170, 170): RGB(105, 105, 105);
    COLORREF trackCol  = st->darkMode ? RGB(82, 82, 82)   : RGB(204, 204, 204);
    COLORREF accentCol = st->darkMode ? RGB(245, 166, 35) : RGB(0, 103, 192);
    COLORREF pillBg    = st->darkMode ? RGB(48, 48, 48)   : RGB(232, 232, 232);

    HBRUSH hBg = CreateSolidBrush(bgCol);
    FillRect(hdcBack, &rcClient, hBg);
    DeleteObject(hBg);

    HBRUSH hBorder = CreateSolidBrush(borderCol);
    FrameRect(hdcBack, &rcClient, hBorder);
    DeleteObject(hBorder);

    HFONT hFontTitle = CreateFontW(-Scale(st, 14), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                   DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                   CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    HFONT hFontText = CreateFontW(-Scale(st, 12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                  DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                  CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

    SetBkMode(hdcBack, TRANSPARENT);
    HGDIOBJ oldFont = SelectObject(hdcBack, hFontTitle);
    SetTextColor(hdcBack, textCol);

    const int pad = Scale(st, 16);
    RECT titleRc = { pad, Scale(st, 10), st->autoRect.left - Scale(st, 8), Scale(st, 34) };
    DrawTextW(hdcBack, L"TigleDim", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    // Header pills: Auto | Link | Sync All
    SelectObject(hdcBack, hFontText);
    int pillR = Scale(st, 6);
    bool isAuto = (st->config && st->config->autoSchedule);
    bool isLink = (st->config && st->config->linkBoth);
    bool isSync = (st->config && st->config->syncAll);
    DrawPill(hdcBack, st->autoRect, L"Auto", isAuto, accentCol, pillBg, textCol, pillR);
    DrawPill(hdcBack, st->linkRect, L"Link", isLink, accentCol, pillBg, textCol, pillR);
    DrawPill(hdcBack, st->syncRect, L"Sync All", isSync, accentCol, pillBg, textCol, pillR);

    if (!st->monitors || st->monitors->count == 0) {
        SetTextColor(hdcBack, mutedCol);
        RECT emptyRc = { pad, Scale(st, 48), w - pad, h - pad };
        DrawTextW(hdcBack, L"No controllable displays found.", -1, &emptyRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    } else {
        int lastMon = -1;
        for (int i = 0; i < st->sliderCount; ++i) {
            const SliderHit& sh = st->sliders[i];
            const MonitorInfo& m = st->monitors->items[sh.monitorIndex];

            if (sh.monitorIndex != lastMon) {
                lastMon = sh.monitorIndex;
                SetTextColor(hdcBack, textCol);
                SelectObject(hdcBack, hFontTitle);
                RECT nameRc = { pad, sh.trackRect.top - Scale(st, 22), w - pad, sh.trackRect.top };
                DrawTextW(hdcBack, m.name, -1, &nameRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }

            SelectObject(hdcBack, hFontText);
            SetTextColor(hdcBack, mutedCol);
            RECT tagRc = { pad, sh.trackRect.top, pad + Scale(st, 18), sh.trackRect.bottom };
            const wchar_t* tag = (sh.kind == SliderKind::Contrast) ? L"C" : ((sh.kind == SliderKind::Warmth) ? L"W" : L"B");
            DrawTextW(hdcBack, tag, -1, &tagRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            int val = (sh.kind == SliderKind::Contrast) ? m.contrast : ((sh.kind == SliderKind::Warmth) ? m.warmth : m.brightness);
            int cy = (sh.trackRect.top + sh.trackRect.bottom) / 2;
            int trackH = Scale(st, 4);
            int trackW = sh.trackRect.right - sh.trackRect.left;
            int fillW = (trackW * val) / 100;

            RECT barBg = { sh.trackRect.left, cy - trackH / 2, sh.trackRect.right, cy + trackH / 2 };
            HBRUSH hTrk = CreateSolidBrush(trackCol);
            FillRect(hdcBack, &barBg, hTrk);
            DeleteObject(hTrk);

            if (fillW > 0) {
                RECT barFill = { sh.trackRect.left, cy - trackH / 2, sh.trackRect.left + fillW, cy + trackH / 2 };
                HBRUSH hAcc = CreateSolidBrush(accentCol);
                FillRect(hdcBack, &barFill, hAcc);
                DeleteObject(hAcc);
            }

            // Thumb circle
            int thumbR = Scale(st, 7);
            int thumbX = sh.trackRect.left + fillW;
            HBRUSH hThumb = CreateSolidBrush(accentCol);
            HPEN hThumbBorder = CreatePen(PS_SOLID, 1, bgCol);
            HGDIOBJ oldPen = SelectObject(hdcBack, hThumbBorder);
            HGDIOBJ oldBrush = SelectObject(hdcBack, hThumb);
            Ellipse(hdcBack, thumbX - thumbR, cy - thumbR, thumbX + thumbR, cy + thumbR);
            SelectObject(hdcBack, oldBrush);
            SelectObject(hdcBack, oldPen);
            DeleteObject(hThumb);
            DeleteObject(hThumbBorder);

            wchar_t pctText[16] = {};
            if (sh.kind == SliderKind::Warmth) {
                wsprintfW(pctText, L"%dK", WarmthPctToKelvin(val));
            } else {
                wsprintfW(pctText, L"%d%%", val);
            }
            SetTextColor(hdcBack, textCol);
            RECT valRc = { sh.trackRect.right + Scale(st, 6), sh.trackRect.top, w - pad, sh.trackRect.bottom };
            DrawTextW(hdcBack, pctText, -1, &valRc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        }
    }

    // Footer buttons: Pause 1h | Reset 6500K | City (or Location)
    SelectObject(hdcBack, hFontText);
    bool isPaused1h = (st->warmthPauseMode && *st->warmthPauseMode == 1);
    wchar_t shortLoc[32] = L"Location";
    if (st->config && st->config->locationName[0] != L'\0') {
        StrCopy(shortLoc, _countof(shortLoc), st->config->locationName);
        for (wchar_t* p = shortLoc; *p != L'\0'; ++p) {
            if (*p == L',') {
                *p = L'\0';
                break;
            }
        }
    }
    DrawPill(hdcBack, st->pauseRect, L"Pause 1h", isPaused1h, accentCol, pillBg, textCol, pillR);
    DrawPill(hdcBack, st->resetRect, L"Reset 6500K", false, accentCol, pillBg, textCol, pillR);
    DrawPill(hdcBack, st->locRect, shortLoc, false, accentCol, pillBg, textCol, pillR);

    if (st->config && st->config->useSeasonalSun) {
        SYSTEMTIME now = {};
        GetLocalTime(&now);
        int sr = 0, ss = 0;
        ComputeSunTimesMinutes(now, st->config->latitudeX100, st->config->longitudeX100, &sr, &ss);
        wchar_t sunText[64] = {};
        wsprintfW(sunText, L"Sunrise %02d:%02d   \x2022   Sunset %02d:%02d", sr / 60, sr % 60, ss / 60, ss % 60);
        SetTextColor(hdcBack, mutedCol);
        RECT sunRc = { pad, st->pauseRect.bottom + Scale(st, 4), w - pad, h - Scale(st, 6) };
        DrawTextW(hdcBack, sunText, -1, &sunRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    SelectObject(hdcBack, oldFont);
    DeleteObject(hFontTitle);
    DeleteObject(hFontText);

    BitBlt(hdc, 0, 0, w, h, hdcBack, 0, 0, SRCCOPY);
    SelectObject(hdcBack, oldBm);
    DeleteObject(hbmBack);
    DeleteDC(hdcBack);
}

LRESULT CALLBACK FlyoutWndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    auto* st = reinterpret_cast<FlyoutState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (uMsg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            return 0;
        }

        case WM_ACTIVATE: {
            if (LOWORD(wParam) == WA_INACTIVE && st) {
                FlushDirtyMonitors(hwnd, st);
                ShowWindow(hwnd, SW_HIDE);
            }
            return 0;
        }

        case WM_KEYDOWN: {
            if (wParam == VK_ESCAPE && st) {
                FlushDirtyMonitors(hwnd, st);
                ShowWindow(hwnd, SW_HIDE);
            }
            return 0;
        }

        case WM_LBUTTONDOWN: {
            if (!st) break;
            POINT pt = { static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)) };
            if (PtInRect(&st->autoRect, pt) && st->hwndOwner) {
                SendMessageW(st->hwndOwner, WM_COMMAND, ID_TRAY_AUTO_SCHEDULE, 0);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (PtInRect(&st->linkRect, pt) && st->config) {
                SendMessageW(st->hwndOwner, WM_COMMAND, ID_TRAY_LINK_BOTH, 0);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (PtInRect(&st->syncRect, pt) && st->config) {
                st->config->syncAll = !st->config->syncAll;
                SaveConfigBool(L"SyncAll", st->config->syncAll);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (PtInRect(&st->pauseRect, pt) && st->hwndOwner) {
                SendMessageW(st->hwndOwner, WM_COMMAND, ID_TRAY_WARMTH_PAUSE_1H, 0);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (PtInRect(&st->resetRect, pt) && st->hwndOwner) {
                SendMessageW(st->hwndOwner, WM_COMMAND, ID_TRAY_RESET_WARMTH, 0);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (PtInRect(&st->locRect, pt) && st->hwndOwner) {
                ShowWindow(hwnd, SW_HIDE);
                SendMessageW(st->hwndOwner, WM_COMMAND, ID_TRAY_SET_LOCATION, 0);
                return 0;
            }
            for (int i = 0; i < st->sliderCount; ++i) {
                RECT hit = st->sliders[i].trackRect;
                InflateRect(&hit, Scale(st, 8), Scale(st, 4));
                if (PtInRect(&hit, pt)) {
                    st->activeSlider = i;
                    SetCapture(hwnd);
                    ApplySliderValueFromX(hwnd, st, i, pt.x);
                    return 0;
                }
            }
            return 0;
        }

        case WM_MOUSEMOVE: {
            if (st && st->activeSlider >= 0) {
                int x = static_cast<short>(LOWORD(lParam));
                ApplySliderValueFromX(hwnd, st, st->activeSlider, x);
            }
            return 0;
        }

        case WM_LBUTTONUP: {
            if (st && st->activeSlider >= 0) {
                ReleaseCapture();
                st->activeSlider = -1;
                FlushDirtyMonitors(hwnd, st);
            }
            return 0;
        }

        case WM_MOUSEWHEEL: {
            if (!st || !st->monitors) break;
            POINT pt = { static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)) };
            ScreenToClient(hwnd, &pt);
            int delta = (GET_WHEEL_DELTA_WPARAM(wParam) > 0) ? 5 : -5;
            for (int i = 0; i < st->sliderCount; ++i) {
                if (PtInRect(&st->sliders[i].trackRect, pt)) {
                    const SliderHit& sh = st->sliders[i];
                    const MonitorInfo& m = st->monitors->items[sh.monitorIndex];
                    int cur = (sh.kind == SliderKind::Contrast) ? m.contrast : ((sh.kind == SliderKind::Warmth) ? m.warmth : m.brightness);
                    int next = ClampInt(cur + delta, 0, 100);
                    int trackW = sh.trackRect.right - sh.trackRect.left;
                    int fakeX = sh.trackRect.left + (trackW * next) / 100;
                    ApplySliderValueFromX(hwnd, st, i, fakeX);
                    FlushDirtyMonitors(hwnd, st);
                    return 0;
                }
            }
            return 0;
        }

        case WM_TIMER: {
            if (wParam == APPLY_TIMER_ID && st) {
                FlushDirtyMonitors(hwnd, st);
            }
            return 0;
        }

        case WM_ERASEBKGND: {
            return 1;
        }

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (st) {
                DrawFlyout(hwnd, hdc, st);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_NCDESTROY: {
            if (st) {
                HeapFree(GetProcessHeap(), 0, st);
                SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            }
            break;
        }
    }

    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

} // namespace

HWND CreateFlyoutWindow(HINSTANCE hInstance, HWND hwndOwner, MonitorList* monitors, AppConfig* config,
                        const int* warmthPauseMode) {
    WNDCLASSEXW wc = { sizeof(wc) };
    wc.lpfnWndProc = FlyoutWndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = FLYOUT_CLASS;
    RegisterClassExW(&wc);

    auto* st = static_cast<FlyoutState*>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(FlyoutState)));
    if (!st) return nullptr;
    st->hwndOwner = hwndOwner;
    st->monitors = monitors;
    st->config = config;
    st->warmthPauseMode = warmthPauseMode;
    st->activeSlider = -1;

    HWND hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        FLYOUT_CLASS,
        L"TigleDim",
        WS_POPUP,
        0, 0, 320, 160,
        hwndOwner, nullptr, hInstance, st);
    if (!hwnd) {
        HeapFree(GetProcessHeap(), 0, st);
        return nullptr;
    }
    return hwnd;
}

void RefreshFlyout(HWND hwndFlyout) {
    if (!hwndFlyout) return;
    auto* st = reinterpret_cast<FlyoutState*>(GetWindowLongPtrW(hwndFlyout, GWLP_USERDATA));
    if (!st) return;

    st->darkMode = IsSystemDarkMode();
    int w = 0, h = 0;
    ComputeLayout(hwndFlyout, st, &w, &h);

    RECT work = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int margin = Scale(st, 12);
    int x = work.right - w - margin;
    int y = work.bottom - h - margin;

    SetWindowPos(hwndFlyout, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE);
    InvalidateRect(hwndFlyout, nullptr, FALSE);
}

void ToggleFlyout(HWND hwndFlyout) {
    if (!hwndFlyout) return;
    if (IsWindowVisible(hwndFlyout)) {
        ShowWindow(hwndFlyout, SW_HIDE);
        return;
    }

    RefreshFlyout(hwndFlyout);
    ShowWindow(hwndFlyout, SW_SHOW);
    SetForegroundWindow(hwndFlyout);
}

bool IsFlyoutVisible(HWND hwndFlyout) {
    return hwndFlyout && IsWindowVisible(hwndFlyout);
}

} // namespace TigleDim
