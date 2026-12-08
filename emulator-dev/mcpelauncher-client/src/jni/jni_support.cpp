#include <log.h>
#include <mcpelauncher/path_helper.h>
#include <mcpelauncher/linker.h>
#include "jni_support.h"
#ifndef MCPELAUNCHER_NO_XBOXLIVE
#include "xbox_live.h"
#endif
#include "fmod.h"
#include "lib_http_client.h"
#include "lib_http_client_websocket.h"
#include "cert_manager.h"
#include "asset_manager.h"
#include "playfab.h"
#include "package_source.h"
#ifndef MCPELAUNCHER_NO_XBOXLIVE
#include "../xbox_live_helper.h"
#endif
#include "http_stub.h"
#ifdef HAVE_PULSEAUDIO
#include "pulseaudio.h"
#endif
#ifdef HAVE_SDL3AUDIO
#include "sdl3audio.h"
#endif
#include "accounts.h"
#include "activity_thread.h"
#include "android_stubs.h"
#ifndef NO_OPENSSL
#include "ecdsa.h"
#endif
#include "webview.h"
#include "jbase64.h"
#include "arrays.h"
#include "locale.h"
#include "signature.h"
#include "jkeyfactory.h"
#include "uuid.h"
#ifndef NO_OPENSSL
#include "shahasher.h"
#endif
#include "securerandom.h"
#include "android_log.h"
#include "xal_stubs.h"
#include "../settings.h"
#include "../main.h"
#include "../utf8_path.h"
#include <thread>
#include <iostream>
#include <fstream>
#include <sys/stat.h>
#include <regex>
#include <sstream>
#if !defined(_GLIBCXX_RELEASE) || _GLIBCXX_RELEASE > 8
#include <filesystem>
#endif
#include "fake_looper.h"
// ARGENT 2026-12-03 (issue #9): the guest's function pointers have to carry
// the guest calling convention. The macro is a no-op off Windows, where the
// host and the guest share the same convention.
#include "../guest_abi.h"

std::shared_ptr<Context> Application::contextDelegate;

#ifdef MCPELAUNCHER_NO_XBOXLIVE
std::shared_ptr<FakeJni::JString> LocalStorageStub::getPath(std::shared_ptr<Context> context) {
    if (context) {
        auto dir = context->getFilesDir();
        if (dir)
            return dir->getPath();
    }
    return std::make_shared<FakeJni::JString>("");
}
#endif

