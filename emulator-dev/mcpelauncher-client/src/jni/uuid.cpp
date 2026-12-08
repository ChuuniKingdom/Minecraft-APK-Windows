#include "uuid.h"
#include <random>
#include <climits>

UUID::UUID(std::shared_ptr<FakeJni::JString> uuid) : uuid(uuid) {
}

std::string UUID::randomUuidString(bool hyphens) {
    static std::independent_bits_engine<std::random_device, CHAR_BIT, unsigned char> engine;
    unsigned char rawBytes[16];
    std::generate(rawBytes, rawBytes + 16, std::ref(engine));
    rawBytes[6] = (rawBytes[6] & (unsigned char)0x0Fu) | (unsigned char)0x40u;
    rawBytes[8] = (rawBytes[8] & (unsigned char)0x3Fu) | (unsigned char)0x80u;
    std::string ret;
    ret.resize(hyphens ? 37 : 33);
    snprintf((char*)ret.c_str(), hyphens ? 37 : 33, hyphens ? "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x" : "%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x",
             rawBytes[0], rawBytes[1], rawBytes[2], rawBytes[3],
             rawBytes[4], rawBytes[5], rawBytes[6], rawBytes[7],
             rawBytes[8], rawBytes[9], rawBytes[10], rawBytes[11],
             rawBytes[12], rawBytes[13], rawBytes[14], rawBytes[15]);
    ret.resize(hyphens ? 36 : 32);
    return ret;
}

std::shared_ptr<UUID> UUID::randomUUID() {
    return makeRandomUUID(true);
}

std::shared_ptr<UUID> UUID::makeRandomUUID(bool hyphens) {
    return std::shared_ptr<UUID>(new UUID(std::make_shared<FakeJni::JString>(randomUuidString(hyphens))));
}

std::shared_ptr<UUID> UUID::fromString(std::shared_ptr<FakeJni::JString> str) {
    if(!str) {
        return makeRandomUUID(true);
    }
    std::string s = str->asStdString();
    // Accept the canonical 8-4-4-4-12 form with or without hyphens, wrapped
    // in optional braces, like java.util.UUID.fromString does (minus the
    // IllegalArgumentException - see the header note).
    if(!s.empty() && s.front() == '{' && s.back() == '}') {
        s = s.substr(1, s.size() - 2);
    }
    std::string hex;
    hex.reserve(32);
    for(char c : s) {
        if(c == '-') continue;
        hex.push_back(c);
    }
    if(hex.size() != 32) {
        return makeRandomUUID(true);
    }
    for(char c : hex) {
        if(!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) {
            return makeRandomUUID(true);
        }
    }
    return std::shared_ptr<UUID>(new UUID(std::make_shared<FakeJni::JString>(s)));
}

std::shared_ptr<FakeJni::JString> UUID::toString() {
    if(!uuid) {
        // Defensive: a default-constructed or descriptor-instantiated UUID
        // object must never hand the guest a null jstring.
        uuid = std::make_shared<FakeJni::JString>("00000000-0000-0000-0000-000000000000");
    }
    return uuid;
}
