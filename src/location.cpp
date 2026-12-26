#include "location.hpp"
#include "resource.h"
#include "strutil.hpp"
#include <winhttp.h>

namespace TigleDim {

namespace {

constexpr wchar_t LOC_CLASS[] = L"TigleDim_LocationDlg";
constexpr int IDC_QUERY   = 201;
constexpr int IDC_LOOKUP  = 202;
constexpr int IDC_LAT     = 203;
constexpr int IDC_LON     = 204;
constexpr int IDC_PREVIEW = 205;

struct LocationDlgState {
    HWND hwndOwner;
    AppConfig* cfg;
    void (*onSaved)(HWND);
    HFONT hFont;
    HWND hQuery;
    HWND hLookup;
    HWND hLat;
    HWND hLon;
    HWND hPreview;
    HWND hSave;
    HWND hCancel;
};

HWND g_hwndLocDlg = nullptr;
bool g_locClassRegistered = false;

// Quarter-wave cosine table (0..90 deg) scaled by 10000 for pure-integer solar calculation.
int CosDeg10000(int deg) {
    static const short kCos[91] = {
        10000, 9998, 9994, 9986, 9976, 9962, 9945, 9925, 9903, 9877,
         9848, 9816, 9781, 9744, 9703, 9659, 9613, 9563, 9511, 9455,
         9397, 9336, 9272, 9205, 9135, 9063, 8988, 8910, 8829, 8746,
         8660, 8572, 8480, 8387, 8290, 8192, 8090, 7986, 7880, 7771,
         7660, 7547, 7431, 7314, 7193, 7071, 6947, 6820, 6691, 6561,
         6428, 6293, 6157, 6018, 5878, 5736, 5592, 5446, 5299, 5150,
         5000, 4848, 4695, 4540, 4384, 4226, 4067, 3907, 3746, 3584,
         3420, 3256, 3090, 2924, 2756, 2588, 2419, 2250, 2079, 1908,
         1736, 1564, 1392, 1219, 1045,  872,  698,  523,  349,  175, 0
    };
    deg %= 360;
    if (deg < 0) deg += 360;
    if (deg <= 90) return kCos[deg];
    if (deg <= 180) return -kCos[180 - deg];
    if (deg <= 270) return -kCos[deg - 180];
    return kCos[360 - deg];
}

int SinDeg10000(int deg) {
    return CosDeg10000(deg - 90);
}

int DayOfYear(const SYSTEMTIME& st) {
    static const int kMonthStart[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    int m = ClampInt(st.wMonth, 1, 12);
    int doy = kMonthStart[m - 1] + st.wDay;
    bool leap = ((st.wYear % 4 == 0 && st.wYear % 100 != 0) || (st.wYear % 400 == 0));
    if (leap && m > 2) ++doy;
    return doy;
}

const char* FindAscii(const char* haystack, const char* needle) {
    if (!haystack || !needle) return nullptr;
    for (const char* p = haystack; *p != '\0'; ++p) {
        const char* a = p;
        const char* b = needle;
        while (*a && *b && *a == *b) {
            ++a;
            ++b;
        }
        if (*b == '\0') return p;
    }
    return nullptr;
}

bool ExtractJsonCoordX100(const char* json, const char* key, int* outX100) {
    const char* pos = FindAscii(json, key);
    if (!pos) return false;
    pos += lstrlenA(key);
    while (*pos == ' ' || *pos == ':' || *pos == '"') ++pos;

    wchar_t wbuf[24] = {};
    int i = 0;
    while (i < 22 && ((*pos >= '0' && *pos <= '9') || *pos == '-' || *pos == '+' || *pos == '.')) {
        wbuf[i++] = static_cast<wchar_t>(*pos++);
    }
    wbuf[i] = L'\0';
    return ParseCoordX100(wbuf, outX100);
}

void ExtractJsonString(const char* json, const char* key, wchar_t* out, size_t outCount) {
    if (!out || outCount == 0) return;
    out[0] = L'\0';
    const char* pos = FindAscii(json, key);
    if (!pos) return;
    pos += lstrlenA(key);
    while (*pos && *pos != '"') ++pos;
    if (*pos != '"') return;
    ++pos;

    char utf8[96] = {};
    int i = 0;
    while (i < 94 && *pos && *pos != '"') {
        if (*pos == '\\' && pos[1] != '\0') ++pos;
        utf8[i++] = *pos++;
    }
    utf8[i] = '\0';
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out, static_cast<int>(outCount));
}

bool TryParseCoordPair(const wchar_t* text, int* outLatX100, int* outLonX100) {
    if (!text) return false;
    wchar_t buf[128] = {};
    StrCopy(buf, _countof(buf), text);
    wchar_t* comma = nullptr;
    for (wchar_t* p = buf; *p != L'\0'; ++p) {
        if (*p == L',') {
            comma = p;
            break;
        }
    }
    if (!comma) return false;
    *comma = L'\0';
    int lat = 0, lon = 0;
    if (!ParseCoordX100(buf, &lat) || !ParseCoordX100(comma + 1, &lon)) return false;
    *outLatX100 = ClampInt(lat, -6500, 6500);
    *outLonX100 = ClampInt(lon, -18000, 18000);
    return true;
}

struct WinHttpFns {
    HINTERNET(WINAPI* open)(LPCWSTR, DWORD, LPCWSTR, LPCWSTR, DWORD);
    HINTERNET(WINAPI* connect)(HINTERNET, LPCWSTR, INTERNET_PORT, DWORD);
    HINTERNET(WINAPI* openReq)(HINTERNET, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR*, DWORD);
    BOOL(WINAPI* sendReq)(HINTERNET, LPCWSTR, DWORD, LPVOID, DWORD, DWORD, DWORD_PTR);
    BOOL(WINAPI* recvRsp)(HINTERNET, LPVOID);
    BOOL(WINAPI* read)(HINTERNET, LPVOID, DWORD, LPDWORD);
    BOOL(WINAPI* close)(HINTERNET);
};

bool HttpGetUtf8(const WinHttpFns& fn, const wchar_t* host, const wchar_t* path, char* outBuf, DWORD outSize) {
    if (!outBuf || outSize < 2) return false;
    outBuf[0] = '\0';
    HINTERNET hSession = fn.open(L"TigleDim/1.3 (https://github.com/AssabTigleG/TigleDim)",
                                 WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                 WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return false;

    bool ok = false;
    HINTERNET hConn = fn.connect(hSession, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (hConn) {
        HINTERNET hReq = fn.openReq(hConn, L"GET", path, nullptr, WINHTTP_NO_REFERER,
                                    WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
        if (hReq) {
            if (fn.sendReq(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                fn.recvRsp(hReq, nullptr)) {
                DWORD total = 0, read = 0;
                while (total + 1 < outSize &&
                       fn.read(hReq, outBuf + total, outSize - 1 - total, &read) && read > 0) {
                    total += read;
                }
                outBuf[total] = '\0';
                ok = (total > 0);
            }
            fn.close(hReq);
        }
        fn.close(hConn);
    }
    fn.close(hSession);
    return ok;
}

void UrlEncodeQuery(const wchar_t* query, wchar_t* out, size_t outCount) {
    char utf8[128] = {};
    WideCharToMultiByte(CP_UTF8, 0, query, -1, utf8, sizeof(utf8), nullptr, nullptr);
    size_t pos = 0;
    static const wchar_t kHex[] = L"0123456789ABCDEF";
    for (int i = 0; utf8[i] != '\0' && pos + 4 < outCount; ++i) {
        unsigned char c = static_cast<unsigned char>(utf8[i]);
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.') {
            out[pos++] = static_cast<wchar_t>(c);
        } else {
            out[pos++] = L'%';
            out[pos++] = kHex[(c >> 4) & 0xF];
            out[pos++] = kHex[c & 0xF];
        }
    }
    out[pos] = L'\0';
}

bool LookupLocationOnline(const wchar_t* query, int* outLatX100, int* outLonX100,
                          wchar_t* outName, size_t outNameCount) {
    if (!query || query[0] == L'\0') return false;

    HMODULE hWinHttp = LoadLibraryW(L"winhttp.dll");
    if (!hWinHttp) return false;

    WinHttpFns fn = {};
    fn.open    = reinterpret_cast<decltype(fn.open)>(GetProcAddress(hWinHttp, "WinHttpOpen"));
    fn.connect = reinterpret_cast<decltype(fn.connect)>(GetProcAddress(hWinHttp, "WinHttpConnect"));
    fn.openReq = reinterpret_cast<decltype(fn.openReq)>(GetProcAddress(hWinHttp, "WinHttpOpenRequest"));
    fn.sendReq = reinterpret_cast<decltype(fn.sendReq)>(GetProcAddress(hWinHttp, "WinHttpSendRequest"));
    fn.recvRsp = reinterpret_cast<decltype(fn.recvRsp)>(GetProcAddress(hWinHttp, "WinHttpReceiveResponse"));
    fn.read    = reinterpret_cast<decltype(fn.read)>(GetProcAddress(hWinHttp, "WinHttpReadData"));
    fn.close   = reinterpret_cast<decltype(fn.close)>(GetProcAddress(hWinHttp, "WinHttpCloseHandle"));

    bool ok = false;
    if (fn.open && fn.connect && fn.openReq && fn.sendReq && fn.recvRsp && fn.read && fn.close) {
        wchar_t encoded[320] = {};
        UrlEncodeQuery(query, encoded, _countof(encoded));

        wchar_t path[400] = {};
        char resp[2048] = {};

        // 1. Try Open-Meteo Geocoding
        wsprintfW(path, L"/v1/search?name=%s&count=1&language=en&format=json", encoded);
        int lat = 0, lon = 0;
        if (HttpGetUtf8(fn, L"geocoding-api.open-meteo.com", path, resp, sizeof(resp)) &&
            ExtractJsonCoordX100(resp, "\"latitude\"", &lat) &&
            ExtractJsonCoordX100(resp, "\"longitude\"", &lon)) {
            *outLatX100 = ClampInt(lat, -6500, 6500);
            *outLonX100 = ClampInt(lon, -18000, 18000);
            wchar_t city[40] = {}, country[32] = {};
            ExtractJsonString(resp, "\"name\"", city, _countof(city));
            ExtractJsonString(resp, "\"country\"", country, _countof(country));
            if (city[0] != L'\0' && country[0] != L'\0') {
                wsprintfW(outName, L"%s, %s", city, country);
            } else if (city[0] != L'\0') {
                StrCopy(outName, outNameCount, city);
            }
            ok = true;
        }

        // 2. Fallback to OpenStreetMap Nominatim (handles alternate spellings like "Batkhela")
        if (!ok) {
            wsprintfW(path, L"/search?q=%s&format=jsonv2&limit=1", encoded);
            if (HttpGetUtf8(fn, L"nominatim.openstreetmap.org", path, resp, sizeof(resp)) &&
                ExtractJsonCoordX100(resp, "\"lat\"", &lat) &&
                ExtractJsonCoordX100(resp, "\"lon\"", &lon)) {
                *outLatX100 = ClampInt(lat, -6500, 6500);
                *outLonX100 = ClampInt(lon, -18000, 18000);
                ExtractJsonString(resp, "\"name\"", outName, outNameCount);
                if (outName[0] == L'\0') {
                    ExtractJsonString(resp, "\"display_name\"", outName, outNameCount);
                }
                ok = true;
            }
        }
    }

    FreeLibrary(hWinHttp);
    return ok;
}

void UpdatePreviewFromEdits(LocationDlgState* st) {
    if (!st) return;
    wchar_t latBuf[32] = {}, lonBuf[32] = {};
    GetWindowTextW(st->hLat, latBuf, _countof(latBuf));
    GetWindowTextW(st->hLon, lonBuf, _countof(lonBuf));
    int lat = 0, lon = 0;
    if (!ParseCoordX100(latBuf, &lat) || !ParseCoordX100(lonBuf, &lon)) {
        SetWindowTextW(st->hPreview, L"Enter valid coordinates (e.g. 34.61, 71.97).");
        return;
    }
    lat = ClampInt(lat, -6500, 6500);
    lon = ClampInt(lon, -18000, 18000);

    SYSTEMTIME now = {};
    GetLocalTime(&now);
    int sr = 0, ss = 0;
    ComputeSunTimesMinutes(now, lat, lon, &sr, &ss);
    wchar_t msg[96] = {};
    wsprintfW(msg, L"Today  |  Sunrise: %02d:%02d   Sunset: %02d:%02d", sr / 60, sr % 60, ss / 60, ss % 60);
    SetWindowTextW(st->hPreview, msg);
}

void HandleLookup(LocationDlgState* st) {
    if (!st) return;
    wchar_t query[128] = {};
    GetWindowTextW(st->hQuery, query, _countof(query));
    if (query[0] == L'\0') return;

    int lat = 0, lon = 0;
    if (TryParseCoordPair(query, &lat, &lon)) {
        wchar_t buf[24] = {};
        FormatCoordX100(lat, buf, _countof(buf));
        SetWindowTextW(st->hLat, buf);
        FormatCoordX100(lon, buf, _countof(buf));
        SetWindowTextW(st->hLon, buf);
        UpdatePreviewFromEdits(st);
        return;
    }

    SetWindowTextW(st->hPreview, L"Looking up location...");
    UpdateWindow(st->hPreview);

    wchar_t resolvedName[64] = {};
    if (LookupLocationOnline(query, &lat, &lon, resolvedName, _countof(resolvedName))) {
        wchar_t buf[24] = {};
        FormatCoordX100(lat, buf, _countof(buf));
        SetWindowTextW(st->hLat, buf);
        FormatCoordX100(lon, buf, _countof(buf));
        SetWindowTextW(st->hLon, buf);
        if (resolvedName[0] != L'\0') {
            SetWindowTextW(st->hQuery, resolvedName);
        }
        UpdatePreviewFromEdits(st);
    } else {
        SetWindowTextW(st->hPreview, L"Location not found. Try city name or enter Lat/Lon.");
    }
}

void HandleSave(HWND hwnd, LocationDlgState* st) {
    if (!st || !st->cfg) return;
    wchar_t latBuf[32] = {}, lonBuf[32] = {}, nameBuf[64] = {};
    GetWindowTextW(st->hLat, latBuf, _countof(latBuf));
    GetWindowTextW(st->hLon, lonBuf, _countof(lonBuf));
    GetWindowTextW(st->hQuery, nameBuf, _countof(nameBuf));

    int lat = 0, lon = 0;
    if (!ParseCoordX100(latBuf, &lat) || !ParseCoordX100(lonBuf, &lon)) {
        SetWindowTextW(st->hPreview, L"Invalid Latitude or Longitude.");
        return;
    }

    st->cfg->latitudeX100 = ClampInt(lat, -6500, 6500);
    st->cfg->longitudeX100 = ClampInt(lon, -18000, 18000);
    st->cfg->useSeasonalSun = true;
    StrCopy(st->cfg->locationName, _countof(st->cfg->locationName), nameBuf);

    SaveConfigCoordX100(L"Latitude", st->cfg->latitudeX100);
    SaveConfigCoordX100(L"Longitude", st->cfg->longitudeX100);
    SaveConfigString(L"LocationName", st->cfg->locationName);
    SaveConfigBool(L"AutoSun", true);

    if (st->onSaved && st->hwndOwner) {
        st->onSaved(st->hwndOwner);
    }
    DestroyWindow(hwnd);
}

LRESULT CALLBACK LocationDlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    auto* st = reinterpret_cast<LocationDlgState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (uMsg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            st = reinterpret_cast<LocationDlgState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            HINSTANCE hInst = cs->hInstance;
            NONCLIENTMETRICSW ncm = { sizeof(ncm) };
            if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) {
                st->hFont = CreateFontIndirectW(&ncm.lfMessageFont);
            }
            HFONT font = st->hFont ? st->hFont : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));

            auto makeCtrl = [&](const wchar_t* cls, const wchar_t* txt, DWORD style, int x, int y, int w, int h, int id) {
                HWND c = CreateWindowExW(0, cls, txt, WS_CHILD | WS_VISIBLE | style, x, y, w, h,
                                         hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), hInst, nullptr);
                SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
                return c;
            };