void JniSupport::registerJniClasses() {
    vm.registerClass<File>();
    vm.registerClass<ClassLoader>();
    vm.registerClass<Locale>();
    vm.registerClass<UUID>();

    vm.registerClass<BuildVersion>();
    vm.registerClass<PackageInfo>();
    vm.registerClass<PackageManager>();
    vm.registerClass<Context>();
    vm.registerClass<ContextWrapper>();
    vm.registerClass<HardwareInfo>();
    vm.registerClass<Activity>();
    vm.registerClass<NativeActivity>();
    vm.registerClass<Application>();
    vm.registerClass<ActivityThread>();
    vm.registerClass<AgsdkConfig>();
    vm.registerClass<HashMap>();
    vm.registerClass<NetworkMonitor>();
    vm.registerClass<NetworkObserver>();
    vm.registerClass<Intent>();
    vm.registerClass<IBinder>();
    vm.registerClass<View>();
    vm.registerClass<Window>();
    vm.registerClass<Insets>();
    vm.registerClass<WindowInsetsCompatType>();
    vm.registerClass<LocaleList>();
    vm.registerClass<Configuration>();
    vm.registerClass<MotionEvent>();
    vm.registerClass<KeyEvent>();
    vm.registerClass<DateTimeHelper>();
    vm.registerClass<AchievementsClient>();
    // LYRA 2026-12-02: PlayGames.getGamesSignInClient() returns one of these.
    vm.registerClass<GamesSignInClient>();
    // LYRA 2026-12-02: the GMS task API (classes.dex).
    vm.registerClass<Task>();
    vm.registerClass<OnCompleteListener>();
    vm.registerClass<OnSuccessListener>();
    vm.registerClass<OnFailureListener>();
    vm.registerClass<OnCanceledListener>();
    vm.registerClass<NativeOnCompleteListener>();
    vm.registerClass<JavaException>();
    vm.registerClass<PlayGames>();
    vm.registerClass<HttpResponseMultiplayer>();
    vm.registerClass<BrazeManager>();
    vm.registerClass<AppExitInfoHelper>();
    vm.registerClass<CrashManager>();
    vm.registerClass<ThermalMonitor>();
    vm.registerClass<BatteryMonitor>();
    vm.registerClass<AudioDeviceInfo>();
#ifdef MCPELAUNCHER_NO_XBOXLIVE
    vm.registerClass<LocalStorageStub>();
#endif
    vm.registerClass<MainActivity>();
    // android/util/Log - see android_log.h
    vm.registerClass<AndroidLog>();
    vm.registerClass<AccountManager>();
    vm.registerClass<Account>();

    vm.registerClass<StoreListener>();
    vm.registerClass<NativeStoreListener>();
    vm.registerClass<Store>();
    vm.registerClass<StoreFactory>();
    vm.registerClass<ExtraLicenseResponseData>();

#ifndef MCPELAUNCHER_NO_XBOXLIVE
    vm.registerClass<XboxInterop>();
    vm.registerClass<XboxLocalStorage>();
#endif
#ifndef NO_OPENSSL
    vm.registerClass<Ecdsa>();
    vm.registerClass<EcdsaPublicKey>();
#endif
    vm.registerClass<HttpClientRequest>();
    vm.registerClass<HttpClientResponse>();
    vm.registerClass<HttpClientWebSocket>();

    vm.registerClass<InputStream>();
    vm.registerClass<ByteArrayInputStream>();
    vm.registerClass<Certificate>();
    vm.registerClass<X509Certificate>();
    vm.registerClass<CertificateFactory>();
    vm.registerClass<TrustManager>();
    vm.registerClass<X509TrustManager>();
    vm.registerClass<TrustManagerFactory>();
    vm.registerClass<StrictHostnameVerifier>();

    vm.registerClass<PackageSource>();
    vm.registerClass<PackageSourceListener>();
    vm.registerClass<NativePackageSourceListener>();
    vm.registerClass<PackageSourceFactory>();

    vm.registerClass<Header>();
    vm.registerClass<HTTPResponse>();
    vm.registerClass<HTTPRequest>();

#ifndef NO_OPENSSL
    vm.registerClass<ShaHasher>();
#endif
    vm.registerClass<SecureRandom>();
    // Minecraft 1.16.20-210
    vm.registerClass<WebView>();
    // Minecraft 1.16.220+
    vm.registerClass<BrowserLaunchActivity>();
    // XAL Java surface - see xal_stubs.h (guest XAL init chain requires these)
    vm.registerClass<XalInitTelemetry>();
    vm.registerClass<XalDeviceInfo>();
    vm.registerClass<XalPresenceManager>();
    vm.registerClass<XalLogger>();
    vm.registerClass<XalLogEntry>();
    vm.registerClass<XalLoggerLogLevel>();

    vm.registerClass<JBase64>();
    vm.registerClass<Arrays>();
    vm.registerClass<Signature>();
    vm.registerClass<PublicKey>();
    vm.registerClass<KeySpec>();
    vm.registerClass<X509EncodedKeySpec>();
    vm.registerClass<KeyFactory>();
    vm.registerClass<Product>();
    vm.registerClass<Purchase>();
    vm.registerClass<NotificationListenerService>();

    vm.registerClass<PlayIntegrity>();

    vm.registerClass<FMOD>();
    vm.registerClass<AssetManager>();

    vm.registerClass<EventTracerHelperMultiplayer>();

#if defined(HAVE_PULSEAUDIO) || defined(HAVE_SDL3AUDIO)
    vm.registerClass<AudioDevice>();
#endif
    vm.registerClass<AndroidJniHelperMultiplayer>();

    vm.registerClass<TextInputState>();
    vm.registerClass<TextInputConnection>();
    vm.registerClass<Charset>();
    vm.registerClass<CharBuffer>();
    vm.registerClass<JGameActivity>();
}

