#include "ecdsa.h"
#include "uuid.h"

#include <mcpelauncher/path_helper.h>
#include <log.h>
#include <cstdio>
#include <fstream>
#include <vector>

#include "../utf8_path.h"

// TODO migrate to OPENSSL 3 API

Ecdsa::Ecdsa() = default;

class defer
{
    std::function<void()> exec;
public:
    defer(std::function<void()> exec) {
        this->exec = exec;
    }
    ~defer() {
        exec();
    }
};


Ecdsa::~Ecdsa() {
    EC_KEY_free(eckey);
    eckey = nullptr;
    EC_GROUP_free(ecgroup);
    ecgroup = nullptr;
}

void Ecdsa::generateKey(std::shared_ptr<FakeJni::JString> unique_id) {
    if(eckey) {
        EC_KEY_free(eckey);
        eckey = nullptr;
    }
    if(ecgroup) {
        EC_GROUP_free(ecgroup);
        ecgroup = nullptr;
    }
    this->unique_id = unique_id;
    ecgroup = EC_GROUP_new_by_curve_name(NID_X9_62_prime256v1);  // openssl alias of secp256r1
    if(!ecgroup) {
        throw std::runtime_error("OpenSSL failed to allocate group prime256v1");
    }
    eckey = EC_KEY_new();
    if(!eckey) {
        throw std::runtime_error("OpenSSL failed to allocate eckey");
    }
    if(EC_KEY_set_group(eckey, ecgroup) != 1) {
        throw std::runtime_error("OpenSSL failed to EC_KEY_set_group");
    }
    if(EC_KEY_generate_key(eckey) != 1) {
        throw std::runtime_error("OpenSSL failed to EC_KEY_generate_key");
    }
}

std::shared_ptr<FakeJni::JByteArray> Ecdsa::sign(std::shared_ptr<FakeJni::JByteArray> a) {
    ECDSA_SIG *sig = ECDSA_do_sign((const unsigned char *)a->getArray(), a->getSize(), eckey);
    if(!sig) {
        throw std::runtime_error("OpenSSL failed to sign bytearray");
    }
    defer _s([&]() {
        ECDSA_SIG_free(sig);
    });
    auto n = (EC_GROUP_order_bits(ecgroup) + 7) / 8;
    const BIGNUM *r = ECDSA_SIG_get0_r(sig);
    if(!r) {
        throw std::runtime_error("OpenSSL failed to get r");
    }
    const BIGNUM *s = ECDSA_SIG_get0_s(sig);
    if(!s) {
        throw std::runtime_error("OpenSSL failed to get s");
    }
    auto buf = std::make_shared<FakeJni::JByteArray>(2 * n);
    if(BN_bn2binpad(r, (unsigned char *)buf->getArray(), n) != n) {
        throw std::runtime_error("OpenSSL failed to export bignum r");
    }
    if(BN_bn2binpad(s, (unsigned char *)buf->getArray() + n, n) != n) {
        throw std::runtime_error("OpenSSL failed to export bignum s");
    }
    return buf;
}

std::shared_ptr<EcdsaPublicKey> Ecdsa::getPublicKey() {
    return std::make_shared<EcdsaPublicKey>(eckey, ecgroup);
}

std::shared_ptr<FakeJni::JString> Ecdsa::getUniqueId() {
    return unique_id;
}

std::shared_ptr<Ecdsa> Ecdsa::restoreKeyAndId(std::shared_ptr<Context> ctx) {
    // 2026-12-02 measured (arms 7/8): once the descriptor carries the correct
    // JMethodID::STATIC flag the guest really calls this during XAL init, and
    // a null return makes it throw Xal::Exception ~1 s after boot (code=134).
    // 2026-12-03: the key is persisted now (storeKeyPairAndId), so an existing
    // device key is restored instead of a fresh one being minted every run -
    // the XAL ties the RST it signs to the key id the server has seen.
    (void)ctx;
    auto restored = std::make_shared<Ecdsa>();
    if (restored->loadPersistedKey()) {
        return restored;
    }
    restored->generateKey(UUID::randomUUID()->toString());
    return restored;
}

// The device key lives next to the other XAL state so that a second run of
// the emulator reuses the key id the Xbox services already know.
static std::string DeviceKeyPath() {
    return PathHelper::getPrimaryDataDirectory() + "/xal-device-key.bin";
}

