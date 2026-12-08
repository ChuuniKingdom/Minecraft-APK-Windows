#pragma once
// T81bd 2026-11-29: upstream's base64.h was not in the tree; minimal stdlib
// implementation of what JBase64 uses (Base64::decode).
#include <string>

namespace Base64 {

inline std::string decode(const std::string &in) {
    auto val = [](char c) -> int {
        if(c >= 'A' && c <= 'Z') return c - 'A';
        if(c >= 'a' && c <= 'z') return c - 'a' + 26;
        if(c >= '0' && c <= '9') return c - '0' + 52;
        if(c == '+') return 62;
        if(c == '/') return 63;
        return -1;
    };
    std::string out;
    int buf = 0, bits = 0;
    for(unsigned char c : in) {
        if(c == '=' || c == '\r' || c == '\n' || c == ' ' || c == '\t')
            continue;
        int v = val((char) c);
        if(v < 0)
            continue;
        buf = (buf << 6) | v;
        bits += 6;
        if(bits >= 8) {
            bits -= 8;
            out.push_back((char) ((buf >> bits) & 0xFF));
        }
    }
    return out;
}

} // namespace Base64
