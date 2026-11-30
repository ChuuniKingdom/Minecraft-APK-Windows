#pragma once
#include <fake-jni/fake-jni.h>
#include "signature.h"

// Minimal java.security surface used by cohtml::VerifiyLicenseKey() in
// libminecraftpe.so: the guest builds an X509EncodedKeySpec from an embedded
// RSA public key, asks a KeyFactory for a PublicKey and finally verifies the
// license blob with java.security.Signature ("SHA256withRSA").
//
// The public key bytes are not parsed here (the port has no RSA provider in
// this configuration); the classes exist so the guest's normal verification
// code path can run instead of aborting on a null object.
class KeySpec : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("java/security/spec/KeySpec")
};

class X509EncodedKeySpec : public KeySpec {
public:
    DEFINE_CLASS_NAME("java/security/spec/X509EncodedKeySpec", KeySpec)
    X509EncodedKeySpec(std::shared_ptr<FakeJni::JByteArray> encoded) : encoded(encoded) {}
    std::shared_ptr<FakeJni::JByteArray> encoded;
};

class KeyFactory : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("java/security/KeyFactory")
    static std::shared_ptr<KeyFactory> getInstance(std::shared_ptr<FakeJni::JString>);
    std::shared_ptr<PublicKey> generatePublic(std::shared_ptr<KeySpec>);
};
