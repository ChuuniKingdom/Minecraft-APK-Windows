#pragma once
// ARGENT 2026-12-03: the XBL "Signature" request header carries the RST
// (request signature token) proof-of-possession stamp of the signed request:
//
//   00 00 00 01 | 8 byte Windows FILETIME (big endian) | 64 byte ECDSA sig
//
// Xbox Live compares that stamp with its own clock.  A stamp that is hours off
// is rejected and the guest only sees "403 x-err 2148916277" - which is how
// the sign-in chain was stuck for hours (the emulated device calendar used
// local time where UTC was required, so the stamp was nine hours in the past).
//
// The helpers below decode the stamp so the HTTP client can warn about a
// skewed clock instead of letting the failure look like a mysterious 403.
// They live in their own header so that the arithmetic can be checked without
// running the emulator (see tools/rst_timestamp_check.cpp).

#include <string>

#include "base64.h"

namespace rst {

// FILETIME: 100 ns ticks since 1601-01-01.
constexpr unsigned long long kFiletimeEpoch = 116444736000000000ULL;

// A stamp further than this from the host clock cannot pass the server's
// proof-of-possession check.
constexpr long long kMaxSkewSeconds = 300;

// Decodes the Windows FILETIME out of a base64 "Signature" header value.
// Returns false when the value is not an RST stamp.
inline bool decodeFiletime(const std::string &signatureHeader, unsigned long long *filetime) {
    std::string raw = Base64::decode(signatureHeader);
    // 4 byte version + 8 byte FILETIME + the signature itself
    if (raw.size() < 12) return false;
    if ((unsigned char) raw[0] != 0 || (unsigned char) raw[1] != 0 ||
        (unsigned char) raw[2] != 0 || (unsigned char) raw[3] != 1) {
        return false;
    }
    unsigned long long value = 0;
    for (int i = 4; i < 12; i++) {
        value = (value << 8) | (unsigned char) raw[i];
    }
    if (value < kFiletimeEpoch) return false;
    *filetime = value;
    return true;
}

// Seconds between the stamped instant and the host clock: negative means the
// stamp is older than the host clock (the case that fails the server check).
inline long long skewSeconds(unsigned long long filetime, long long nowUnixSeconds) {
    long long signedUs = (long long) ((filetime - kFiletimeEpoch) / 10ULL);
    long long nowUs = nowUnixSeconds * 1000000LL;
    return (signedUs - nowUs) / 1000000LL;
}

} // namespace rst
