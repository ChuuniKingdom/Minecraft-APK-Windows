#pragma once

#include <fake-jni/fake-jni.h>
#include "java_types.h"
#include "android_stubs.h"
#include "../text_input_handler.h"
#include "../guest_abi.h"

class BuildVersion : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("android/os/Build$VERSION")

    static FakeJni::JInt SDK_INT;
    static std::shared_ptr<FakeJni::JString> RELEASE;
};

class PackageInfo : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("android/content/pm/PackageInfo")

    PackageInfo() {
        versionName = std::make_shared<FakeJni::JString>("TODO");
    }
    std::shared_ptr<FakeJni::JString> versionName;
};

class PackageManager : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("android/content/pm/PackageManager")

    std::shared_ptr<PackageInfo> getPackageInfo(std::shared_ptr<FakeJni::JString> packageName, FakeJni::JInt flags) {
        return std::make_shared<PackageInfo>(PackageInfo());
    }
};

class Context : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("android/content/Context")

    virtual std::shared_ptr<File> getFilesDir() = 0;

    virtual std::shared_ptr<File> getCacheDir() = 0;

    std::shared_ptr<ClassLoader> getClassLoader() {
        return ClassLoader::getInstance();
    }

    std::shared_ptr<Context> getApplicationContext() {
        return std::static_pointer_cast<Context>(shared_from_this());
    }

    std::shared_ptr<FakeJni::JString> getPackageName() {
        return std::make_shared<FakeJni::JString>("com.mojang.minecraftpe");
    }

    std::shared_ptr<PackageManager> getPackageManager() {
        return std::make_shared<PackageManager>(PackageManager());
    }

    static std::shared_ptr<FakeJni::JString> INPUT_METHOD_SERVICE;

    void startActivity(std::shared_ptr<Intent>) {}
};

class ContextWrapper : public Context {
public:
    DEFINE_CLASS_NAME("android/content/ContextWrapper", Context)
};

class Activity : public ContextWrapper {
public:
    DEFINE_CLASS_NAME("android/app/Activity", ContextWrapper)
};

class NativeActivity : public Activity {
public:
    DEFINE_CLASS_NAME("android/app/NativeActivity", Activity)
};

class JGameActivity : public NativeActivity {
public:
    class TextInputConnection* connection;
    DEFINE_CLASS_NAME("com/google/androidgamesdk/GameActivity", NativeActivity)
    virtual void finish();
    // LYRA 2026-12-02: this member used to live in MainActivity, but
    // JGameActivity::finish() (the GameActivity.finish entry the guest calls)
    // needs it, and MainActivity derives from JGameActivity -- so it is
    // declared in the base class.  Without the move the shared tree did not
    // compile ("use of undeclared identifier 'quitCallback'").
    std::function<void()> quitCallback;
    void setWindowFlags(FakeJni::JInt flags, FakeJni::JInt mask);
    void setImeEditorInfoFields(FakeJni::JInt inputType, FakeJni::JInt actionId, FakeJni::JInt imeOptions);
    std::shared_ptr<Insets> getWindowInsets(FakeJni::JInt) {
        return std::make_shared<Insets>();
    }
    std::shared_ptr<Insets> getWaterfallInsets() {
        return std::make_shared<Insets>();
    }
};

class NetworkMonitor : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/mojang/minecraftpe/NetworkMonitor")
};

