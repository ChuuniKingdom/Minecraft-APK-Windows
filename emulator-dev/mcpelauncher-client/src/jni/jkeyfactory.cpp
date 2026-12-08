#include "jkeyfactory.h"

std::shared_ptr<KeyFactory> KeyFactory::getInstance(std::shared_ptr<FakeJni::JString>) {
    return std::make_shared<KeyFactory>();
}

std::shared_ptr<PublicKey> KeyFactory::generatePublic(std::shared_ptr<KeySpec>) {
    return std::make_shared<PublicKey>();
}
