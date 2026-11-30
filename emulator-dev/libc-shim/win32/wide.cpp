// SIGMA: UTF-8, 32-bit wchar_t, and wide numeric imports used by guest ELFs.
//
// Do not route these through the Windows CRT's 16-bit wchar_t or 32-bit long.
// The file is compiled with -mlong-double-80 because wcstold returns through
// the guest SysV x87 ABI. Wide stdio/varargs stay in their existing owners.

#include "abi.h"
#include "errno_shim.h"

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace shim::win32 {
namespace {

constexpr uint32_t guest_weof = 0xffffffffu;
constexpr size_t conversion_error = static_cast<size_t>(-1);
constexpr size_t conversion_incomplete = static_cast<size_t>(-2);

// bionic x86_64 mbstate_t is eight opaque bytes. These routines own its
// interpretation: a caller zero-initializes it, then this file preserves a
// partial UTF-8 sequence across calls. No host CRT mbstate_t is involved.
struct GuestMbState {
    uint8_t buffered;
    uint8_t expected;
    uint8_t bytes[4];
    uint16_t reserved;
};
static_assert(sizeof(GuestMbState) == 8, "bionic mbstate_t storage");

GuestMbState* state_for(GuestMbState* state) {
    thread_local GuestMbState internal {};
    return state ? state : &internal;
}

bool continuation(uint8_t byte) {
    return (byte & 0xc0) == 0x80;
}

bool decode_utf8(const GuestMbState& state, uint32_t& codepoint) {
    const uint8_t* bytes = state.bytes;
    if (state.buffered != state.expected || state.expected < 2 || state.expected > 4)
        return false;
    for (uint8_t i = 1; i < state.expected; ++i) {
        if (!continuation(bytes[i])) return false;
    }
    uint32_t value = bytes[0] & (0x7fu >> state.expected);
    for (uint8_t i = 1; i < state.expected; ++i)
        value = (value << 6) | (bytes[i] & 0x3f);
    const uint32_t minimum = state.expected == 2 ? 0x80 : state.expected == 3 ? 0x800 : 0x10000;
    if (value < minimum || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff))
        return false;
    codepoint = value;
    return true;
}

size_t encode_utf8(uint32_t codepoint, char* output) {
    if (codepoint <= 0x7f) {
        output[0] = static_cast<char>(codepoint);
        return 1;
    }
    if (codepoint <= 0x7ff) {
        output[0] = static_cast<char>(0xc0 | (codepoint >> 6));
        output[1] = static_cast<char>(0x80 | (codepoint & 0x3f));
        return 2;
    }
    if (codepoint >= 0xd800 && codepoint <= 0xdfff) return conversion_error;
    if (codepoint <= 0xffff) {
        output[0] = static_cast<char>(0xe0 | (codepoint >> 12));
        output[1] = static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f));
        output[2] = static_cast<char>(0x80 | (codepoint & 0x3f));
        return 3;
    }
    if (codepoint <= 0x10ffff) {
        output[0] = static_cast<char>(0xf0 | (codepoint >> 18));
        output[1] = static_cast<char>(0x80 | ((codepoint >> 12) & 0x3f));
        output[2] = static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f));
        output[3] = static_cast<char>(0x80 | (codepoint & 0x3f));
        return 4;
    }
    return conversion_error;
}

SHIM_SYSV size_t api_mbrtowc(uint32_t* output, const char* text, size_t size,
                             GuestMbState* state_pointer) {
    static const char empty[] = "";
    if (!text) {
        text = empty;
        size = 1;
        output = nullptr;
    }
    GuestMbState* state = state_for(state_pointer);
    size_t used = 0;
    while (used < size) {
        uint8_t byte = static_cast<uint8_t>(text[used]);
        if (!state->buffered) {
            if (byte <= 0x7f) {
                ++used;
                *state = {};
                if (output) *output = byte;
                return byte == 0 ? 0 : used;
            }
            if (byte >= 0xc2 && byte <= 0xdf) state->expected = 2;
            else if (byte >= 0xe0 && byte <= 0xef) state->expected = 3;
            else if (byte >= 0xf0 && byte <= 0xf4) state->expected = 4;
            else {
                *state = {};
                errno = guest_errno::from_host(EILSEQ);
                return conversion_error;
            }
            state->bytes[0] = byte;
            state->buffered = 1;
        } else {
            if (!continuation(byte) || state->buffered >= state->expected) {
                *state = {};
                errno = guest_errno::from_host(EILSEQ);
                return conversion_error;
            }
            state->bytes[state->buffered++] = byte;
        }
        ++used;
        if (state->buffered == state->expected) {
            uint32_t codepoint = 0;
            if (!decode_utf8(*state, codepoint)) {
                *state = {};
                errno = guest_errno::from_host(EILSEQ);
                return conversion_error;
            }
            if (output) *output = codepoint;
            *state = {};
            return used;
        }
    }
    return conversion_incomplete;
}