void JniSupport::registerMinecraftNatives(void* (*symResolver)(const char*)) {
    // The guest (Minecraft PE 1.26.62.1) no longer exports these MainActivity
    // natives: libminecraftpe.so has no nativeRegisterThis,
    // nativeInitializeWithApplicationContext, nativeUnregisterThis,
    // nativeCaretPosition, nativeInitializeXboxLive,
    // nativeinitializeLibHttpClient or nativeInitializeLibHttpClient symbol,
    // and the APK's DEX does not declare them either (checked with the dex
    // class parser).  They were left over from an older release and only
    // produced a "Missing native symbol" error on every start.
    registerNatives(MainActivity::getDescriptor(), {{"nativeWaitCrashManagementSetupComplete", "()V"}, {"nativeShutdown", "()V"}, {"nativeStopThis", "()V"}, {"nativeOnDestroy", "()V"}, {"nativeResize", "(II)V"}, {"nativeSetTextboxText", "(Ljava/lang/String;II)V"}, {"nativeBackPressed", "()V"}, {"nativeReturnKeyPressed", "()V"}, {"nativeOnPickImageSuccess", "(JLjava/lang/String;)V"}, {"nativeOnPickImageCanceled", "(J)V"}, {"nativeOnPickFileSuccess", "(Ljava/lang/String;)V"}, {"nativeOnPickFileCanceled", "()V"}, {"nativeProcessIntentUriQuery", "(Ljava/lang/String;Ljava/lang/String;)V"}, {"nativeSetIntegrityToken", "(Ljava/lang/String;)V"}, {"nativeSetIntegrityTokenErrorMessage", "(Ljava/lang/String;)V"}, {"nativeRunNativeCallbackOnUiThread", "(J)V"}}, symResolver);
    registerNatives(NetworkMonitor::getDescriptor(), {{"nativeUpdateNetworkStatus", "(ZZZ)V"}}, symResolver);
    // The DEX declares all ten StoreListener callbacks twice: a public shape
    // that the guest's native code calls, and a native shape that also takes
    // the listener's native pointer.  libminecraftpe.so exports all ten
    // Java_com_mojang_minecraftpe_store_NativeStoreListener_* symbols, so the
    // native shapes are registered here against the guest and the public
    // shapes are implemented by the port (see jni_descriptors.cpp).
    registerNatives(NativeStoreListener::getDescriptor(), {
                                                              {"onStoreInitialized", "(JZ)V"},
                                                              {"onPurchaseCanceled", "(JLjava/lang/String;)V"},
                                                              {"onPurchaseFailed", "(JLjava/lang/String;)V"},
                                                              {"onPurchasePending", "(JLjava/lang/String;)V"},
                                                              {"onPurchasePlatformStoreFailed", "(JLjava/lang/String;Ljava/lang/String;)V"},
                                                              {"onPurchaseSuccessful", "(JLjava/lang/String;Ljava/lang/String;Ljava/lang/String;)V"},
                                                              {"onQueryProductsFail", "(J)V"},
                                                              {"onQueryProductsSuccess", "(J[Lcom/mojang/minecraftpe/store/Product;)V"},
                                                              {"onQueryPurchasesFail", "(J)V"},
                                                              {"onQueryPurchasesSuccess", "(J[Lcom/mojang/minecraftpe/store/Purchase;)V"},
                                                          },
                    symResolver);
    registerNatives(JellyBeanDeviceManager::getDescriptor(), {{"onInputDeviceAddedNative", "(I)V"}, {"onInputDeviceRemovedNative", "(I)V"}}, symResolver);
    // The descriptor below is the one the guest's own DEX declares for
    // com/xbox/httpclient/HttpClientRequest.OnRequestFailed
    // (JLjava/lang/String;Ljava/lang/String;Ljava/lang/String;Z)V.  The old
    // two-string variant is gone: it was never in the guest and invoking the
    // native implementation with it would pass garbage to it.
    registerNatives(HttpClientRequest::getDescriptor(), {{"OnRequestCompleted", "(JLcom/xbox/httpclient/HttpClientResponse;)V"}, {"OnRequestFailed", "(JLjava/lang/String;Ljava/lang/String;Ljava/lang/String;Z)V"}}, symResolver);
    registerNatives(HttpClientWebSocket::getDescriptor(), {{"onMessage", "(Ljava/lang/String;)V"}, {"onBinaryMessage", "(Ljava/nio/ByteBuffer;)V"}, {"onOpen", "()V"}, {"onClose", "(I)V"}, {"onFailure", "()V"}}, symResolver);
    // The guest .so only exports the BrowserLaunchActivity_* variants of the
    // XAL browser natives (verified with llvm-nm on libminecraftpe.so); the
    // WebView class' urlOperationSucceeded is implemented by the same native.
    // Binding WebView's entry to the WebView_* name made RegisterNatives fail
    // with "Missing native symbol" and the sign-in result could never be
    // handed back to the guest.
    //
    // The signatures are the ones classes3.dex declares for
    // Lcom/microsoft/xal/browser/BrowserLaunchActivity; (all of them are
    // "native static public"):
    //   urlOperationSucceeded (JLjava/lang/String;ZLjava/lang/String;)V
    //   urlOperationCanceled  (JZLjava/lang/String;)V
    //   urlOperationFailed    (JZLjava/lang/String;)V
    //   checkIsLoaded         ()V
    // checkIsLoaded was registered as "()Z" before; the DEX says "()V" and the
    // exported implementation returns nothing (it only writes a trace line).
    registerNatives(WebView::getDescriptor(), {
                                                  {"urlOperationSucceeded", "(JLjava/lang/String;ZLjava/lang/String;)V",
                                                   "Java_com_microsoft_xal_browser_BrowserLaunchActivity_urlOperationSucceeded"},
                                                  {"urlOperationCanceled", "(JZLjava/lang/String;)V",
                                                   "Java_com_microsoft_xal_browser_BrowserLaunchActivity_urlOperationCanceled"},
                                              },
                    symResolver);
    registerNatives(BrowserLaunchActivity::getDescriptor(), {
                                                                {"urlOperationSucceeded", "(JLjava/lang/String;ZLjava/lang/String;)V"},
                                                                {"urlOperationCanceled", "(JZLjava/lang/String;)V"},
                                                                {"urlOperationFailed", "(JZLjava/lang/String;)V"},
                                                                {"checkIsLoaded", "()V"},
                                                            },
                    symResolver);
    registerNatives(NativeInputStream::getDescriptor(), {
                                                            {"nativeRead", "(JJ[BJJ)I"},
                                                        },
                    symResolver);
    registerNatives(NativeOutputStream::getDescriptor(), {
                                                             {"nativeWrite", "(J[BII)V"},
                                                         },
                    symResolver);
    registerNatives(NetworkObserver::getDescriptor(), {
                                                          {"Log", "(Ljava/lang/String;)V"},
                                                      },
                    symResolver);
    // NOTE (issue #30): do NOT register PlayIntegrity::nativePlayIntegrityComplete.
    // The guest APK 1.26.62.1 does not declare it: none of classes.dex..classes6.dex
    // contains the string "nativePlayIntegrityComplete", the DEX class
    // Lcom/mojang/minecraftpe/PlayIntegrity; declares only the Java-level
    // requestIntegrityToken(Context,String)Task (no native method), and no guest
    // .so exports a *PlayIntegrity* symbol (checked with llvm-objdump -T on every
    // .so under android-root/game/lib).  Registering it only produced a
    // "Missing native symbol: Java_com_mojang_minecraftpe_PlayIntegrity_nativePlayIntegrityComplete"
    // error on every start and bound nothing.  The real Play Integrity callbacks
    // the guest supports are MainActivity::nativeSetIntegrityToken and
    // MainActivity::nativeSetIntegrityTokenErrorMessage (registered above); the
    // latter is the documented "check unavailable" path used when the port cannot
    // produce an attested token.
}

