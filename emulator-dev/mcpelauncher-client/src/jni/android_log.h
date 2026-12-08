#pragma once

// android/util/Log
//
// The guest's native code logs through android.util.Log.  The port never runs
// the guest's DEX, so the only way the guest can log at all is a fake class
// with that exact Java name.  Without one, jnivm resolves every Log.d/e/...
// lookup to a silent "unresolved symbol" stub: the call does nothing, no
// exception is raised, and the guest's own diagnostics disappear - which is
// why the port logs used to be nearly empty while the game was clearly doing
// something.
//
// Errors and warnings are forwarded to the port log unconditionally.  The
// verbose levels (v/d/i) are forwarded only when MCPELAUNCHER_ANDROID_LOG=1 is
// set, because the engine emits them at a very high rate and the port logger
// has no level filter of its own.

#include <fake-jni/fake-jni.h>
#include <log.h>

#include <cstdlib>
#include <cstring>
#include <string>

class AndroidLog : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("android/util/Log")

    // Verbose guest logging is opt-in: MCPELAUNCHER_ANDROID_LOG=1
    static bool verboseEnabled() {
        static bool enabled = []() {
            const char *value = getenv("MCPELAUNCHER_ANDROID_LOG");
            return value != nullptr && value[0] != '\0' && strcmp(value, "0") != 0;
        }();
        return enabled;
    }

    static std::string text(std::shared_ptr<FakeJni::JString> str) {
        return str ? str->asStdString() : std::string();
    }

    static FakeJni::JInt v(std::shared_ptr<FakeJni::JString> tag, std::shared_ptr<FakeJni::JString> msg) {
        if(verboseEnabled())
            Log::trace("guest", "%s: %s", text(tag).c_str(), text(msg).c_str());
        return 0;
    }

    static FakeJni::JInt d(std::shared_ptr<FakeJni::JString> tag, std::shared_ptr<FakeJni::JString> msg) {
        if(verboseEnabled())
            Log::debug("guest", "%s: %s", text(tag).c_str(), text(msg).c_str());
        return 0;
    }

    static FakeJni::JInt i(std::shared_ptr<FakeJni::JString> tag, std::shared_ptr<FakeJni::JString> msg) {
        if(verboseEnabled())
            Log::info("guest", "%s: %s", text(tag).c_str(), text(msg).c_str());
        return 0;
    }

    static FakeJni::JInt w(std::shared_ptr<FakeJni::JString> tag, std::shared_ptr<FakeJni::JString> msg) {
        Log::warn("guest", "%s: %s", text(tag).c_str(), text(msg).c_str());
        return 0;
    }

    static FakeJni::JInt e(std::shared_ptr<FakeJni::JString> tag, std::shared_ptr<FakeJni::JString> msg) {
        Log::error("guest", "%s: %s", text(tag).c_str(), text(msg).c_str());
        return 0;
    }

    // The (String, String, Throwable) overloads are named w2/e2 in C++ so the
    // descriptor table can address them without an ambiguous member pointer;
    // the Java name stays "w"/"e".
    static FakeJni::JInt w2(std::shared_ptr<FakeJni::JString> tag, std::shared_ptr<FakeJni::JString> msg,
                            std::shared_ptr<FakeJni::JThrowable> throwable) {
        Log::warn("guest", "%s: %s", text(tag).c_str(), text(msg).c_str());
        return 0;
    }

    static FakeJni::JInt e2(std::shared_ptr<FakeJni::JString> tag, std::shared_ptr<FakeJni::JString> msg,
                            std::shared_ptr<FakeJni::JThrowable> throwable) {
        Log::error("guest", "%s: %s", text(tag).c_str(), text(msg).c_str());
        return 0;
    }

    static FakeJni::JInt wtf(std::shared_ptr<FakeJni::JString> tag, std::shared_ptr<FakeJni::JString> msg) {
        Log::error("guest", "%s: %s", text(tag).c_str(), text(msg).c_str());
        return 0;
    }

    static FakeJni::JInt println(FakeJni::JInt priority, std::shared_ptr<FakeJni::JString> msg) {
        if(verboseEnabled())
            Log::info("guest", "(%d) %s", (int) priority, text(msg).c_str());
        return 0;
    }

    // The guest uses this to decide whether a debug message is worth
    // formatting.  Reporting "not loggable" keeps the port log readable;
    // set MCPELAUNCHER_ANDROID_LOG=1 to get the verbose lines anyway.
    static FakeJni::JBoolean isLoggable(std::shared_ptr<FakeJni::JString> tag, std::shared_ptr<FakeJni::JString> level) {
        return verboseEnabled();
    }

    static std::shared_ptr<FakeJni::JString> getStackTraceString(std::shared_ptr<FakeJni::JThrowable> throwable) {
        return std::make_shared<FakeJni::JString>(std::string());
    }
};
