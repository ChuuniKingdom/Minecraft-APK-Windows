#pragma once

#include <fake-jni/fake-jni.h>
#include "main_activity.h"

// android/app/Application - the process-wide Application object.
//
// The port's real Context implementation is the MainActivity instance owned
// by JniSupport, so the Context contract (files/cache dirs etc.) is delegated
// to it via contextDelegate, which JniSupport::startGame sets.
class Application : public ContextWrapper {
public:
    DEFINE_CLASS_NAME("android/app/Application", ContextWrapper)

    static std::shared_ptr<Context> contextDelegate;

    static std::shared_ptr<Application> getInstance() {
        static std::shared_ptr<Application> instance(new Application);
        return instance;
    }

    std::shared_ptr<File> getFilesDir() override {
        return contextDelegate ? contextDelegate->getFilesDir() : nullptr;
    }
    std::shared_ptr<File> getCacheDir() override {
        return contextDelegate ? contextDelegate->getCacheDir() : nullptr;
    }
};

// android/app/ActivityThread.
//
// Right after JNI_OnLoad the guest calls
//     ActivityThread.currentActivityThread().getApplication()
// to obtain the application Context. Without these methods registered, the
// GetStaticMethodID/GetMethodID lookups MISS, the calls run on a null
// receiver ("[JNIVM]: CallMethod object is null") and the guest never
// acquires its Application - observed as the loading bar freezing at 39%.
class ActivityThread : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("android/app/ActivityThread")

    static std::shared_ptr<ActivityThread> currentActivityThread() {
        static std::shared_ptr<ActivityThread> instance(new ActivityThread);
        return instance;
    }
    static std::shared_ptr<Application> currentApplication() {
        return Application::getInstance();
    }
    std::shared_ptr<Application> getApplication() {
        return Application::getInstance();
    }
    std::shared_ptr<Context> getSystemContext() {
        return Application::contextDelegate;
    }
};

// com/google/androidgamesdk/Config — GameActivity does `new Config()` during
// onCreate and then hands the object to native code as an
// android/content/res/Configuration (the AGS SDK reuses it that way). The
// port therefore derives it from Configuration so that instance-method
// receivers unpack with dynamic_cast<Configuration*> instead of throwing
// "Invalid Reference, Unexpected Type" (observed as
// "[GameActivity] Exception while running getLocales" followed by null
// LocaleList receiver calls). The Configuration field set is inherited.
class AgsdkConfig : public Configuration {
public:
    DEFINE_CLASS_NAME("com/google/androidgamesdk/Config", Configuration)
};