JniSupport::JniSupport() : textInput([this](std::string const& str) { return onSetTextboxText(str); }, [this](int pos) { return onCaretPosition(pos); })
#if defined(__APPLE__) && defined(__aarch64__)
                           ,
                           vm([](Baron::Jvm* jvm) {
                               auto lib = linker::dlopen(PathHelper::findDataFile("lib/" + std::string(PathHelper::getAbiDir()) + "/libjnivmsupport.so").c_str(), 0);
                               if(lib == nullptr) {
                                   Log::error("LAUNCHER", "Failed to load arm64 variadic compat libjnivmsupport.so Original Error: %s", linker::dlerror());
                                   return;
                               }
                               void** GetJMethodIDSignature = (void**)linker::dlsym(lib, "GetJMethodIDSignature");
                               if(GetJMethodIDSignature == nullptr) {
                                   Log::error("LAUNCHER", "Failed to get GetJMethodIDSignature Original Error: %s", linker::dlerror());
                                   return;
                               }
                               *GetJMethodIDSignature = (void*)jnivm::GetJMethodIDSignature;
                               // ARGENT 2026-12-03 (issue #9): the pointer comes
                               // out of the guest, so it has to carry the
                               // guest calling convention. The argument is a
                               // reference (a pointer), so under SysV it has to
                               // arrive in RDI rather than RCX, and the guest
                               // may clobber xmm6-xmm15 without the host
                               // knowing. Both are fixed by the ABI type.
                               void (*MCPE_CLIENT_GUEST_ABI PatchJNINativeInterface)(JNINativeInterface& interface) = (void (*MCPE_CLIENT_GUEST_ABI)(JNINativeInterface& interface))linker::dlsym(lib, "PatchJNINativeInterface");
                               if(PatchJNINativeInterface == nullptr) {
                                   Log::error("LAUNCHER", "Failed to get PatchJNINativeInterface Original Error: %s", linker::dlerror());
                                   return;
                               }
                               jvm->AddHook([PatchJNINativeInterface](JNINativeInterface& in) {
                                   PatchJNINativeInterface(in);
                               });
                           })
#endif
{
    registerJniClasses();
}

