#pragma once
#include <fake-jni/fake-jni.h>
#include <log.h>
#include "main_activity.h"

#include <ctime>
#include <string>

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
// The remaining classes (PresenceManager, the logging trio below) ARE
// guest-exported natives (Java_com_microsoft_xal_androidjava_PresenceManager_
// pausePresence / _resumePresence, Java_com_microsoft_xal_logging_XalLogger_
// nativeLogBatch). PresenceManager stays an empty shell - the guest's own
// RegisterNatives binds it (jnivm AllowNative probing, commit 204813a).
// XalLogger/LogEntry/LogLevel are implemented host-side instead (2026-12-03,
// arm 11): the guest XAL native routes its log lines through these Java
// methods, and the TCUI decision path (com.microsoft.xal.browser.* takes an
// XalLogger argument) needs them, so printing them surfaces XAL's internal
// decisions. Port descriptors are probed before the guest's RegisterNatives
// (AllowNative=false), so nativeLogBatch resolves to the port implementation
// rather than the guest export.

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
        // Android-side this returns the Android release, e.g. "13". The guest
        // XAL feeds this into the device.auth request as Properties.Version
        // (arm 14, 2026-12-03: reqbody carried "Version":"13" when this returns
        // "13", so it is NOT log-only). Return "13" to match DeviceType "Android"
        // in the same request; sisu 403 is unchanged either way (arm 14).
        return std::make_shared<FakeJni::JString>("13");
    }
};

// Guest-implemented natives (RegisterNatives from the guest's JNI_OnLoad).
class XalPresenceManager : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/microsoft/xal/androidjava/PresenceManager")

    // DEX contract (classes3.dex): attach ()V static.
    // The guest calls this while its XAL stack comes up.  The guest exports
    // only pausePresence/resumePresence, so `attach` has to be answered by the
    // host - while it was missing, jnivm built an "Unresolved symbol" dummy
    // and the guest's presence/XAL init silently degraded.
    static void attach() {
    }
};

// com/microsoft/xal/logging/XalLogger$LogLevel - log-level enum. DEX contract
// (classes3.dex): static constants Error/Important/Information/Verbose/Warning
// + $VALUES, static valueOf/values, instance ToChar()C / ToInt()I, fields
// m_val I / m_levelChar C, enum <init>(Ljava/lang/String;IIC)V.
class XalLoggerLogLevel : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/microsoft/xal/logging/XalLogger$LogLevel")

    FakeJni::JInt m_val = 0;
    FakeJni::JChar m_levelChar = 'V';

    XalLoggerLogLevel() = default;
    XalLoggerLogLevel(FakeJni::JInt val, FakeJni::JChar ch) : m_val(val), m_levelChar(ch) {}
    XalLoggerLogLevel(std::shared_ptr<FakeJni::JString> name, FakeJni::JInt ordinal, FakeJni::JInt val,
                      FakeJni::JChar ch)
        : m_val(val), m_levelChar(ch) {
        (void) name;
        (void) ordinal;
    }

    static std::shared_ptr<XalLoggerLogLevel> make(FakeJni::JInt val, FakeJni::JChar ch) {
        return std::make_shared<XalLoggerLogLevel>(val, ch);
    }

    static std::shared_ptr<XalLoggerLogLevel> valueOf(std::shared_ptr<FakeJni::JString> name) {
        const std::string n = name ? name->asStdString() : "";
        if(n == "Error") return Error;
        if(n == "Warning") return Warning;
        if(n == "Important") return Important;
        if(n == "Information") return Information;
        return Verbose;
    }
    static std::shared_ptr<FakeJni::JArray<XalLoggerLogLevel>> values() {
        auto arr = std::make_shared<FakeJni::JArray<XalLoggerLogLevel>>(5);
        (*arr)[0] = Verbose;
        (*arr)[1] = Information;
        (*arr)[2] = Important;
        (*arr)[3] = Warning;
        (*arr)[4] = Error;
        return arr;
    }
    FakeJni::JChar ToChar() { return m_levelChar; }
    FakeJni::JInt ToInt() { return m_val; }

    inline static std::shared_ptr<XalLoggerLogLevel> Verbose = make(0, 'V');
    inline static std::shared_ptr<XalLoggerLogLevel> Information = make(1, 'I');
    inline static std::shared_ptr<XalLoggerLogLevel> Important = make(2, 'I');
    inline static std::shared_ptr<XalLoggerLogLevel> Warning = make(3, 'W');
    inline static std::shared_ptr<XalLoggerLogLevel> Error = make(4, 'E');
    inline static std::shared_ptr<FakeJni::JArray<XalLoggerLogLevel>> VALUES_ = values();
};

