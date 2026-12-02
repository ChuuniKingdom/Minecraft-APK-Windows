#pragma once

// Stub Android/androidx/PlayFab classes that the guest Java code looks up
// during startup (GameActivity/AGSDK path, locale chain, window insets, input
// events). Each class maps to the exact Java class name the guest asks for;
// registering these turns "Unresolved symbol" misses (which return null and
// degrade into "CallMethod object is null" chains) into real no-op calls.

#include <fake-jni/fake-jni.h>
#include "locale.h"

class Activity;
class Context;

class Intent : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("android/content/Intent")
};

class IBinder : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("android/os/IBinder")
};

class View : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("android/view/View")
    std::shared_ptr<IBinder> getWindowToken() {
        return std::make_shared<IBinder>();
    }
};

class Window : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("android/view/Window")
    std::shared_ptr<View> getDecorView() {
        return std::make_shared<View>();
    }
};

class Insets : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("androidx/core/graphics/Insets")

    FakeJni::JInt left = 0;
    FakeJni::JInt right = 0;
    FakeJni::JInt top = 0;
    FakeJni::JInt bottom = 0;

    Insets() = default;
    Insets(FakeJni::JInt l, FakeJni::JInt t, FakeJni::JInt r, FakeJni::JInt b) : left(l), top(t), right(r), bottom(b) {}
};

class WindowInsetsCompatType : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("androidx/core/view/WindowInsetsCompat$Type")

    static FakeJni::JInt statusBars() { return 1; }
    static FakeJni::JInt navigationBars() { return 2; }
    static FakeJni::JInt captionBar() { return 4; }
    static FakeJni::JInt ime() { return 8; }
    static FakeJni::JInt systemBars() { return 16; }
    static FakeJni::JInt systemGestures() { return 32; }
    static FakeJni::JInt mandatorySystemGestures() { return 64; }
    static FakeJni::JInt tappableElement() { return 128; }
    static FakeJni::JInt displayCutout() { return 256; }
};

class LocaleList : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("android/os/LocaleList")

    FakeJni::JInt size() { return 1; }
    FakeJni::JBoolean isEmpty() { return false; }
    std::shared_ptr<Locale> get(FakeJni::JInt) { return Locale::getDefault(); }

    static std::shared_ptr<LocaleList> getDefault() {
        static std::shared_ptr<LocaleList> instance(new LocaleList);
        return instance;
    }
    static std::shared_ptr<LocaleList> getEmptyLocaleList() {
        static std::shared_ptr<LocaleList> instance(new LocaleList);
        return instance;
    }
};

class Configuration : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("android/content/res/Configuration")

    FakeJni::JInt colorMode = 0;
    FakeJni::JInt densityDpi = 160;
    FakeJni::JFloat fontScale = 1.0f;
    FakeJni::JInt hardKeyboardHidden = 0;
    FakeJni::JInt keyboard = 0;
    FakeJni::JInt keyboardHidden = 0;
    FakeJni::JInt mcc = 0;
    FakeJni::JInt mnc = 0;
    FakeJni::JInt navigation = 0;
    FakeJni::JInt navigationHidden = 0;
    FakeJni::JInt orientation = 1;
    FakeJni::JInt screenHeightDp = 480;
    FakeJni::JInt screenLayout = 0;
    FakeJni::JInt screenWidthDp = 720;
    FakeJni::JInt smallestScreenWidthDp = 720;
    FakeJni::JInt touchscreen = 1;
    FakeJni::JInt uiMode = 0;
    // API 31+ field: the port advertises SDK_INT 32, so the guest reads this
    // too (18 fields total on the Configuration field set).
    FakeJni::JInt fontWeightAdjustment = 0;

    Configuration() = default;

    std::shared_ptr<LocaleList> getLocales() {
        return LocaleList::getDefault();
    }
    void setLocales(std::shared_ptr<LocaleList>) {}
};

class MotionEvent : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("android/view/MotionEvent")

    FakeJni::JInt getAction() { return 0; }
    FakeJni::JInt getActionButton() { return 0; }
    FakeJni::JFloat getAxisValue(FakeJni::JInt, FakeJni::JInt) { return 0; }
    FakeJni::JInt getButtonState() { return 0; }
    FakeJni::JInt getClassification() { return 0; }
    FakeJni::JInt getDeviceId() { return 0; }
    FakeJni::JLong getDownTime() { return 0; }
    FakeJni::JInt getEdgeFlags() { return 0; }
    FakeJni::JLong getEventTime() { return 0; }
    FakeJni::JInt getFlags() { return 0; }
    FakeJni::JInt getHistorySize() { return 0; }
    FakeJni::JLong getHistoricalEventTime(FakeJni::JInt) { return 0; }
    FakeJni::JFloat getHistoricalAxisValue(FakeJni::JInt, FakeJni::JInt, FakeJni::JInt) { return 0; }
    FakeJni::JInt getMetaState() { return 0; }
    FakeJni::JInt getPointerCount() { return 0; }
    FakeJni::JInt getPointerId(FakeJni::JInt) { return 0; }
    FakeJni::JFloat getRawX(FakeJni::JInt) { return 0; }
    FakeJni::JFloat getRawY(FakeJni::JInt) { return 0; }
    FakeJni::JInt getSource() { return 0; }
    FakeJni::JInt getToolType(FakeJni::JInt) { return 0; }
    FakeJni::JFloat getXPrecision() { return 1; }
    FakeJni::JFloat getYPrecision() { return 1; }
};

