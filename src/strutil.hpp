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

} // namespace TigleDim
