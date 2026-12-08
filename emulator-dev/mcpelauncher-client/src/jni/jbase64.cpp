#include "jbase64.h"
#include "base64.h" // T81bd 2026-11-29: bundled beside jbase64.cpp (not on any -I path)

FakeJni::JInt JBase64::DEFAULT = 0;

std::shared_ptr<FakeJni::JByteArray> JBase64::decode(std::shared_ptr<FakeJni::JString> value, int flags) {
    auto dec = Base64::decode(value->asStdString());
    auto ret = std::make_shared<FakeJni::JByteArray>(dec.length());
    memcpy(ret->getArray(), dec.data(), dec.length());
    return ret;
}