            makeCtrl(L"STATIC", L"City, Postal Code, or Lat, Lon:", 0, 14, 12, 310, 18, 0);
            st->hQuery = makeCtrl(L"EDIT", st->cfg->locationName, WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 14, 34, 224, 24, IDC_QUERY);
            st->hLookup = makeCtrl(L"BUTTON", L"Lookup", WS_TABSTOP | BS_PUSHBUTTON, 246, 33, 80, 26, IDC_LOOKUP);

            wchar_t latBuf[24] = {}, lonBuf[24] = {};
            FormatCoordX100(st->cfg->latitudeX100, latBuf, _countof(latBuf));
            FormatCoordX100(st->cfg->longitudeX100, lonBuf, _countof(lonBuf));

            makeCtrl(L"STATIC", L"Latitude:", 0, 14, 70, 70, 18, 0);
            st->hLat = makeCtrl(L"EDIT", latBuf, WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 14, 90, 145, 24, IDC_LAT);
            makeCtrl(L"STATIC", L"Longitude:", 0, 181, 70, 80, 18, 0);
            st->hLon = makeCtrl(L"EDIT", lonBuf, WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 181, 90, 145, 24, IDC_LON);

            st->hPreview = makeCtrl(L"STATIC", L"", 0, 14, 124, 312, 20, IDC_PREVIEW);
            st->hSave   = makeCtrl(L"BUTTON", L"Save", WS_TABSTOP | BS_DEFPUSHBUTTON, 158, 154, 80, 26, IDOK);
            st->hCancel = makeCtrl(L"BUTTON", L"Cancel", WS_TABSTOP | BS_PUSHBUTTON, 246, 154, 80, 26, IDCANCEL);

