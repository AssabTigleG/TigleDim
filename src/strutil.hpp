#pragma once
#include <windows.h>

namespace TigleDim {

inline size_t StrLen(const wchar_t* s) {
    if (!s) return 0;
    size_t len = 0;
    while (s[len] != L'\0') ++len;
    return len;
}

inline void StrCopy(wchar_t* dst, size_t dstCount, const wchar_t* src) {
    if (!dst || dstCount == 0) return;
    if (!src) {
        dst[0] = L'\0';
        return;
    }
    size_t i = 0;
    while (i + 1 < dstCount && src[i] != L'\0') {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = L'\0';
}

inline wchar_t ToLowerAscii(wchar_t c) {
    return (c >= L'A' && c <= L'Z') ? static_cast<wchar_t>(c - L'A' + L'a') : c;
}

inline wchar_t ToUpperAscii(wchar_t c) {
    return (c >= L'a' && c <= L'z') ? static_cast<wchar_t>(c - L'a' + L'A') : c;
}

inline bool StrEq(const wchar_t* a, const wchar_t* b) {
    if (!a || !b) return a == b;
    while (*a && *b && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

inline bool StrEqI(const wchar_t* a, const wchar_t* b) {
    if (!a || !b) return a == b;
    while (*a && *b && ToLowerAscii(*a) == ToLowerAscii(*b)) {
        ++a;
        ++b;
    }
    return ToLowerAscii(*a) == ToLowerAscii(*b);
}

inline wchar_t* StrFindLast(wchar_t* s, wchar_t ch) {
    if (!s) return nullptr;
    wchar_t* last = nullptr;
    while (*s != L'\0') {
        if (*s == ch) last = s;
        ++s;
    }
    return last;
}

inline int ParseInt(const wchar_t* s, bool* ok = nullptr) {
    if (!s || *s == L'\0') {
        if (ok) *ok = false;
        return 0;
    }
    bool neg = false;
    if (*s == L'-') {
        neg = true;
        ++s;
    } else if (*s == L'+') {
        ++s;
    }
    if (*s < L'0' || *s > L'9') {
        if (ok) *ok = false;
        return 0;
    }
    int val = 0;
    while (*s >= L'0' && *s <= L'9') {
        val = val * 10 + (*s - L'0');
        ++s;
    }
    if (ok) *ok = (*s == L'\0');
    return neg ? -val : val;
}

inline int ClampInt(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

// Parses a decimal coordinate string (e.g. "34.61", "-33.8", "34") into hundredths of a degree.
inline bool ParseCoordX100(const wchar_t* s, int* outX100) {
    if (!s || !outX100) return false;
    while (*s == L' ' || *s == L'\t') ++s;
    bool neg = false;
    if (*s == L'-') {
        neg = true;
        ++s;
    } else if (*s == L'+') {
        ++s;
    }
    if (*s < L'0' || *s > L'9') return false;

    int whole = 0;
    while (*s >= L'0' && *s <= L'9') {
        whole = whole * 10 + (*s - L'0');
        if (whole > 1000) return false;
        ++s;
    }

    int frac = 0;
    if (*s == L'.') {
        ++s;
        if (*s >= L'0' && *s <= L'9') {
            frac = (*s - L'0') * 10;
            ++s;
            if (*s >= L'0' && *s <= L'9') {
                frac += (*s - L'0');
                ++s;
            }
            while (*s >= L'0' && *s <= L'9') ++s;
        }
    }
    while (*s == L' ' || *s == L'\t') ++s;
    if (*s != L'\0') return false;

    int total = whole * 100 + frac;
    *outX100 = neg ? -total : total;
    return true;
}

inline void FormatCoordX100(int valX100, wchar_t* out, size_t outCount) {
    if (!out || outCount == 0) return;
    bool neg = (valX100 < 0);
    int absVal = neg ? -valX100 : valX100;
    int whole = absVal / 100;
    int frac = absVal % 100;
    wsprintfW(out, L"%s%d.%02d", neg ? L"-" : L"", whole, frac);
}

} // namespace TigleDim
