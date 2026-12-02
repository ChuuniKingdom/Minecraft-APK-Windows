
#pragma once
#include <fake-jni/fake-jni.h>
#include "java_types.h"
#include "main_activity.h"

class AndroidJniHelperMultiplayer : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/microsoft/playfab/utilities/multiplayer/AndroidJniHelperMultiplayer");

    static std::shared_ptr<FakeJni::JString> createUUID();
    static std::shared_ptr<FakeJni::JString> getDefaultLanguage() {
        return std::make_shared<FakeJni::JString>("en");
    }
    // Async web requests are not serviced on this port; the guest treats the
    // call as fire-and-forget, so a no-op keeps its request bookkeeping moving.
    static void executeWebRequest(std::shared_ptr<FakeJni::JString>, std::shared_ptr<FakeJni::JString>,
                                  std::shared_ptr<FakeJni::JString>, std::shared_ptr<HashMap>,
                                  std::shared_ptr<FakeJni::JByteArray>, std::shared_ptr<FakeJni::JByteArray>) {}
    static std::shared_ptr<FakeJni::JByteArray> getBufferFromFile(std::shared_ptr<Context>, std::shared_ptr<FakeJni::JString>) {
        return std::make_shared<FakeJni::JByteArray>();
    }
};

class HttpResponseMultiplayer : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/microsoft/playfab/utilities/multiplayer/HttpResponseMultiplayer")

    FakeJni::JInt getStatusCode() { return 200; }
    std::shared_ptr<FakeJni::JString> getResponseBody() {
        return std::make_shared<FakeJni::JString>("");
    }
};

class EventTracerHelperMultiplayer : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/microsoft/playfab/utilities/multiplayer/EventTracerHelperMultiplayer");
    static std::shared_ptr<FakeJni::JArray<FakeJni::JString>> getPlayFabEventCommonFields(std::shared_ptr<FakeJni::JString> s);
};