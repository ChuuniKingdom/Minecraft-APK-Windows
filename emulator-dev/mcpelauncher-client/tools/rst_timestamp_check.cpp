// ARGENT 2026-12-03: standalone check of the RST timestamp helpers.
//
// The emulator only ever signs requests with a correct clock these days, so
// the "stale stamp" branch of the guard is hard to reach from a normal run.
// This program feeds the helpers the stamp that the real sign-in attempt used
// (captured 2026-12-02 06:20:14 JST, see acc-flow-arg-xal14.out.txt) and
// checks the arithmetic that decides whether a warning is printed.
//
// Build and run (no emulator, no network):
//   clang++ -std=c++17 -I src/jni tools/rst_timestamp_check.cpp -o rst_timestamp_check.exe
//   ./rst_timestamp_check.exe

#include <cstdio>
#include <cstdlib>
#include <string>

#include "rst_timestamp.h"

namespace {

int failures = 0;

void check(bool condition, const char *what) {
    if (condition) {
        std::printf("ok   - %s\n", what);
    } else {
        std::printf("FAIL - %s\n", what);
        failures++;
    }
}

// Minimal base64 encoder for the synthetic header values below.
std::string encode(const std::string &raw) {
    static const char *alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    int buf = 0;
    int bits = 0;
    for (unsigned char c : raw) {
        buf = (buf << 8) | c;
        bits += 8;
        while (bits >= 6) {
            bits -= 6;
            out.push_back(alphabet[(buf >> bits) & 0x3F]);
        }
    }
    if (bits > 0) {
        out.push_back(alphabet[(buf << (6 - bits)) & 0x3F]);
    }
    while (out.size() % 4 != 0) out.push_back('=');
    return out;
}

// "00 00 00 01" + the 8 byte FILETIME + 64 bytes of signature.
std::string signatureHeader(unsigned long long filetime) {
    std::string raw;
    raw.push_back((char) 0x00);
    raw.push_back((char) 0x00);
    raw.push_back((char) 0x00);
    raw.push_back((char) 0x01);
    for (int i = 7; i >= 0; i--) {
        raw.push_back((char) ((filetime >> (i * 8)) & 0xFF));
    }
    for (int i = 0; i < 64; i++) raw.push_back((char) (i * 7 + 1));
    return encode(raw);
}

// The stamp the guest produced during the 2026-12-02 sign-in attempt.
constexpr unsigned long long kArm14Filetime = 0x01dd82577c46799bULL;
// 2026-12-02T21:20:14Z - the instant that request was really sent.
constexpr long long kArm14RealInstant = 1796246414LL;

} // namespace

int main() {
    unsigned long long filetime = 0;

    // The captured stamp decodes to 2026-12-02T12:20:14Z, nine hours behind
    // the real 21:20:14Z - the reason sisu.xboxlive.com answered 403.
    std::string header = signatureHeader(kArm14Filetime);
    check(rst::decodeFiletime(header, &filetime), "arm 14 stamp decodes");
    check(filetime == kArm14Filetime, "arm 14 FILETIME round trips");
    long long skew = rst::skewSeconds(filetime, kArm14RealInstant);
    // The stamp carries sub-second digits, so the difference is 32400 s minus
    // the fraction of a second that the capture recorded.
    check(skew <= -32399LL && skew >= -32400LL, "arm 14 stamp is 32400 s (9 h) behind the host clock");
    check(skew < -rst::kMaxSkewSeconds, "arm 14 stamp trips the warning threshold");

    // A stamp of "now" is not stale.
    unsigned long long now = rst::kFiletimeEpoch + (unsigned long long) kArm14RealInstant * 10000000ULL;
    check(rst::decodeFiletime(signatureHeader(now), &filetime), "fresh stamp decodes");
    check(rst::skewSeconds(filetime, kArm14RealInstant) == 0LL, "fresh stamp has no skew");

    // Values that are not RST stamps are ignored.
    check(!rst::decodeFiletime("not-base64-at-all", &filetime), "garbage is rejected");
    check(!rst::decodeFiletime(encode(std::string(64, 'x')), &filetime), "non RST blob is rejected");

    std::printf(failures == 0 ? "rst_timestamp_check: PASS\n" : "rst_timestamp_check: FAIL (%d)\n", failures);
    return failures == 0 ? 0 : 1;
}