class HardwareInfo : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/mojang/minecraftpe/HardwareInformation")

    static std::shared_ptr<FakeJni::JString> getAndroidVersion() {
#ifdef __APPLE__
        return std::make_shared<FakeJni::JString>("macOS");
#else
        return std::make_shared<FakeJni::JString>("13");
#endif
    }
    // The guest looks this one up as an instance method; C++ cannot overload
    // static/instance with the same signature, so the instance entry is
    // registered under this C++ name.
    std::shared_ptr<FakeJni::JString> getAndroidVersionInstance() {
        return getAndroidVersion();
    }

    std::shared_ptr<FakeJni::JString> getInstallerPackageName() {
        return std::make_shared<FakeJni::JString>("com.mojang.minecraftpe");
    }

    static std::shared_ptr<FakeJni::JString> getSoCName() {
        return std::make_shared<FakeJni::JString>("Unknown");
    }
    static std::shared_ptr<FakeJni::JString> getSerialNumber() {
        return std::make_shared<FakeJni::JString>("Unknown");
    }
    static FakeJni::JInt getPerformanceCoreCount() {
        return 4;
    }
    static FakeJni::JInt getNumCores() {
        return 8;
    }
    static FakeJni::JInt getNumClusters() {
        return 1;
    }
    static std::shared_ptr<FakeJni::JString> getDeviceModelName() {
        return std::make_shared<FakeJni::JString>("PC");
    }
    static std::shared_ptr<FakeJni::JString> getCPUType() {
        return std::make_shared<FakeJni::JString>("x86_64");
    }
    static std::shared_ptr<FakeJni::JString> getCPUName() {
        return std::make_shared<FakeJni::JString>("x86_64");
    }
    static std::shared_ptr<FakeJni::JString> getCPUFeatures() {
        return std::make_shared<FakeJni::JString>("");
    }
    static std::shared_ptr<FakeJni::JString> getBoard() {
        return std::make_shared<FakeJni::JString>("PC");
    }
    FakeJni::JInt getSignaturesHashCode() {
        return 0;
    }
    std::shared_ptr<FakeJni::JString> getSecureId() {
        return std::make_shared<FakeJni::JString>("");
    }
    FakeJni::JBoolean getIsRooted() {
        return false;
    }
};
#include <fstream>
class MainActivity : public JGameActivity {
private:
    bool ignoreNextHideKeyboard = false;
    FakeJni::JInt lastChar = 0;

public:
    unsigned char *(MCPE_CLIENT_GUEST_ABI *stbi_load_from_memory)(unsigned char const *buffer, int len, int *x, int *y, int *channels_in_file, int desired_channels);
    void (MCPE_CLIENT_GUEST_ABI *stbi_image_free)(void *retval_from_stbi_load);

    DEFINE_CLASS_NAME("com/mojang/minecraftpe/MainActivity", JGameActivity)

    std::string storageDirectory;
    // ARGENT-69 2026-12-04: the file the user chose in the file picker and
    // the file the platform holds as "the picked file".  The guest reaches
    // them through copyToPickedFile/copyFromPickedFile.
    std::string mPickedFile;
    std::string mPickedSource;
    TextInputHandler *textInput = nullptr;
    // quitCallback moved to JGameActivity (see the comment there).
    GameWindow *window;

    // LYRA 2026-12-02: the guest reads this instance field
    // (MainActivity.mBrazeManager, type Lcom/mojang/minecraftpe/BrazeManager;
    // - the field is public in the DEX).  The port did not register it, so the
    // lookup failed ("Unresolved symbol, Class=`com/mojang/minecraftpe/
    // MainActivity`, Field=`mBrazeManager`").  It is created eagerly so the
    // guest never gets a null manager it would have to null-check.
    std::shared_ptr<BrazeManager> mBrazeManager = std::make_shared<BrazeManager>();

    int getAndroidVersion() {
        return BuildVersion::SDK_INT;
    }

    int getScreenWidth() {
        int width, height;
        window->getWindowSize(width, height);
        return width;
    }

    int getScreenHeight() {
        int width, height;
        window->getWindowSize(width, height);
        return height;
    }

    int getDisplayWidth() {
        int width, height;
        window->getWindowSize(width, height);
        return width;
    }

    int getDisplayHeight() {
        int width, height;
        window->getWindowSize(width, height);
        return height;
    }

    void tick() {}

    FakeJni::JBoolean isNetworkEnabled(FakeJni::JBoolean wifi) {
        return true;
    }

    FakeJni::JBoolean isChromebook() {
        return true;
    }

    std::shared_ptr<FakeJni::JString> getLocale() {
        return std::make_shared<FakeJni::JString>("en");
    }

    std::shared_ptr<FakeJni::JString> getDeviceModel() {
#ifdef __APPLE__
        return std::make_shared<FakeJni::JString>("macOS");
#else
        return std::make_shared<FakeJni::JString>("Linux");
#endif
    }

    std::shared_ptr<File> getFilesDir() override {
        return std::make_shared<File>(storageDirectory);
    }

    std::shared_ptr<File> getCacheDir() override {
        return std::make_shared<File>(storageDirectory);
    }

    std::shared_ptr<FakeJni::JString> getExternalStoragePath() {
        return std::make_shared<FakeJni::JString>(storageDirectory);
    }

    std::shared_ptr<FakeJni::JString> getInternalStoragePath() {
        return getExternalStoragePath();
    }

    std::shared_ptr<FakeJni::JString> getLegacyExternalStoragePath(std::shared_ptr<FakeJni::JString> gameFolder) {
        return std::make_shared<FakeJni::JString>("");
    }

    FakeJni::JBoolean hasWriteExternalStoragePermission() {
        return true;
    }
    
