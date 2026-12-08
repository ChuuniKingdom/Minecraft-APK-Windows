// ARGENT 2026-12-03: standalone check of the ProofKey coordinate encoding.
//
// The guest contract (com.microsoft.xal.crypto.EccPubKey.getBase64Coordinate in
// the shipped classes3.dex) always encodes a public key coordinate as exactly
// 32 bytes and then base64url encodes it without padding, so the value on the
// wire is always 43 characters. The port used to encode the coordinate with
// the minimal length (BN_bn2bin), which drops the leading zero byte of a
// coordinate whose top byte is zero (about one key in 256) and produces a
// 42 character value. The device auth endpoint rejects that with HTTP 403
// (measured: 31 byte x -> 403, 32 byte x -> 200).
//
// This program encodes random P-256 public keys three ways - the way the DEX
// does, the way the port did, and the way the port does now - and compares
// them. No emulator and no network are needed.
//
// Build and run (from the mcpelauncher-client directory):
//   clang++ -std=c++17 -Wno-deprecated-declarations \
//       -I ../external/base64/include \
//       tools/ecdsa_coordinate_check.cpp ../external/base64/src/base64.cpp \
//       -lcrypto -o ecdsa_coordinate_check.exe
//   ./ecdsa_coordinate_check.exe

#include <base64.h>

#include <openssl/bn.h>
#include <openssl/ec.h>
#include <openssl/obj_mac.h>

#include <algorithm>
#include <cstdio>
#include <map>
#include <stdexcept>
#include <string>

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

std::string toBase64Url(const std::string &buf) {
    auto b64 = Base64::encode(buf, false);
    std::transform(b64.begin(), b64.end(), b64.begin(), [](char c) {
        if (c == '+') return '-';
        if (c == '/') return '_';
        return c;
    });
    return b64;
}

// minimal big endian representation, no leading zero bytes (BN_bn2bin)
std::string encodeMinimal(const BIGNUM *value) {
    auto len = BN_num_bytes(value);
    std::string buf(len, '\0');
    if (BN_bn2bin(value, (unsigned char *) buf.data()) != len) {
        throw std::runtime_error("BN_bn2bin failed");
    }
    return buf;
}

// fixed width, zero padded on the left (BN_bn2binpad with the field size)
std::string encodePadded(const BIGNUM *value, int n) {
    std::string buf(n, '\0');
    if (BN_bn2binpad(value, (unsigned char *) buf.data(), n) != n) {
        throw std::runtime_error("BN_bn2binpad failed");
    }
    return buf;
}

// java.math.BigInteger.toByteArray(): minimal big endian bytes, with a zero
// byte in front when the top bit of the first byte is set
std::string toByteArray(const BIGNUM *value) {
    auto buf = encodeMinimal(value);
    if (!buf.empty() && ((unsigned char) buf[0] & 0x80)) {
        buf.insert(buf.begin(), '\0');
    }
    return buf;
}

// com.microsoft.xal.crypto.EccPubKey.getBase64Coordinate: copy the bytes into
// a 32 byte buffer (zero padded on the left) and base64url encode 32 bytes
std::string encodeLikeDex(const BIGNUM *value) {
    auto src = toByteArray(value);
    const size_t len = src.size();
    std::string buf(32, '\0');
    if (len <= 32) {
        // System.arraycopy(src, 0, dest, 32 - len, len)
        std::copy(src.begin(), src.end(), buf.begin() + (32 - len));
    } else {
        // offset = len - 32, Base64.encodeToString(buf, offset, 32, 11)
        std::copy(src.begin() + (len - 32), src.end(), buf.begin());
    }
    return toBase64Url(buf);
}

} // namespace

int main() {
    EC_GROUP *group = EC_GROUP_new_by_curve_name(NID_X9_62_prime256v1);
    if (!group) {
        std::printf("FAIL - could not create the P-256 group\n");
        return 1;
    }
    const int n = (EC_GROUP_order_bits(group) + 7) / 8;   // 32

    const int rounds = 2000;
    std::map<int, int> minimalLengths;
    std::map<int, int> paddedLengths;
    std::map<int, int> dexLengths;
    int shortMinimal = 0;
    int dexMismatch = 0;
    int valueMismatch = 0;
    int paddedMismatch = 0;

    for (int i = 0; i < rounds; i++) {
        EC_KEY *key = EC_KEY_new();
        EC_KEY_set_group(key, group);
        EC_KEY_generate_key(key);
        const EC_POINT *point = EC_KEY_get0_public_key(key);
        BIGNUM *x = BN_new(), *y = BN_new();
        EC_POINT_get_affine_coordinates(group, point, x, y, nullptr);

        for (const BIGNUM *value : {x, y}) {
            auto minimal = encodeMinimal(value);
            auto padded = encodePadded(value, n);
            auto dex = encodeLikeDex(value);

            minimalLengths[(int) toBase64Url(minimal).size()]++;
            paddedLengths[(int) toBase64Url(padded).size()]++;
            dexLengths[(int) dex.size()]++;

            if (minimal.size() != padded.size()) {
                shortMinimal++;
                // the minimal form is the padded form without its leading zero
                // bytes, so both carry the same number
                auto stripped = padded;
                size_t start = 0;
                while (start < stripped.size() && stripped[start] == '\0') {
                    start++;
                }
                if (stripped.substr(start) != minimal) {
                    valueMismatch++;
                }
            }
            if (dex != toBase64Url(padded)) {
                dexMismatch++;
            }
            if (padded.size() != (size_t) n) {
                paddedMismatch++;
            }
        }

        BN_free(x);
        BN_free(y);
        EC_KEY_free(key);
    }
    EC_GROUP_free(group);

    std::printf("field size: %d bytes, %d keys (%d coordinates)\n", n, rounds, rounds * 2);
    std::printf("minimal length encoding:");
    for (auto &e : minimalLengths) std::printf(" %d chars x%d", e.first, e.second);
    std::printf("\npadded encoding:");
    for (auto &e : paddedLengths) std::printf(" %d chars x%d", e.first, e.second);
    std::printf("\nDEX encoding:");
    for (auto &e : dexLengths) std::printf(" %d chars x%d", e.first, e.second);
    std::printf("\n");

    check(n == 32, "the P-256 field size is 32 bytes");
    check(paddedLengths.size() == 1 && paddedLengths.begin()->first == 43,
          "the padded encoding is always 43 base64url characters");
    check(dexLengths.size() == 1 && dexLengths.begin()->first == 43,
          "the DEX encoding is always 43 base64url characters");
    check(dexMismatch == 0, "the padded encoding matches the DEX encoding byte for byte");
    check(paddedMismatch == 0, "the padded encoding is always 32 bytes");
    check(valueMismatch == 0, "the short encoding carried the same number as the padded one");
    std::printf("coordinates where the old minimal length encoding was short: %d\n", shortMinimal);

    std::printf("%s\n", failures == 0 ? "RESULT: PASS" : "RESULT: FAIL");
    return failures == 0 ? 0 : 1;
}