            UpdatePreviewFromEdits(st);
            return 0;
        }

        case WM_COMMAND: {
            int id = LOWORD(wParam);
            int code = HIWORD(wParam);
            if (id == IDC_LOOKUP) {
                HandleLookup(st);
                return 0;
            }
            if ((id == IDC_LAT || id == IDC_LON) && code == EN_CHANGE) {
                UpdatePreviewFromEdits(st);
                return 0;
            }
            if (id == IDOK) {
                HandleSave(hwnd, st);
                return 0;
            }
            if (id == IDCANCEL) {
                DestroyWindow(hwnd);
                return 0;
            }
            break;
        }

        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            if (st) {
                if (st->hFont) DeleteObject(st->hFont);
                HeapFree(GetProcessHeap(), 0, st);
            }
            g_hwndLocDlg = nullptr;
            return 0;
    }

    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

} // namespace

void ComputeSunTimesMinutes(const SYSTEMTIME& st, int latX100, int lonX100,
                            int* outSunriseMin, int* outSunsetMin) {
    int doy = DayOfYear(st);
    int phaseDeg = ((doy + 10) * 360) / 365;
    long long tanDecl = -(4336LL * CosDeg10000(phaseDeg)) / 10000LL;

    int latDeg = (latX100 >= 0) ? ((latX100 + 50) / 100) : ((latX100 - 50) / 100);
    latDeg = ClampInt(latDeg, -65, 65);
    long long tanLat = (static_cast<long long>(SinDeg10000(latDeg)) * 10000LL) / CosDeg10000(latDeg);
    int cosOmega = ClampInt(static_cast<int>(-(tanLat * tanDecl) / 10000LL), -9999, 9999);

    int omegaDeg = 90;
    for (int d = 0; d <= 180; ++d) {
        if (CosDeg10000(d) <= cosOmega) {
            omegaDeg = d;
            break;
        }
    }

    TIME_ZONE_INFORMATION tzi = {};
    DWORD tzState = GetTimeZoneInformation(&tzi);
    int biasMin = tzi.Bias;
    if (tzState == TIME_ZONE_ID_DAYLIGHT) biasMin += tzi.DaylightBias;
    else if (tzState == TIME_ZONE_ID_STANDARD) biasMin += tzi.StandardBias;
    int tzOffsetMin = -biasMin;
    int tzMeridianX100 = tzOffsetMin * 25;
    int lonClamped = ClampInt(lonX100, -18000, 18000);
    int solarNoonMin = 720 + (4 * (tzMeridianX100 - lonClamped)) / 100;

    int sr = ClampInt(solarNoonMin - 4 * omegaDeg, 240, 570);
    int ss = ClampInt(solarNoonMin + 4 * omegaDeg, 930, 1290);
    if (outSunriseMin) *outSunriseMin = sr;
    if (outSunsetMin) *outSunsetMin = ss;
}