void JniSupport::registerNatives(std::shared_ptr<FakeJni::JClass const> clazz,
                                 std::vector<JniSupport::NativeEntry> entries, void* (*symResolver)(const char*)) {
    FakeJni::LocalFrame frame(vm);

    std::string cppClassName = clazz->getName();
    std::replace(cppClassName.begin(), cppClassName.end(), '/', '_');

    std::vector<JNINativeMethod> javaEntries;
    for(auto const& ent : entries) {
        // 2026-12-02: the guest's WebView class is a thin Java wrapper around
        // BrowserLaunchActivity's natives, so "Java_com_microsoft_xal_browser_
        // WebView_urlOperationSucceeded" does not exist in the guest .so.  The
        // NativeEntry can name the concrete guest symbol explicitly.  The
        // default name is still tried first, so a guest that exports it keeps
        // working; the override is only the fallback.
        auto defaultSymName = std::string("Java_") + cppClassName + "_" + ent.name;
        auto cppSym = symResolver(defaultSymName.c_str());
        if(cppSym == nullptr && ent.symbol) {
            cppSym = symResolver(ent.symbol);
        }
        if(cppSym == nullptr) {
            Log::error("JniSupport", "Missing native symbol: %s%s%s", defaultSymName.c_str(),
                        ent.symbol ? " / " : "", ent.symbol ? ent.symbol : "");
            continue;
        }

        javaEntries.push_back({(char*)ent.name, (char*)ent.sig, cppSym});
    }

    auto jClazz = frame.getJniEnv().createLocalReference(std::const_pointer_cast<FakeJni::JClass>(clazz));
    if(frame.getJniEnv().RegisterNatives((jclass)jClazz, javaEntries.data(), javaEntries.size()) != JNI_OK)
        throw std::runtime_error("RegisterNatives failed");
}

