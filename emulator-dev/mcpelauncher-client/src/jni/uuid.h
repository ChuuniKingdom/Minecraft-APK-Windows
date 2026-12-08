#pragma once
#include <fake-jni/fake-jni.h>
#include <string>

class UUID : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("java/util/UUID")

    // Default constructor: makes UUID default-constructible, which is what
    // lets jnivm install a Class::Instantiate for it (jnivm's Factory<T> only
    // fires for default-constructible types, env.h:54). Without it, any
    // resolution path that falls back to defaultVal<jobject>() returns null
    // to the guest, and the guest then calls toString() on that null jobject.
    // Observed 2026-12-02: EXCEPTION_ACCESS_VIOLATION in UUID::toString
    // (mov rcx,[rdx+0x58] with rdx=null) ~10s into the guest XAL init chain.
    UUID() : uuid(std::make_shared<FakeJni::JString>(randomUuidString(true))) {}

    static std::shared_ptr<UUID> randomUUID();
    static std::shared_ptr<UUID> makeRandomUUID(bool hyphens);
    // java.util.UUID.fromString: the guest's XAL parses UUID strings. Java
    // throws IllegalArgumentException on malformed input; there is no usable
    // exception path for the guest here, so malformed input yields a fresh
    // random UUID instead of a crash.
    static std::shared_ptr<UUID> fromString(std::shared_ptr<FakeJni::JString> str);
    std::shared_ptr<FakeJni::JString> toString();

private:
    UUID(std::shared_ptr<FakeJni::JString> uuid);

    static std::string randomUuidString(bool hyphens);

    std::shared_ptr<FakeJni::JString> uuid;
};
