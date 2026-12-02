#pragma once
#include <fake-jni/fake-jni.h>
#include "main_activity.h"

// Host-side XAL Java stubs (ARGENT, 2026-12-02).
//
// The guest's XAL init chain (XalInitialize -> Xal::State::CreateGlobalState)
// calls into these Java classes through fake-jni. Two of them are NOT exported
// by the guest as JNI natives (llvm-nm -D libminecraftpe.so has no
// Java_com_microsoft_xal_androidjava_XalInitTelemetry / _DeviceInfo entries),
// so the host must implement them; measured otherwise as
// "[JNIVM]: FindClass com/microsoft/xal/androidjava/XalInitTelemetry" ->
// "Unresolved symbol ... StaticMethod=`initOneDS`" -> guest throws Xal::Exception
// (argent-xalinit run, 2026-12-02 18:39).
//
// The remaining two classes (PresenceManager, XalLogger) ARE guest-exported
// natives (Java_com_microsoft_xal_androidjava_PresenceManager_pausePresence /
// _resumePresence, Java_com_microsoft_xal_logging_XalLogger_nativeLogBatch);
// empty shells are enough - the guest's own RegisterNatives binds the
// implementations (jnivm AllowNative probing, commit 204813a).

// com/microsoft/xal/androidjava/XalInitTelemetry - OneDS/EventsSDK telemetry
// bootstrap. No-op on this port (no telemetry backend wired to XAL yet).
class XalInitTelemetry : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/microsoft/xal/androidjava/XalInitTelemetry")
    static void initOneDS(std::shared_ptr<Context> context) {
        (void)context;
    }
};

// com/microsoft/xal/androidjava/DeviceInfo - device facts for XAL telemetry.
class XalDeviceInfo : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/microsoft/xal/androidjava/DeviceInfo")
    static std::shared_ptr<FakeJni::JString> GetOsVersion() {
        // Android-side this returns e.g. "13"; XAL only logs it.
        return std::make_shared<FakeJni::JString>("Windows");
    }
};

// Guest-implemented natives (RegisterNatives from the guest's JNI_OnLoad).
class XalPresenceManager : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/microsoft/xal/androidjava/PresenceManager")
};

// Guest-implemented native (Java_com_microsoft_xal_logging_XalLogger_nativeLogBatch).
class XalLogger : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/microsoft/xal/logging/XalLogger")
};
