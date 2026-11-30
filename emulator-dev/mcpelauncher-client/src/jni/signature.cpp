#include "signature.h"

void Signature::initVerify(std::shared_ptr<PublicKey> key) {
}

// cohtml::VerifiyLicenseKey() feeds the signed payload through
// Signature.update() before verify(); the port's Signature has no crypto
// backend, so the payload is not kept.
void Signature::update(std::shared_ptr<FakeJni::JByteArray> a) {
}

FakeJni::JBoolean Signature::verify(std::shared_ptr<FakeJni::JByteArray> a) {
    return true;
}

std::shared_ptr<Signature> Signature::getInstance(std::shared_ptr<FakeJni::JString>) {
    return std::make_shared<Signature>();
}