bool Ecdsa::loadPersistedKey() {
    std::ifstream file(Utf8Path::path(DeviceKeyPath()), std::ios::binary);
    if (!file.is_open()) {
        return false;
    }
    std::vector<unsigned char> blob((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    // layout: uint32 idLen | id bytes | uint32 derLen | DER private key
    if (blob.size() < 8) {
        return false;
    }
    uint32_t idLen = 0;
    memcpy(&idLen, blob.data(), 4);
    if (idLen > 1024 || blob.size() < 8 + (size_t) idLen) {
        return false;
    }
    std::string id((const char *) blob.data() + 4, idLen);
    uint32_t derLen = 0;
    memcpy(&derLen, blob.data() + 4 + idLen, 4);
    if (derLen == 0 || blob.size() < 8 + (size_t) idLen + derLen) {
        return false;
    }
    const unsigned char *der = blob.data() + 8 + idLen;
    EC_KEY *key = d2i_ECPrivateKey(nullptr, &der, (long) derLen);
    if (!key) {
        return false;
    }
    if (eckey) {
        EC_KEY_free(eckey);
        eckey = nullptr;
    }
    if (ecgroup) {
        EC_GROUP_free(ecgroup);
        ecgroup = nullptr;
    }
    eckey = key;
    // OpenSSL 4.x removed EC_GROUP_up_ref and EC_KEY_get0_group hands out the
    // key's own group as const, so the pointer cannot be stored as-is: the
    // destructor frees `ecgroup` and freeing the key's internal reference
    // would double free.  EC_GROUP_dup gives this side its own reference.
    const EC_GROUP *group = EC_KEY_get0_group(eckey);
    if (group) {
        ecgroup = EC_GROUP_dup(group);
        if (!ecgroup) {
            return false;
        }
    }
    unique_id = std::make_shared<FakeJni::JString>(id);
    return true;
}

FakeJni::JBoolean Ecdsa::storeKeyPairAndId(std::shared_ptr<Context> ctx, std::shared_ptr<FakeJni::JString> id) {
    (void)ctx;
    if (!eckey) {
        Log::warn("Ecdsa", "storeKeyPairAndId called without a key pair");
        return false;
    }
    if (id) {
        unique_id = id;
    }
    unsigned char *der = nullptr;
    int derLen = i2d_ECPrivateKey(eckey, &der);
    if (derLen <= 0 || !der) {
        Log::warn("Ecdsa", "storeKeyPairAndId failed to serialise the device key");
        return false;
    }
    const std::string idStr = unique_id ? unique_id->asStdString() : std::string();
    std::ofstream file(Utf8Path::path(DeviceKeyPath()), std::ios::binary | std::ios::trunc);
    if (!file.is_open()) {
        OPENSSL_free(der);
        Log::warn("Ecdsa", "storeKeyPairAndId could not open '%s'", DeviceKeyPath().c_str());
        return false;
    }
    uint32_t idLen = (uint32_t) idStr.size();
    uint32_t derLen32 = (uint32_t) derLen;
    file.write((const char *) &idLen, 4);
    file.write(idStr.data(), (std::streamsize) idStr.size());
    file.write((const char *) &derLen32, 4);
    file.write((const char *) der, derLen);
    file.close();
    OPENSSL_free(der);
    Log::info("Ecdsa", "storeKeyPairAndId stored the device key '%s' (%d bytes)", idStr.c_str(), derLen32);
    return true;
}

EcdsaPublicKey::EcdsaPublicKey(EC_KEY *eckey, EC_GROUP *ecgroup) {
    const EC_POINT *point = EC_KEY_get0_public_key(eckey);
    if(!point) {
        throw std::runtime_error("OpenSSL failed to get ecdsa public key");
    }
    BIGNUM *x = BN_new(), *y = BN_new();
    defer _s([&]() {
        BN_free(x);
        BN_free(y);
    });
    if(!x || !y) {
        throw std::runtime_error("OpenSSL failed to allocate bignum");
    }
    if(EC_POINT_get_affine_coordinates(ecgroup, point, x, y, NULL) != 1) {
        throw std::runtime_error("OpenSSL failed to get affine coordinates");
    }
    // The guest contract (com.microsoft.xal.crypto.EccPubKey.getBase64Coordinate,
    // verified against the classes3.dex of the shipped APK) always encodes a
    // coordinate as exactly 32 bytes: BigInteger.toByteArray() is copied into
    // a 32 byte buffer (zero padded on the left) and then
    // Base64.encodeToString(buf, offset, 32, 11) is applied, so the result is
    // always 43 base64url characters.
    // BN_bn2bin() with the minimal length drops that padding (a coordinate
    // whose top byte is zero, so the value is below 2^248, becomes 31 bytes ->
    // 42 characters; about one key in 256), which is a contract violation and
    // makes the device auth endpoint answer with HTTP 403 (measured: 31 byte
    // x -> 403, 32 byte x -> 200).
    auto n = (EC_GROUP_order_bits(ecgroup) + 7) / 8;   // 32 for P-256
    // the game uses three base64 flags for https://developer.android.com/reference/android/util/Base64
    // NO_PADDING | NO_WRAP | URL_SAFE, although the sisu auth service seem to accept normal base64 with padding
    auto base64tobase64url = [](char x) {
        if(x == '+') {
            return '-';
        }
        if(x == '/') {
            return '_';
        }
        return x;
    };
    auto encodeCoordinate = [&](const BIGNUM *value) {
        std::string buf(n, '\0');
        if(BN_bn2binpad(value, (unsigned char *)buf.data(), n) != n) {
            throw std::runtime_error("OpenSSL failed to export bignum");
        }
        auto encoded = Base64::encode(buf, false);
        std::transform(encoded.begin(), encoded.end(), encoded.begin(), base64tobase64url);
        return encoded;
    };
    xbase64 = encodeCoordinate(x);
    ybase64 = encodeCoordinate(y);
    Log::info("Ecdsa", "public key encoded x=%d chars y=%d chars (%d bytes each)",
              (int) xbase64.size(), (int) ybase64.size(), n);
}

std::shared_ptr<FakeJni::JString> EcdsaPublicKey::getBase64UrlX() {
    return std::make_shared<FakeJni::JString>(xbase64);
}

std::shared_ptr<FakeJni::JString> EcdsaPublicKey::getBase64UrlY() {
    return std::make_shared<FakeJni::JString>(ybase64);
}