void JniSupport::startGame(ANativeActivity_createFunc* activityOnCreate, void* game,
                           void* stbiLoadFromMemory, void* stbiImageFree) {
    FakeJni::LocalFrame frame(vm);

    vm.attachLibrary("libfmod.so", "", {linker::dlopen, linker::dlsym, linker::dlclose_unlocked});
    vm.attachLibrary("libminecraftpe.so", "", {linker::dlopen, linker::dlsym, linker::dlclose_unlocked});
    vm.attachLibrary("libPlayFabMultiplayer.so", "", {linker::dlopen, linker::dlsym, linker::dlclose_unlocked});

    activity = std::make_shared<MainActivity>();
    activityRef = vm.createGlobalReference(activity);
    Application::contextDelegate = activity;

    activity->textInput = &textInput;
    activity->quitCallback = [this]() { requestExitGame(); };
    // LYRA 2026-12-01: give the guest the Android path of its data
    // directory, not the host path. The guest walks the storage directory's
    // ancestors to create the tree below it, and the redirect for relative
    // paths would mangle a Windows path into the assets directory.
    activity->storageDirectory = PathHelper::getGuestDataDirectory();
    activity->stbi_load_from_memory = (decltype(activity->stbi_load_from_memory))stbiLoadFromMemory;
    activity->stbi_image_free = (decltype(activity->stbi_image_free))stbiImageFree;

    assetManager = std::make_shared<FakeAssetManager>(PathHelper::getGameDir() + "assets");
    assetManager->clazz = vm.findClass("android/content/res/AssetManager");

#ifndef MCPELAUNCHER_NO_XBOXLIVE
    XboxLiveHelper::getInstance().setJvm(&vm);
#endif

    isGameActivity = (activityOnCreate == nullptr);

    jobject textInputConnection = nullptr;

    if(activityOnCreate != nullptr) {
        nativeActivity.callbacks = &nativeActivityCallbacks;
        nativeActivity.vm = (JavaVM*)&vm;
        nativeActivity.assetManager = (AAssetManager*)assetManager.get();
        nativeActivity.env = (JNIEnv*)&frame.getJniEnv();
        nativeActivity.internalDataPath = "/internal";
        nativeActivity.externalDataPath = "/external";
        nativeActivity.clazz = activityRef;
        nativeActivity.sdkVersion = activity->getAndroidVersion();

        Log::trace("JniSupport", "Invoking nativeRegisterThis\n");
        auto registerThis = activity->getClass().getMethod("()V", "nativeRegisterThis");
        if(registerThis)
            registerThis->invoke(frame.getJniEnv(), activity.get());

        Log::trace("JniSupport", "Invoking ANativeActivity_onCreate\n");
        activityOnCreate(&nativeActivity, nullptr, 0);

        Log::trace("JniSupport", "Invoking start activity callbacks\n");
        nativeActivityCallbacks.onInputQueueCreated(&nativeActivity, inputQueue);
        nativeActivityCallbacks.onStart(&nativeActivity);
        nativeActivityCallbacks.onNativeWindowCreated(&nativeActivity, window);
        // nativeActivityCallbacks.onResume(&nativeActivity);
    } else {
        auto GameActivity_register = (int (ANDROID_GUEST_ABI *)(JNIEnv *env))linker::dlsym(game, "GameActivity_register");
        if(GameActivity_register)
            GameActivity_register(&frame.getJniEnv());
        
        auto c = frame.getJniEnv().FindClass("com/google/androidgamesdk/Config");
        auto ctr = frame.getJniEnv().GetMethodID(c, "<init>", "()V");
        auto initNative = (jlong(ANDROID_GUEST_ABI *)(
    JNIEnv *env, jobject javaGameActivity, jstring internalDataDir,
    jstring obbDir, jstring externalDataDir, jobject jAssetMgr,
    jbyteArray savedState, jobject javaConfig))linker::dlsym(game, "Java_com_google_androidgamesdk_GameActivity_initializeNativeCode");
        gameActivity = (GameActivity *) initNative(&frame.getJniEnv(), (jobject)(jnivm::Object*)activity.get(), frame.getJniEnv().NewStringUTF("/internal"), frame.getJniEnv().NewStringUTF("/obb"), frame.getJniEnv().NewStringUTF("/external"), (jobject)(jnivm::Object*)assetManager.get(), frame.getJniEnv().NewByteArray(0), frame.getJniEnv().NewObject(c, ctr));
        gameActivityCallbacks = gameActivity->callbacks;

        auto gc = vm.findClass("com/google/androidgamesdk/GameActivity");
        auto ic = vm.findClass("com/google/androidgamesdk/gametextinput/InputConnection");
        ctr = frame.getJniEnv().GetMethodID((jclass)(jnivm::Object*)ic.get(), "<init>", "()V");
        auto connection = gc->getMethod("(JLcom/google/androidgamesdk/gametextinput/InputConnection;)V", "setInputConnectionNative");
        textInputConnection = frame.getJniEnv().NewObject((jclass)(jnivm::Object*)ic.get(), ctr);
        connection->invoke(frame.getJniEnv(), activity.get(), (jlong)gameActivity, textInputConnection);
        Log::trace("JniSupport", "Invoking start activity callbacks\n");
        gameActivityCallbacks->onStart(gameActivity);
        gameActivityCallbacks->onNativeWindowCreated(gameActivity, window);
    }

    std::shared_ptr<NetworkMonitor> network;
    network = std::make_shared<NetworkMonitor>();
    auto updateNetworkStatus = network->getClass().getMethod("(ZZZ)V", "nativeUpdateNetworkStatus");
    if(updateNetworkStatus)
        updateNetworkStatus->invoke(frame.getJniEnv(), network.get(), true, true, true);

    if(!options.importFilePath.empty()) {
        importFile(options.importFilePath);
    }
    if(!options.sendUri.empty()) {
        sendUri(options.sendUri);
    }
    if(options.useStdinImport) {
        std::thread([=]() {
            for(std::string line; std::getline(std::cin, line);) {
                struct stat buffer;
                if(line.rfind("minecraft://", 0) == 0) {
                    sendUri(line);
                } else if((stat(line.c_str(), &buffer) == 0)) {
                    importFile(line);
                }
            }
        }).detach();
    }
    if(textInputConnection && FakeLooper::currentLooper != nullptr) {
        auto con = (TextInputConnection*)(jnivm::Object*)textInputConnection;
        con->textInput = &textInput;
        activity->connection = con;
        auto gc = vm.findClass("com/google/androidgamesdk/GameActivity");
        auto onTextInputEventNative = gc->getMethod("(JLcom/google/androidgamesdk/gametextinput/State;)V", "onTextInputEventNative");
        useGameActivityTextInput = onTextInputEventNative;
        while(true) {
            int outFd;
            int outEvents;
            void *outData;
            // run all pending callbacks
            while(FakeLooper::currentLooper->pollAll(0, &outFd, &outEvents, &outData) == ALOOPER_POLL_CALLBACK);
            auto state = con->state;
            if (state && (*state->text != textInput.getText() || state->selectionEnd != textInput.getCursorPosition() || state->selectionStart != textInput.getCopyPosition())) {
                *state->text = textInput.getText();
                state->selectionEnd = textInput.getCursorPosition();
                state->selectionStart = textInput.getCopyPosition();
                onTextInputEventNative->invoke(frame.getJniEnv(), activity.get(), (jlong)gameActivity, (jobject)(jnivm::Object*)state.get());
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(textInput.isEnabled() ? 10 : 100));
        }
    }
}

static std::string urlDecode(const std::string& encoded) {
    std::ostringstream decoded;
    for(size_t i = 0; i < encoded.length(); ++i) {
        if(encoded.at(i) == '%' && i + 2 < encoded.length()) {
            std::istringstream in(encoded.substr(i + 1, 2));
            short c;
            in >> std::hex >> c;
            decoded << (char&)c;
            i += 2;
        } else {
            decoded << encoded.at(i);
        }
    }
    return decoded.str();
}