    FakeJni::JBoolean hasReadMediaImagesPermission() {
        return true;
    }

    std::shared_ptr<HardwareInfo> getHardwareInfo() {
        return std::make_shared<HardwareInfo>();
    }

    FakeJni::JFloat getPixelsPerMillimeter();

    FakeJni::JInt getPlatformDpi();

    std::shared_ptr<FakeJni::JString> createUUID();

    std::shared_ptr<FakeJni::JByteArray> getFileDataBytes(std::shared_ptr<FakeJni::JString> path);

    std::shared_ptr<FakeJni::JArray<FakeJni::JString>> getIPAddresses() {
        return std::make_shared<FakeJni::JArray<FakeJni::JString>>();
    }

    void runNativeCallbackOnUiThread(FakeJni::JLong h) {
        auto method = getClass().getMethod("(J)V", "nativeRunNativeCallbackOnUiThread");
        FakeJni::LocalFrame frame;
        method->invoke(frame.getJniEnv(), this, h);
    }

    void requestIntegrityToken(std::shared_ptr<FakeJni::JString>);

    void launchUri(std::shared_ptr<FakeJni::JString>);
    void share(std::shared_ptr<FakeJni::JString>, std::shared_ptr<FakeJni::JString>, std::shared_ptr<FakeJni::JString>);
    void shareFile(std::shared_ptr<FakeJni::JString>, std::shared_ptr<FakeJni::JString>, std::shared_ptr<FakeJni::JString>);
    std::shared_ptr<FakeJni::JArray<FakeJni::JString>> getBroadcastAddresses() {
        return std::make_shared<FakeJni::JArray<FakeJni::JString>>();
    }

    void showKeyboard(std::shared_ptr<FakeJni::JString> text, FakeJni::JInt maxLen, FakeJni::JBoolean ignored,
                      FakeJni::JBoolean ignored2, FakeJni::JBoolean multiline) {
        ignoreNextHideKeyboard = false;
        if(textInput)
            textInput->enable(text->asStdString(), multiline);
    }

    void hideKeyboard() {
        if(ignoreNextHideKeyboard) {
            ignoreNextHideKeyboard = false;
            return;
        }
        if(textInput)
            textInput->disable();
    }
    FakeJni::JBoolean hasHardwareKeyboard() {
        return true;
    }
    void updateTextboxText(std::shared_ptr<FakeJni::JString> newText) {
        if(textInput)
            textInput->update(newText->asStdString());
        ignoreNextHideKeyboard = true;
    }

    void setTextBoxBackend(std::shared_ptr<FakeJni::JString> newText) {
        if(textInput)
            textInput->update(newText->asStdString());
    }

    FakeJni::JInt getCursorPosition() {
        ignoreNextHideKeyboard = false;
        if(textInput)
            return textInput->getCursorPosition();
        return -1;
    }

    std::shared_ptr<FakeJni::JString> getTextBoxBackend() {
        if(textInput)
            return std::make_shared<FakeJni::JString>(textInput->getText());
        return std::make_shared<FakeJni::JString>("");
    }

    FakeJni::JInt getKeyFromKeyCode(FakeJni::JInt keyCode, FakeJni::JInt metaState, FakeJni::JInt deviceId);

    void setCaretPosition(FakeJni::JInt pos);

    FakeJni::JLong calculateAvailableDiskFreeSpace(std::shared_ptr<FakeJni::JString> str) {
        return 1024LL * 1024LL * 1024LL * 1024LL;
    }

    FakeJni::JLong getUsableSpace(std::shared_ptr<FakeJni::JString> str) {
        return 1024LL * 1024LL * 1024LL * 1024LL;
    }

    FakeJni::JInt getCaretPosition();

    void lockCursor();

    void unlockCursor();

    FakeJni::JLong getUsedMemory();

    FakeJni::JLong getFreeMemory();

    FakeJni::JLong getTotalMemory();

    FakeJni::JLong getMemoryLimit();

    FakeJni::JLong getAvailableMemory();

    void pickImage(FakeJni::JLong callback);

    void setClipboard(std::shared_ptr<FakeJni::JString>);

    void initializeXboxLive(FakeJni::JLong xalinit, FakeJni::JLong xblinit);

    FakeJni::JLong initializeXboxLive2(FakeJni::JLong xalinit, FakeJni::JLong xblinit);

    FakeJni::JLong initializeLibHttpClient(FakeJni::JLong init);