SHIM_SYSV size_t api_mbrlen(const char* text, size_t size, GuestMbState* state) {
    return api_mbrtowc(nullptr, text, size, state);
}

SHIM_SYSV int api_mbtowc(uint32_t* output, const char* text, size_t size) {
    size_t result = api_mbrtowc(output, text, size, nullptr);
    if (result == conversion_incomplete) {
        errno = guest_errno::from_host(EILSEQ);
        return -1;
    }
    if (result == conversion_error) return -1;
    return static_cast<int>(result);
}

SHIM_SYSV size_t api_wcrtomb(char* output, uint32_t codepoint, GuestMbState* state_pointer) {
    char local[4];
    if (!output) {
        output = local;
        codepoint = 0;
    }
    GuestMbState* state = state_for(state_pointer);
    *state = {};
    size_t result = encode_utf8(codepoint, output);
    if (result == conversion_error) {
        errno = guest_errno::from_host(EILSEQ);
        return conversion_error;
    }
    return result;
}

SHIM_SYSV size_t api_mbsnrtowcs(uint32_t* destination, const char** source,
                                size_t source_size, size_t limit, GuestMbState* state) {
    const char* cursor = *source;
    size_t remaining = source_size;
    size_t converted = 0;
    while (remaining && (!destination || converted < limit)) {
        uint32_t codepoint = 0;
        size_t result = api_mbrtowc(&codepoint, cursor, remaining, state);
        if (result == conversion_error) return conversion_error;
        if (result == conversion_incomplete) {
            cursor += remaining;
            remaining = 0;
            break;
        }
        if (result == 0) {
            if (destination) destination[converted] = 0;
            *source = nullptr;
            return converted;
        }
        if (destination) destination[converted] = codepoint;
        ++converted;
        cursor += result;
        remaining -= result;
    }
    *source = cursor;
    return converted;
}

SHIM_SYSV size_t api_wcsnrtombs(char* destination, const uint32_t** source,
                                size_t source_size, size_t limit, GuestMbState* state_pointer) {
    const uint32_t* cursor = *source;
    size_t consumed = 0;
    size_t produced = 0;
    GuestMbState* state = state_for(state_pointer);
    while (consumed < source_size) {
        char encoded[4];
        uint32_t codepoint = *cursor;
        size_t bytes = encode_utf8(codepoint, encoded);
        if (bytes == conversion_error) {
            errno = guest_errno::from_host(EILSEQ);
            return conversion_error;
        }
        if (destination && produced + bytes > limit) break;
        if (destination) std::memcpy(destination + produced, encoded, bytes);
        ++cursor;
        ++consumed;
        if (codepoint == 0) {
            *state = {};
            *source = nullptr;
            return produced;
        }
        produced += bytes;
    }
    *source = cursor;
    return produced;
}

SHIM_SYSV uint32_t api_btowc(int value) {
    if (value >= 0 && value <= 0x7f) return static_cast<uint32_t>(value);
    return guest_weof;
}

SHIM_SYSV int api_wctob(uint32_t codepoint) {
    return codepoint <= 0x7f ? static_cast<int>(codepoint) : -1;
}

SHIM_SYSV uint32_t* api_wmemmove(uint32_t* destination, const uint32_t* source, size_t size) {
    return static_cast<uint32_t*>(std::memmove(destination, source, size * sizeof(uint32_t)));
}

struct WideInput {
    std::string bytes;
    // Byte-boundary to original wide-character index. Host numeric parsers
    // stop only at ASCII syntax boundaries, never inside a UTF-8 codepoint.
    std::vector<size_t> wide_index;
};