void JniSupport::sendUri(std::string uri) {
    if(uri.find("minecraft://") != std::string::npos) {
        FakeJni::LocalFrame frame(vm);

        std::string host = "";
        std::string query = "";

        std::regex host_regex(R"(minecraft?:\/\/([^\/?#:]+))");
        std::smatch host_match;
        if(std::regex_search(uri, host_match, host_regex)) {
            host = host_match[1].str();
        }

        std::regex query_regex(R"(\?([^#]+))");
        std::smatch query_match;
        if(std::regex_search(uri, query_match, query_regex)) {
            // This is lossy, but the native code has this interface without proper escaping support
            query = urlDecode(query_match[1].str());
        }

        auto urlLaunch = activity->getClass().getMethod("(Ljava/lang/String;Ljava/lang/String;)V", "nativeProcessIntentUriQuery");
        urlLaunch->invoke(frame.getJniEnv(), activity.get(), std::make_shared<FakeJni::JString>(host.c_str()), std::make_shared<FakeJni::JString>(query.c_str()));  // The game expects it to be parsed using the java getHost() and getQuery() methods
    } else {
        Log::warn("JniSupport", "Not sending URI %s, not a valid Minecraft URI", uri.c_str());
    }
}

void JniSupport::importFile(std::string path) {
#if !defined(_GLIBCXX_RELEASE) || _GLIBCXX_RELEASE > 8
#ifdef _WIN32
    // The narrow string is in the ANSI code page, so the wide path the
    // filesystem keeps is decoded instead (issue #42).
    std::string tmpDir = Utf8Path::fromWide(std::filesystem::temp_directory_path().wstring());
#else
    std::string tmpDir = std::filesystem::temp_directory_path().generic_string();
#endif
#else
    std::string tmpDir = "/tmp";
#endif
    std::string fileExt = path.substr(path.find_last_of(".") + 1);
    if(fileExt == "mcworld" || fileExt == "mcpack" || fileExt == "mcaddon" || fileExt == "mctemplate") {
        FakeJni::LocalFrame frame(vm);
        try {
            std::string fileName = path.substr(path.find_last_of("/") + 1);
            if(path.find("&") == std::string::npos) {
                std::ifstream src(Utf8Path::path(path), std::ios::binary);
                if(!src.is_open()) {
                    throw std::runtime_error("Error opening file: " + path);
                }
                std::ofstream dest(Utf8Path::path(tmpDir + "/" + fileName), std::ios::binary);
                if(!dest.is_open()) {
                    throw std::runtime_error("Error opening file: " + path);
                }
                dest << src.rdbuf();  // We have to copy it to the temp folder because the game will delete the archive if importing succeeds.

                auto fileOpen = activity->getClass().getMethod("(Ljava/lang/String;Ljava/lang/String;)V", "nativeProcessIntentUriQuery");
                fileOpen->invoke(frame.getJniEnv(), activity.get(), std::make_shared<FakeJni::JString>("contentIntent"), std::make_shared<FakeJni::JString>(path + "&" + tmpDir + "/" + fileName));
            } else {
                Log::warn("JniSupport", "Not importing file at %s; file path cannot contain &", path.c_str());
            }
        } catch(std::exception& e) {
            Log::error("JniSupport", "Failed to import file at %s: %s", path.c_str(), e.what());
        }
    } else {
        Log::warn("JniSupport", "Not importing file at %s; file extension must be .mcworld, .mcpack, .mcaddon, or .mctemplate", path.c_str());
    }
}

void JniSupport::stopGame() {
    FakeJni::LocalFrame frame(vm);

    Log::trace("JniSupport", "Invoking stop activity callbacks\n");
    auto nativeStopThis = activity->getClass().getMethod("()V", "nativeStopThis");
    if(nativeStopThis)
        nativeStopThis->invoke(frame.getJniEnv(), activity.get());
    auto nativeUnregisterThis = activity->getClass().getMethod("()V", "nativeUnregisterThis");
    if(nativeUnregisterThis)
        nativeUnregisterThis->invoke(frame.getJniEnv(), activity.get());
    auto nativeOnDestroy = activity->getClass().getMethod("()V", "nativeOnDestroy");
    if(nativeOnDestroy)
        nativeOnDestroy->invoke(frame.getJniEnv(), activity.get());

    if(isGameActivity) {
        gameActivityCallbacks->onPause(gameActivity);
        gameActivityCallbacks->onStop(gameActivity);
        gameActivityCallbacks->onDestroy(gameActivity);
    } else {
        nativeActivityCallbacks.onPause(&nativeActivity);
        nativeActivityCallbacks.onStop(&nativeActivity);
        nativeActivityCallbacks.onDestroy(&nativeActivity);
    }

    Log::trace("JniSupport", "Waiting for looper clean up\n");
    std::unique_lock<std::mutex> lock(gameExitMutex);
    gameExitCond.wait(lock, [this] { return !looperRunning; });
    Log::trace("JniSupport", "exited\n");
}