    std::shared_ptr<FakeJni::JIntArray> getImageData(std::shared_ptr<FakeJni::JString> filename);

    void startPlayIntegrityCheck();

    void openFile();
    void saveFile(std::shared_ptr<FakeJni::JString>);

    void setLastChar(FakeJni::JInt sym);

    FakeJni::JLong getAllocatableBytes(std::shared_ptr<FakeJni::JString> path);
    FakeJni::JBoolean supportsSizeQuery(std::shared_ptr<FakeJni::JString> path);

    FakeJni::JInt checkLicense() {
        return 1;
    }

    // Startup-path no-ops: the guest calls these on the activity during load;
    // unresolved lookups return null and degrade into null-receiver chains.
    void vibrate(FakeJni::JInt) {}
    void setVolume(FakeJni::JFloat) {}
    void quit() {
        if (quitCallback) quitCallback();
    }
    void setKeepScreenOnFlag(FakeJni::JBoolean) {}
    void setIsPowerVR(FakeJni::JBoolean) {}
    void setMulticastReferenceCounting(FakeJni::JBoolean) {}
    void acquireMulticast() {}
    void releaseMulticast() {}
    void initializeMulticast() {}
    FakeJni::JBoolean isMulticastHeld() { return false; }
    void setFileDialogCallback(FakeJni::JLong) {}
    void setSecureStorageKey(std::shared_ptr<FakeJni::JString>, std::shared_ptr<FakeJni::JString>) {}
    std::shared_ptr<FakeJni::JString> getSecureStorageKey(std::shared_ptr<FakeJni::JString>) {
        return std::make_shared<FakeJni::JString>("");
    }
    void requestStoragePermission(FakeJni::JInt) {}
    void initiateUserInput(FakeJni::JInt) {}
    void openAndroidAppSettings() {}
    void buyGame() {}
    void displayDialog(FakeJni::JInt) {}
    void deviceIdCorrelationStart() {}
    // ARGENT-69 2026-12-04: the guest asks the host to move the file the
    // user picked on the PC (skin import).  The port does not interpret the
    // guest's Java code, so both directions have to be answered here:
    // "copyToPickedFile" hands a path to the platform as the picked file,
    // "copyFromPickedFile" writes the picked file out to a guest path.
    void copyToPickedFile(std::shared_ptr<FakeJni::JString> src);
    void copyFromPickedFile(std::shared_ptr<FakeJni::JString> dest);
    void updateLocalization(std::shared_ptr<FakeJni::JString>, std::shared_ptr<FakeJni::JString>) {}
    FakeJni::JBoolean supportsTTSLanguage(std::shared_ptr<FakeJni::JString>) { return false; }
    void startTextToSpeech(std::shared_ptr<FakeJni::JString>) {}
    void stopTextToSpeech() {}
    void setTTSLanguage(std::shared_ptr<FakeJni::JString>) {}
    FakeJni::JBoolean isTextToSpeechInProgress() { return false; }
    FakeJni::JBoolean isTTSInstalled() { return false; }
    FakeJni::JBoolean isTTSEnabled() { return false; }
    void setCachedDeviceId(std::shared_ptr<FakeJni::JString>) {}
    static void saveScreenshot(std::shared_ptr<FakeJni::JString>, FakeJni::JInt, FakeJni::JInt,
                               std::shared_ptr<FakeJni::JIntArray>) {}
    // LYRA 2026-12-02: the DEX declares postScreenshotToFacebook as an *instance*
    // method (saveScreenshot above is the static one).  It used to be a static C++
    // member registered with JMethodID::STATIC, so the guest's instance lookup
    // failed ("Unresolved symbol, Class=`com/mojang/minecraftpe/MainActivity`,
    // Method=`postScreenshotToFacebook`") and the call degenerated into a host C++
    // exception on the guest's game thread.  Made an instance member to match.
    void postScreenshotToFacebook(std::shared_ptr<FakeJni::JString>, FakeJni::JInt, FakeJni::JInt,
                                  std::shared_ptr<FakeJni::JIntArray>) {}
    std::shared_ptr<FakeJni::JString> getAccessToken() {
        return std::make_shared<FakeJni::JString>("");
    }
    std::shared_ptr<FakeJni::JString> getProfileName() {
        return std::make_shared<FakeJni::JString>("Player");
    }
    std::shared_ptr<FakeJni::JString> getProfileId() {
        return std::make_shared<FakeJni::JString>("");
    }
    std::shared_ptr<FakeJni::JString> getClientId() {
        return createUUID();
    }
    std::shared_ptr<FakeJni::JString> getLegacyDeviceID() {
        return std::make_shared<FakeJni::JString>("");
    }
    // §907: the guest's in-game TextBox reads the platform clipboard through
    // this JNI method - the only clipboard read reference in libminecraftpe.so
    // (no android.content.ClipboardManager use).  The old inline stub returned
    // "" and Ctrl+V paste in chat did nothing.  Implemented in main_activity.cpp.
    std::shared_ptr<FakeJni::JString> getClipboardText();
    std::shared_ptr<FakeJni::JString> getPlatformStringVar(FakeJni::JInt) {
        return std::make_shared<FakeJni::JString>("");
    }
    FakeJni::JInt getAPIVersion(std::shared_ptr<FakeJni::JString>) { return 0; }
    std::shared_ptr<FakeJni::JObject> getSystemService(std::shared_ptr<FakeJni::JString>) {
        return nullptr;
    }
    std::shared_ptr<Window> getWindow() {
        return std::make_shared<Window>();
    }
    std::shared_ptr<FakeJni::JArray<FakeJni::JString>> getUserInputString() {
        return std::make_shared<FakeJni::JArray<FakeJni::JString>>();
    }
    FakeJni::JInt getUserInputStatus() { return 0; }
    FakeJni::JLong getTotalSpace(std::shared_ptr<FakeJni::JString>) { return 1LL << 40; }
    FakeJni::JLong getDebugMemoryInfo(std::shared_ptr<FakeJni::JString>) { return 0; }
    FakeJni::JLong getTimeFromProcessStart() { return 0; }
    FakeJni::JLong getLowMemoryThreshold() { return 0; }
    FakeJni::JFloat getKeyboardHeight() { return 0; }
    FakeJni::JBoolean getIsRunningInBrowserStack() { return false; }
    FakeJni::JBoolean isTablet() { return false; }
    FakeJni::JBoolean hasBuyButtonWhenInvalidLicense() { return false; }
    std::shared_ptr<CrashManager> initializeCrashManager(std::shared_ptr<FakeJni::JString>,
                                                         std::shared_ptr<FakeJni::JString>) {
        return std::make_shared<CrashManager>();
    }
    std::shared_ptr<AppExitInfoHelper> initializeAppExitInfoHelper() {
        return std::make_shared<AppExitInfoHelper>();
    }
    std::shared_ptr<ThermalMonitor> getThermalMonitor() {
        return std::make_shared<ThermalMonitor>();
    }
    std::shared_ptr<BatteryMonitor> getBatteryMonitor() {
        return std::make_shared<BatteryMonitor>();
    }
};