// com/microsoft/xal/logging/LogEntry - one batched log line. DEX contract:
// <init>(LogLevel;String;)V, Level()I, Message()Ljava/lang/String;,
// fields m_level / m_message.
class XalLogEntry : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/microsoft/xal/logging/LogEntry")

    std::shared_ptr<XalLoggerLogLevel> m_level;
    std::shared_ptr<FakeJni::JString> m_message;

    XalLogEntry() = default;
    XalLogEntry(std::shared_ptr<XalLoggerLogLevel> level, std::shared_ptr<FakeJni::JString> message)
        : m_level(std::move(level)), m_message(std::move(message)) {}

    FakeJni::JInt Level() { return m_level ? m_level->ToInt() : 0; }
    std::shared_ptr<FakeJni::JString> Message() { return m_message; }
};

// com/microsoft/xal/logging/XalLogger - host-side implementation (arm 11,
// 2026-12-03). The guest XAL native calls these to log; every line is printed
// to the port log with tag [XAL] so XAL's internal decisions (including the
// TCUI/webview launch decision) become visible. DEX contract: <init>(String)V,
// Timestamp()Ljava/lang/String;, native static nativeLogBatch(I[LogEntry;)V,
// Log/ Error/ Warning/ Important/ Information/ Verbose, Flush()V, close()V,
// fields TAG / m_subArea / m_leastVerboseLevel.
class XalLogger : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/microsoft/xal/logging/XalLogger")

    std::shared_ptr<FakeJni::JString> m_subArea;
    std::shared_ptr<XalLoggerLogLevel> m_leastVerboseLevel;
    inline static std::shared_ptr<FakeJni::JString> TAG = std::make_shared<FakeJni::JString>("XAL");

    XalLogger() = default;
    explicit XalLogger(std::shared_ptr<FakeJni::JString> subArea) : m_subArea(std::move(subArea)) {}

    static std::string str(std::shared_ptr<FakeJni::JString> s) { return s ? s->asStdString() : std::string(); }
    static void emit(FakeJni::JChar ch, FakeJni::JInt val, const std::string &msg) {
        std::string line = "[";
        line += (char) ch;
        line += "/";
        line += std::to_string((int) val);
        line += "] ";
        line += msg;
        Log::info("XAL", "%s", line.c_str());
    }

    void Log(std::shared_ptr<XalLoggerLogLevel> level, std::shared_ptr<FakeJni::JString> msg) {
        emit(level ? level->ToChar() : '?', level ? level->ToInt() : -1, str(msg));
    }
    void Error(std::shared_ptr<FakeJni::JString> msg) { emit('E', 4, str(msg)); }
    void Warning(std::shared_ptr<FakeJni::JString> msg) { emit('W', 3, str(msg)); }
    void Important(std::shared_ptr<FakeJni::JString> msg) { emit('I', 2, str(msg)); }
    void Information(std::shared_ptr<FakeJni::JString> msg) { emit('I', 1, str(msg)); }
    void Verbose(std::shared_ptr<FakeJni::JString> msg) { emit('V', 0, str(msg)); }
    void Flush() {}
    void close() {}
    std::shared_ptr<FakeJni::JString> Timestamp() {
        char buf[32];
        std::time_t t = std::time(nullptr);
        std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", std::localtime(&t));
        return std::make_shared<FakeJni::JString>(buf);
    }
    static void nativeLogBatch(FakeJni::JInt count, std::shared_ptr<FakeJni::JArray<XalLogEntry>> entries) {
        if(!entries) return;
        const FakeJni::JInt n = entries->getSize();
        for(FakeJni::JInt i = 0; i < n; ++i) {
            if(count > 0 && i >= count) break;
            const auto &e = (*entries)[i];
            if(e) emit(e->m_level ? e->m_level->ToChar() : '?', e->Level(), str(e->m_message));
        }
    }
};
