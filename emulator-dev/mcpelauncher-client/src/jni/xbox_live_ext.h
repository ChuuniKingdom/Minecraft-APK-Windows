#pragma once

#include <fake-jni/fake-jni.h>
#include "main_activity.h"
#include <log.h>

// Extended Xbox Live JNI classes (ARGENT, 2026-12-03).
// These classes are called by the guest during sign-in but were missing from
// the port, causing "Unresolved symbol" / "GetMethodID MISS" in jnivm logs.

// com/microsoft/xbox/services/XboxLiveAppConfig - configuration for Xbox Live services
class XboxLiveAppConfig : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/microsoft/xbox/services/XboxLiveAppConfig")

    XboxLiveAppConfig() = default;

    // The guest queries these during XAL init. Return sensible defaults.
    std::shared_ptr<FakeJni::JString> getTitleId() {
        return std::make_shared<FakeJni::JString>("00000000-0000-0000-0000-000000000000");
    }
    std::shared_ptr<FakeJni::JString> getPrimaryServiceConfigId() {
        return std::make_shared<FakeJni::JString>("00000000-0000-0000-0000-000000000000");
    }
    std::shared_ptr<FakeJni::JString> getSandboxId() {
        return std::make_shared<FakeJni::JString>("RETAIL");
    }
    FakeJni::JBoolean isManaged() {
        return JNI_TRUE;
    }
    std::shared_ptr<FakeJni::JString> getEnvironment() {
        return std::make_shared<FakeJni::JString>("prod");
    }
};

// com/microsoft/xboxtcui/Interop - TCUI (Title Callable UI) interop for sign-in UI
class XboxtcuiInterop : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/microsoft/xboxtcui/Interop")

    XboxtcuiInterop() = default;

    // The guest calls this to show the sign-in UI. We delegate to our XalWebView.
    static void showSignInUI(std::shared_ptr<Context> context, FakeJni::JLong userPtr,
                             std::shared_ptr<FakeJni::JString> startUrl,
                             std::shared_ptr<FakeJni::JString> endUrlPrefix) {
        Log::info("XboxtcuiInterop", "showSignInUI called");
        // The actual sign-in flow is handled by XboxInterop.invokeAuthFlow
        // This is a no-op stub to satisfy the JNI contract.
        (void)context; (void)userPtr; (void)startUrl; (void)endUrlPrefix;
    }

    static void showUserPicker(std::shared_ptr<Context> context, FakeJni::JLong userPtr) {
        Log::info("XboxtcuiInterop", "showUserPicker called");
        (void)context; (void)userPtr;
    }
};

// com/xbox/httpclient/HttpClientRequest$OnRequestCompleted - callback interface
// The guest expects this interface to be implemented for async HTTP responses.
class HttpClientRequestOnRequestCompleted : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/xbox/httpclient/HttpClientRequest$OnRequestCompleted")

    HttpClientRequestOnRequestCompleted() = default;

    // Instance method called when HTTP request completes
    void onRequestCompleted(std::shared_ptr<FakeJni::JObject> response) {
        Log::info("HttpClientRequest$OnRequestCompleted", "onRequestCompleted called");
        (void)response;
    }
};