class KeyEvent : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("android/view/KeyEvent")

    FakeJni::JInt getAction() { return 0; }
    FakeJni::JInt getDeviceId() { return 0; }
    FakeJni::JLong getDownTime() { return 0; }
    FakeJni::JLong getEventTime() { return 0; }
    FakeJni::JInt getFlags() { return 0; }
    FakeJni::JInt getKeyCode() { return 0; }
    FakeJni::JInt getMetaState() { return 0; }
    FakeJni::JInt getModifiers() { return 0; }
    FakeJni::JInt getRepeatCount() { return 0; }
    FakeJni::JInt getScanCode() { return 0; }
    FakeJni::JInt getSource() { return 0; }
    FakeJni::JInt getUnicodeChar() { return 0; }
};

class DateTimeHelper : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/mojang/minecraftpe/DateTimeHelper")

    static FakeJni::JBoolean Is24HourTimeFormat() { return false; }
};

class AchievementsClient : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/google/android/gms/games/AchievementsClient")
};

// LYRA 2026-12-02: java/lang/Exception.  A boot-classpath class (not in the
// APK's DEX), so the port has to provide it for the GMS Task API's
// getException()/onFailure() signatures to resolve.
class JavaException : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("java/lang/Exception")

    std::shared_ptr<FakeJni::JString> getMessage() {
        return std::make_shared<FakeJni::JString>("");
    }
};

// LYRA 2026-12-02: the GMS task API (classes.dex).
//
// The guest's Play Games sign-in path asks GamesSignInClient.isAuthenticated()
// for a com/google/android/gms/tasks/Task and then attaches listeners to it.
// The DEX declares:
//   Task.isComplete ()Z / isSuccessful ()Z / isCanceled ()Z
//   Task.getResult ()Ljava/lang/Object;
//   Task.getException ()Ljava/lang/Exception;
//   Task.addOnCompleteListener (L.../OnCompleteListener;)L.../Task;
//   Task.addOnSuccessListener  (L.../OnSuccessListener;)L.../Task;
//   Task.addOnFailureListener  (L.../OnFailureListener;)L.../Task;
//   Task.addOnCanceledListener (L.../OnCanceledListener;)L.../Task;
//   OnCompleteListener.onComplete (L.../Task;)V
//   OnSuccessListener.onSuccess (Ljava/lang/Object;)V
//   OnFailureListener.onFailure (Ljava/lang/Exception;)V
//   OnCanceledListener.onCanceled ()V
//
// Play Games is a Google service and does not exist on the Windows port, so
// the task never completes a real sign-in: the listener is stored nowhere and
// the guest keeps the "NOT authenticated" state it already handles (before
// this stub existed the guest got a *null* task and logged "GooglePlayGames
// Identity initial auth state: NOT authenticated").  The stub only has to
// satisfy the JNI contract - a valid object whose methods answer with the
// default value.
class Task;

class OnCompleteListener : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/google/android/gms/tasks/OnCompleteListener")
    void onComplete(std::shared_ptr<Task>) {}
};

class OnSuccessListener : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/google/android/gms/tasks/OnSuccessListener")
    void onSuccess(std::shared_ptr<FakeJni::JObject>) {}
};

class OnFailureListener : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/google/android/gms/tasks/OnFailureListener")
    void onFailure(std::shared_ptr<JavaException>) {}
};

class OnCanceledListener : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/google/android/gms/tasks/OnCanceledListener")
    void onCanceled() {}
};

class Task : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/google/android/gms/tasks/Task")

    FakeJni::JBoolean isComplete() { return true; }
    FakeJni::JBoolean isSuccessful() { return true; }
    FakeJni::JBoolean isCanceled() { return false; }
    std::shared_ptr<FakeJni::JObject> getResult() { return nullptr; }
    std::shared_ptr<JavaException> getException() { return nullptr; }

    // The listener is accepted and dropped: without a Google Play Games
    // backend there is no result to deliver.
    std::shared_ptr<Task> addOnCompleteListener(std::shared_ptr<OnCompleteListener>) {
        return std::make_shared<Task>();
    }
    std::shared_ptr<Task> addOnSuccessListener(std::shared_ptr<OnSuccessListener>) {
        return std::make_shared<Task>();
    }
    std::shared_ptr<Task> addOnFailureListener(std::shared_ptr<OnFailureListener>) {
        return std::make_shared<Task>();
    }
    std::shared_ptr<Task> addOnCanceledListener(std::shared_ptr<OnCanceledListener>) {
        return std::make_shared<Task>();
    }
};