WideInput widen_for_parser(const uint32_t* text) {
    WideInput converted;
    converted.wide_index.push_back(0);
    for (size_t index = 0;; ++index) {
        char encoded[4];
        size_t count = encode_utf8(text[index], encoded);
        if (count == conversion_error) {
            // Numeric conversion stops at invalid wide input. U+FFFD is also
            // non-numeric and gives endptr the same original wide index.
            encoded[0] = static_cast<char>(0xef);
            encoded[1] = static_cast<char>(0xbf);
            encoded[2] = static_cast<char>(0xbd);
            count = 3;
        }
        for (size_t byte = 0; byte < count; ++byte) {
            converted.bytes.push_back(encoded[byte]);
            converted.wide_index.push_back(index + (byte + 1 == count ? 1 : 0));
        }
        if (text[index] == 0) break;
    }
    return converted;
}

const uint32_t* parser_end(const WideInput& converted, const uint32_t* original,
                           const char* parse_end) {
    size_t offset = static_cast<size_t>(parse_end - converted.bytes.data());
    if (offset >= converted.wide_index.size()) offset = converted.wide_index.size() - 1;
    return original + converted.wide_index[offset];
}

SHIM_SYSV double api_wcstod(const uint32_t* text, uint32_t** end) {
    WideInput converted = widen_for_parser(text);
    char* parse_end = nullptr;
    double result = std::strtod(converted.bytes.c_str(), &parse_end);
    if (end) *end = const_cast<uint32_t*>(parser_end(converted, text, parse_end));
    return result;
}

SHIM_SYSV float api_wcstof(const uint32_t* text, uint32_t** end) {
    WideInput converted = widen_for_parser(text);
    char* parse_end = nullptr;
    float result = std::strtof(converted.bytes.c_str(), &parse_end);
    if (end) *end = const_cast<uint32_t*>(parser_end(converted, text, parse_end));
    return result;
}

SHIM_SYSV long double api_wcstold(const uint32_t* text, uint32_t** end) {
    WideInput converted = widen_for_parser(text);
    char* parse_end = nullptr;
    double parsed = std::strtod(converted.bytes.c_str(), &parse_end);
    if (end) *end = const_cast<uint32_t*>(parser_end(converted, text, parse_end));
    return static_cast<long double>(parsed);
}

SHIM_SYSV int64_t api_wcstol(const uint32_t* text, uint32_t** end, int base) {
    WideInput converted = widen_for_parser(text);
    char* parse_end = nullptr;
    long long result = std::strtoll(converted.bytes.c_str(), &parse_end, base);
    if (end) *end = const_cast<uint32_t*>(parser_end(converted, text, parse_end));
    return static_cast<int64_t>(result);
}

SHIM_SYSV uint64_t api_wcstoul(const uint32_t* text, uint32_t** end, int base) {
    WideInput converted = widen_for_parser(text);
    char* parse_end = nullptr;
    unsigned long long result = std::strtoull(converted.bytes.c_str(), &parse_end, base);
    if (end) *end = const_cast<uint32_t*>(parser_end(converted, text, parse_end));
    return static_cast<uint64_t>(result);
}

SHIM_SYSV long long api_wcstoll(const uint32_t* text, uint32_t** end, int base) {
    return api_wcstol(text, end, base);
}

SHIM_SYSV unsigned long long api_wcstoull(const uint32_t* text, uint32_t** end, int base) {
    return api_wcstoul(text, end, base);
}

} // namespace

void add_wide_symbols(std::vector<shimmed_symbol>& list) {
    list.insert(list.end(), {
        {"btowc", (void*)api_btowc},
        {"mbrlen", (void*)api_mbrlen},
        {"mbrtowc", (void*)api_mbrtowc},
        {"mbsnrtowcs", (void*)api_mbsnrtowcs},
        {"mbtowc", (void*)api_mbtowc},
        {"wcrtomb", (void*)api_wcrtomb},
        {"wcsnrtombs", (void*)api_wcsnrtombs},
        {"wcstod", (void*)api_wcstod},
        {"wcstof", (void*)api_wcstof},
        {"wcstol", (void*)api_wcstol},
        {"wcstold", (void*)api_wcstold},
        {"wcstoll", (void*)api_wcstoll},
        {"wcstoul", (void*)api_wcstoul},
        {"wcstoull", (void*)api_wcstoull},
        {"wctob", (void*)api_wctob},
        {"wmemmove", (void*)api_wmemmove},
    });
}

} // namespace shim::win32