class JellyBeanDeviceManager : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/mojang/minecraftpe/input/JellyBeanDeviceManager")
};

class PlayIntegrity : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/mojang/minecraftpe/PlayIntegrity")
};

class CharBuffer : public FakeJni::JObject {
public:
    std::shared_ptr<jnivm::String> data;
public:
    DEFINE_CLASS_NAME("java/nio/CharBuffer")
    std::shared_ptr<FakeJni::JString> toString();
    CharBuffer(std::shared_ptr<jnivm::String> data) : data(data) {}
};

class Charset : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("java/nio/charset/Charset")
    static std::shared_ptr<Charset> forName(std::shared_ptr<FakeJni::JString>);
    std::shared_ptr<CharBuffer> decode(std::shared_ptr<jnivm::ByteBuffer>);
};

class TextInputState : public FakeJni::JObject {
public:
    DEFINE_CLASS_NAME("com/google/androidgamesdk/gametextinput/State")
    TextInputState(std::shared_ptr<FakeJni::JString> text, FakeJni::JInt selectionStart_in, FakeJni::JInt selectionEnd_in,
                   FakeJni::JInt composingRegionStart_in, FakeJni::JInt composingRegionEnd_in);
    std::shared_ptr<FakeJni::JString> text;
    FakeJni::JInt selectionStart;
    FakeJni::JInt selectionEnd;
    FakeJni::JInt composingRegionStart;
    FakeJni::JInt composingRegionEnd;
};

class TextInputConnection : public FakeJni::JObject {
public:
    std::shared_ptr<TextInputState> state;
    TextInputHandler *textInput = nullptr;
    FakeJni::JInt inputType = 0;
    DEFINE_CLASS_NAME("com/google/androidgamesdk/gametextinput/InputConnection")
    void setState(std::shared_ptr<TextInputState>);
    void setSoftKeyboardActive(FakeJni::JBoolean, FakeJni::JInt);
    void restartInput();
};