// LYRA 2026-12-02: the GMS "native callback" helper (classes.dex).
//
//   NativeOnCompleteListener.createAndAddCallback (L.../Task;J)V   (static)
//   NativeOnCompleteListener.<init> (J)V
//   NativeOnCompleteListener.onComplete (L.../Task;)V
//   NativeOnCompleteListener.nativeOnComplete (JLjava/lang/Object;ZZ
//                                               Ljava/lang/String;)V  (native)
//
// The guest uses this to attach a *native* completion callback to a Task: the
// static helper creates the listener (which holds the guest's native handle
// in the field zza) and adds it to the task.  When the task completes, the
// listener calls the guest's own native method nativeOnComplete.
//
// The port has no Play Games backend, so the task never completes and the
// callback never fires - the guest stays in the "NOT authenticated" state it
// already handles.  What matters here is that the *contract* is complete:
// the guest's call must resolve instead of falling through to "Call Unknown
// Static Function" (which returned null and left the guest without a task).
class NativeOnCompleteListener : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/google/android/gms/tasks/NativeOnCompleteListener")

    FakeJni::JLong zza = 0;

    NativeOnCompleteListener() = default;
    explicit NativeOnCompleteListener(FakeJni::JLong handle) : zza(handle) {}

    void onComplete(std::shared_ptr<Task>) {}

    static void createAndAddCallback(std::shared_ptr<Task> task, FakeJni::JLong handle) {
        if (!task) {
            return;
        }
        // The GMS helper attaches the freshly created listener to the task.
        // The port's task never completes, so the listener is dropped.
        task->addOnCompleteListener(std::make_shared<OnCompleteListener>());
    }
};

// LYRA 2026-12-02: the guest asks PlayGames for a Play Games sign-in client
// (a *static* method).  The port had no such method, so the lookup failed
// ("Unresolved symbol, Class=`com/google/android/gms/games/PlayGames`,
// StaticMethod=`getGamesSignInClient`") and the call degenerated into "Call
// Unknown Static Function" (returns null).
// Play Games is a Google service and does not exist on the Windows port, so
// this stub only has to satisfy the JNI contract: return a valid object whose
// methods answer with the default value.
class GamesSignInClient : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/google/android/gms/games/GamesSignInClient")

    // The DEX declares this as an *instance* method returning a GMS Task.
    std::shared_ptr<Task> isAuthenticated() {
        return std::make_shared<Task>();
    }
};

class PlayGames : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/google/android/gms/games/PlayGames")

    static std::shared_ptr<AchievementsClient> getAchievementsClient(std::shared_ptr<Activity>) {
        return std::make_shared<AchievementsClient>();
    }

    static std::shared_ptr<GamesSignInClient> getGamesSignInClient(std::shared_ptr<Activity>) {
        return std::make_shared<GamesSignInClient>();
    }
};

class BrazeManager : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/mojang/minecraftpe/BrazeManager")

    void setBrazeID(std::shared_ptr<FakeJni::JString>) {}
    FakeJni::JBoolean isBrazeSDKDisabled() { return true; }
    void enableBrazeSDK() {}
    void disableBrazeSDK() {}
};

class AppExitInfoHelper : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/mojang/minecraftpe/AppExitInfoHelper")

    void readyForAppExitInfo() {}
};

class CrashManager : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/mojang/minecraftpe/CrashManager")

    // LYRA 2026-12-02: the guest's native code calls these three methods and the port
    // had none of them, so every call fell through to "Call Unknown Member Function"
    // and threw a host C++ exception (0x20474343) into the guest's game thread.
    // The DEX declares all three as *instance* methods.  The requirement is only
    // "must not throw" - the return values are unused by the guest, so an empty
    // string is enough (spec: AGENT-COMMS/messages/2026-12-02-NIMBUS-TO-LYRA-CRASHMANAGER-SPEC.md).
    std::shared_ptr<FakeJni::JString> getCrashUploadURI() {
        return std::make_shared<FakeJni::JString>("");
    }

    std::shared_ptr<FakeJni::JString> getExceptionUploadURI() {
        return std::make_shared<FakeJni::JString>("");
    }

    std::shared_ptr<FakeJni::JString> uploadCrashFile(std::shared_ptr<FakeJni::JString>,
                                                      std::shared_ptr<FakeJni::JString>,
                                                      std::shared_ptr<FakeJni::JString>) {
        return std::make_shared<FakeJni::JString>("");
    }
};

class ThermalMonitor : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/mojang/minecraftpe/ThermalMonitor")
};

class BatteryMonitor : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/mojang/minecraftpe/BatteryMonitor")
};

class AudioDeviceInfo : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("android/media/AudioDeviceInfo")
};

// com/microsoft/xboxlive/LocalStorage is compiled out under
// MCPELAUNCHER_NO_XBOXLIVE (offline build), but the guest still calls
// LocalStorage.getPath(Context) during startup - register a stub under the
// same Java class name so the lookup resolves instead of returning null.
#ifdef MCPELAUNCHER_NO_XBOXLIVE
class LocalStorageStub : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/microsoft/xboxlive/LocalStorage")

    static std::shared_ptr<FakeJni::JString> getPath(std::shared_ptr<Context> context);
};
#endif