void JniSupport::waitForGameExit() {
    std::unique_lock<std::mutex> lock(gameExitMutex);
    gameExitCond.wait(lock, [this] { return gameExitVal; });
}

void JniSupport::requestExitGame() {
    std::unique_lock<std::mutex> lock(gameExitMutex);
    gameExitVal = true;
    gameExitCond.notify_all();
    std::thread([this]() {
        JniSupport::stopGame();
    }).detach();
}

void JniSupport::setLooperRunning(bool running) {
    std::unique_lock<std::mutex> lock(gameExitMutex);
    looperRunning = running;
    if(!running)
        gameExitCond.notify_all();
}

void JniSupport::onWindowCreated(ANativeWindow* window, AInputQueue* inputQueue) {
    // Note on thread safety: This code is fine thread-wise because ANativeActivity_onCreate locks until the thread is
    // initialized; the thread initialization code runs ALooper_prepare before signaling it's ready.
    this->window = window;
    this->inputQueue = inputQueue;
    activity->window = (GameWindow*)window;
}

void JniSupport::onWindowClosed() {
    FakeJni::LocalFrame frame(vm);
    auto shutdown = activity->getClass().getMethod("()V", "nativeShutdown");
    shutdown->invoke(frame.getJniEnv(), activity.get());
}

void JniSupport::onWindowResized(int newWidth, int newHeight) {
    FakeJni::LocalFrame frame(vm);
    auto resize = activity->getClass().getMethod("(II)V", "nativeResize");
    if(resize)
        resize->invoke(frame.getJniEnv(), activity.get(), newWidth, newHeight);
}

void JniSupport::onSetTextboxText(std::string const& text) {
    if(!useGameActivityTextInput && (!Settings::enable_keyboard_autofocus_patches_1_20_60 || getTextInputHandler().isEnabled())) {
        FakeJni::LocalFrame frame(vm);
        auto setText = activity->getClass().getMethod("(Ljava/lang/String;II)V", "nativeSetTextboxText");
        if(setText) {
            auto str = std::make_shared<FakeJni::JString>(text);
            setText->invoke(frame.getJniEnv(), activity.get(), frame.getJniEnv().createLocalReference(str), getTextInputHandler().getCopyPosition(), getTextInputHandler().getCursorPosition());
        }
    }
    auto pos = getTextInputHandler().getCursorPosition();
    if(pos < text.length()) {
        setLastChar(text.at(pos));
    }
}

void JniSupport::setLastChar(FakeJni::JInt sym) {
    activity->setLastChar(sym);
}

void JniSupport::onCaretPosition(int pos) {
    if(useGameActivityTextInput)
        return;
    auto method = activity->getClass().getMethod("(I)V", "nativeCaretPosition");
    FakeJni::LocalFrame frame;
    if(method) {
        method->invoke(frame.getJniEnv(), activity.get(), pos);
    } else {
        auto setText = activity->getClass().getMethod("(Ljava/lang/String;II)V", "nativeSetTextboxText");
        if(setText) {
            auto str = std::make_shared<FakeJni::JString>(getTextInputHandler().getText());
            setText->invoke(frame.getJniEnv(), activity.get(), frame.getJniEnv().createLocalReference(str), getTextInputHandler().getCopyPosition(), pos);
        }
    }
}

void JniSupport::onReturnKeyPressed() {
    FakeJni::LocalFrame frame(vm);
    auto returnPressed = activity->getClass().getMethod("()V", "nativeReturnKeyPressed");
    if(returnPressed)
        returnPressed->invoke(frame.getJniEnv(), activity.get());
}

void JniSupport::onBackPressed() {
    FakeJni::LocalFrame frame(vm);
    auto returnPressed = activity->getClass().getMethod("()V", "nativeBackPressed");
    if(returnPressed)
        returnPressed->invoke(frame.getJniEnv(), activity.get());
}

void JniSupport::setGameControllerConnected(int devId, bool connected) {
    static auto addedMethod = JellyBeanDeviceManager::getDescriptor()->getMethod("(I)V", "onInputDeviceAddedNative");
    static auto removedMethod = JellyBeanDeviceManager::getDescriptor()->getMethod("(I)V", "onInputDeviceRemovedNative");

    FakeJni::LocalFrame frame(vm);
    if(connected && addedMethod)
        addedMethod->invoke(frame.getJniEnv(), JellyBeanDeviceManager::getDescriptor().get(), devId);
    else if(connected && removedMethod)
        removedMethod->invoke(frame.getJniEnv(), JellyBeanDeviceManager::getDescriptor().get(), devId);
}