void ShowLocationDialog(HWND hwndOwner, AppConfig* cfg, void (*onSaved)(HWND)) {
    if (g_hwndLocDlg && IsWindow(g_hwndLocDlg)) {
        SetForegroundWindow(g_hwndLocDlg);
        return;
    }

    HINSTANCE hInst = GetModuleHandleW(nullptr);
    if (!g_locClassRegistered) {
        WNDCLASSEXW wc = { sizeof(wc) };
        wc.lpfnWndProc = LocationDlgProc;
        wc.hInstance = hInst;
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_TIGLEDIM));
        wc.lpszClassName = LOC_CLASS;
        if (!RegisterClassExW(&wc)) return;
        g_locClassRegistered = true;
    }

    auto* st = static_cast<LocationDlgState*>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(LocationDlgState)));
    if (!st) return;
    st->hwndOwner = hwndOwner;
    st->cfg = cfg;
    st->onSaved = onSaved;

    RECT wa = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int w = 356, h = 228;
    int x = wa.left + (wa.right - wa.left - w) / 2;
    int y = wa.top + (wa.bottom - wa.top - h) / 2;

    g_hwndLocDlg = CreateWindowExW(
        WS_EX_TOPMOST, LOC_CLASS, L"TigleDim - Set Location",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
        x, y, w, h, hwndOwner, nullptr, hInst, st);
    if (!g_hwndLocDlg) {
        HeapFree(GetProcessHeap(), 0, st);
        return;
    }
    ShowWindow(g_hwndLocDlg, SW_SHOW);
    SetForegroundWindow(g_hwndLocDlg);
}

HWND GetLocationDialogHwnd() {
    return (g_hwndLocDlg && IsWindow(g_hwndLocDlg)) ? g_hwndLocDlg : nullptr;
}

} // namespace TigleDim
