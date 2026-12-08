// SIGMA: bionic locale surface used by libc++_shared.so.
//
// The game forces the C/C.UTF-8 locale, so locale objects can be opaque stable
// tokens and the *_l classification functions can share the C-locale behavior.
// Guest wchar_t is uint32_t, not Windows' 16-bit wchar_t. This file is compiled
// with -mlong-double-80 because strtold_l returns through the SysV x87 ABI.

#include "abi.h"

#include <cerrno>
#include <clocale>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

namespace shim::win32 {
namespace {

int c_locale_token;
thread_local void* current_locale;

void* c_locale() {
    return &c_locale_token;
}

bool ascii_alpha(uint32_t c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

bool ascii_digit(uint32_t c) {
    return c >= '0' && c <= '9';
}

bool wide_lower(uint32_t c) {
    return (c >= 'a' && c <= 'z') ||
           (c >= 0x00df && c <= 0x00f6) || (c >= 0x00f8 && c <= 0x00ff);
}

bool wide_upper(uint32_t c) {
    return (c >= 'A' && c <= 'Z') ||
           (c >= 0x00c0 && c <= 0x00d6) || (c >= 0x00d8 && c <= 0x00de);
}

bool wide_alpha(uint32_t c) {
    // Match the existing misc.cpp classification's useful C.UTF-8 subset.
    return ascii_alpha(c) || wide_lower(c) || wide_upper(c) ||
           (c >= 0x0100 && c <= 0x1fff);
}

bool wide_space(uint32_t c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f' ||
           c == 0x0085 || c == 0x00a0 || c == 0x1680 ||
           (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x2029 ||
           c == 0x202f || c == 0x205f || c == 0x3000;
}

bool wide_cntrl(uint32_t c) {
    return c < 0x20 || (c >= 0x7f && c <= 0x9f);
}

bool wide_print(uint32_t c) {
    return c <= 0x10ffff && !(c >= 0xd800 && c <= 0xdfff) && !wide_cntrl(c);
}

bool wide_graph(uint32_t c) {
    return wide_print(c) && !wide_space(c);
}

SHIM_SYSV size_t api___ctype_get_mb_cur_max() {
    // api_setlocale exposes C.UTF-8 to the guest, whose maximum is four bytes.
    return 4;
}

SHIM_SYSV void* api_newlocale(int, const char*, void* base) {
    // Only C/C.UTF-8 behavior is implemented. Never free a caller-owned base;
    // returning the stable token also makes freelocale unconditionally safe.
    (void)base;
    return c_locale();
}

SHIM_SYSV void api_freelocale(void*) {
}

SHIM_SYSV void* api_uselocale(void* locale) {
    void* previous = current_locale ? current_locale : c_locale();
    if (locale == reinterpret_cast<void*>(static_cast<intptr_t>(-1))) {
        current_locale = nullptr; // LC_GLOBAL_LOCALE: process C locale.
    } else if (locale) {
        current_locale = locale;
    }
    return previous;
}

SHIM_SYSV struct lconv* api_localeconv() {
    // The process starts in the host C locale; no host locale switching is
    // performed by the guest-facing setlocale shim. lconv has only pointers
    // and char fields, so its LLP64/SysV x86_64 layout is identical here.
    return std::localeconv();
}

#define SHIM_ISW_L(name, expression) \
    SHIM_SYSV int api_##name(uint32_t c, void*) { return (expression) ? 1 : 0; }

SHIM_ISW_L(iswalpha_l, wide_alpha(c))
SHIM_ISW_L(iswblank_l, c == ' ' || c == '\t')
SHIM_ISW_L(iswcntrl_l, wide_cntrl(c))
SHIM_ISW_L(iswdigit_l, ascii_digit(c))
SHIM_ISW_L(iswgraph_l, wide_graph(c))
SHIM_ISW_L(iswlower_l, wide_lower(c))
SHIM_ISW_L(iswprint_l, wide_print(c))
SHIM_ISW_L(iswpunct_l, wide_graph(c) && !wide_alpha(c) && !ascii_digit(c))
SHIM_ISW_L(iswspace_l, wide_space(c))
SHIM_ISW_L(iswupper_l, wide_upper(c))
SHIM_ISW_L(iswxdigit_l, ascii_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))

#undef SHIM_ISW_L

SHIM_SYSV uint32_t api_towlower_l(uint32_t c, void*) {
    if (c >= 'A' && c <= 'Z') return c + ('a' - 'A');
    if (c >= 0x00c0 && c <= 0x00d6) return c + 0x20;
    if (c >= 0x00d8 && c <= 0x00de) return c + 0x20;
    return c;
}

SHIM_SYSV uint32_t api_towupper_l(uint32_t c, void*) {
    if (c >= 'a' && c <= 'z') return c - ('a' - 'A');
    if (c >= 0x00df && c <= 0x00f6) return c - 0x20;
    if (c >= 0x00f8 && c <= 0x00fe) return c - 0x20;
    return c;
}

SHIM_SYSV int api_strcoll_l(const char* left, const char* right, void*) {
    return std::strcmp(left, right);
}

SHIM_SYSV int api_wcscoll_l(const uint32_t* left, const uint32_t* right, void*) {
    while (*left && *left == *right) {
        ++left;
        ++right;
    }
    return *left < *right ? -1 : *left > *right ? 1 : 0;
}

SHIM_SYSV size_t api_strxfrm_l(char* destination, const char* source_text, size_t size, void*) {
    size_t length = std::strlen(source_text);
    if (size) {
        size_t copied = length < size - 1 ? length : size - 1;
        std::memcpy(destination, source_text, copied);
        destination[copied] = '\0';
    }
    return length;
}

SHIM_SYSV size_t api_wcsxfrm_l(uint32_t* destination, const uint32_t* source_text,
                               size_t size, void*) {
    size_t length = 0;
    while (source_text[length]) ++length;
    if (size) {
        size_t copied = length < size - 1 ? length : size - 1;
        std::memcpy(destination, source_text, copied * sizeof(uint32_t));
        destination[copied] = 0;
    }
    return length;
}

SHIM_SYSV size_t api_strftime_l(char* destination, size_t size, const char* format,
                                const struct tm* time, void*) {
    // bionic and UCRT share the initial nine int fields of struct tm. UCRT's
    // strftime reads that portable prefix, not bionic's trailing tm_gmtoff.
    return std::strftime(destination, size, format, time);
}

SHIM_SYSV long long api_strtoll_l(const char* text, char** end, int base, void*) {
    return std::strtoll(text, end, base);
}

SHIM_SYSV unsigned long long api_strtoull_l(const char* text, char** end, int base, void*) {
    return std::strtoull(text, end, base);
}

SHIM_SYSV long double api_strtold_l(const char* text, char** end, void*) {
    // UCRT has no 80-bit strtold; narrow after parsing. The compilation flag
    // ensures the cast back uses a real SysV 80-bit x87 return, not Win64 double.
    return static_cast<long double>(std::strtod(text, end));
}

} // namespace

void add_locale_symbols(std::vector<shimmed_symbol>& list) {
    list.insert(list.end(), {
        {"__ctype_get_mb_cur_max", (void*)api___ctype_get_mb_cur_max},
        {"newlocale", (void*)api_newlocale},
        {"freelocale", (void*)api_freelocale},
        {"uselocale", (void*)api_uselocale},
        {"localeconv", (void*)api_localeconv},
        {"iswalpha_l", (void*)api_iswalpha_l},
        {"iswblank_l", (void*)api_iswblank_l},
        {"iswcntrl_l", (void*)api_iswcntrl_l},
        {"iswdigit_l", (void*)api_iswdigit_l},
        {"iswgraph_l", (void*)api_iswgraph_l},
        {"iswlower_l", (void*)api_iswlower_l},
        {"iswprint_l", (void*)api_iswprint_l},
        {"iswpunct_l", (void*)api_iswpunct_l},
        {"iswspace_l", (void*)api_iswspace_l},
        {"iswupper_l", (void*)api_iswupper_l},
        {"iswxdigit_l", (void*)api_iswxdigit_l},
        {"towlower_l", (void*)api_towlower_l},
        {"towupper_l", (void*)api_towupper_l},
        {"strcoll_l", (void*)api_strcoll_l},
        {"wcscoll_l", (void*)api_wcscoll_l},
        {"strxfrm_l", (void*)api_strxfrm_l},
        {"wcsxfrm_l", (void*)api_wcsxfrm_l},
        {"strftime_l", (void*)api_strftime_l},
        {"strtoll_l", (void*)api_strtoll_l},
        {"strtoull_l", (void*)api_strtoull_l},
        {"strtold_l", (void*)api_strtold_l},
    });
}

} // namespace shim::win32
