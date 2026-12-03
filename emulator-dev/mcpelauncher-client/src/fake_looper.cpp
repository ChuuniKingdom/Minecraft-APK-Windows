#include "fake_looper.h"
#include "main.h"
#include "shader_error_patch.h"
#include "splitscreen_patch.h"
#include "gl_core_patch.h"
#include "core_patches.h"
#include "fake_egl.h"

// ARGENT 2026-12-02: opt-in GOT-slot tracer (default off).
// The header lives in libc-shim/win32, whose include directory is PRIVATE for
// this target, so it is reached by a relative path.
#include "../../libc-shim/win32/hook_trace.h"

// ARGENT 2026-12-02: opt-in trace of the guest JNI natives the port
// registers (default off).  Same relative-path trick as hook_trace.h above.
#include "../../libc-shim/win32/jni_native_trace.h"

#include <sys/poll.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

#include <game_window_manager.h>
#include <log.h>
#include <windows.h>
#ifdef MCPELAUNCHER_ENABLE_ERROR_WINDOW
#include <errorwindow.h>
#endif

JniSupport *FakeLooper::jniSupport;
thread_local std::unique_ptr<FakeLooper> FakeLooper::currentLooper;

// ARGENT 2026-12-02: opt-in trace of the guest's quit request.
//
// The client exits with code 0 when the guest asks to quit (peer VOLTA2's
// report: the exit is a guest-initiated clean exit through requestExitGame()).
// Which guest path asked for it was unknown, so the two entry points that
// live in this file name themselves.
//
//   MCPELAUNCHER_QUIT_TRACE=1
//     [quit-trace] path=ANativeActivity_finish tid=1234 uptime_ms=14210
//
// The third entry point (MainActivity::quit() in jni/main_activity.h) is in
// the jni lane, which another agent is editing, so it is not hooked here.
static bool quitTraceArm() {
    static const bool enabled = []() {
        const char* value = getenv("MCPELAUNCHER_QUIT_TRACE");
        return value && value[0] && strcmp(value, "0") != 0;
    }();
    static bool announced = false;
    if (enabled && !announced) {
        announced = true;
        fprintf(stderr, "[quit-trace] quit_trace=on\n");
        fflush(stderr);
    }
    return enabled;
}

static void quitTrace(const char* path) {
    if (!quitTraceArm())
        return;
    const unsigned long long uptime = GetTickCount64();
    fprintf(stderr, "[quit-trace] path=%s tid=%lu uptime_ms=%llu\n",
            path, GetCurrentThreadId(), uptime);
    fflush(stderr);
}

// ARGENT 2026-12-02: read the guest's GOT slot for GameActivity_finish.
//
// The guest (llvm-readelf on libminecraftpe.so, x86_64) has exactly one
// relocation for that symbol:
//
//   000000001835c308  R_X86_64_JUMP_SLOT  GameActivity_finish   (in .got.plt)
//
// the guest's own definition lives at 0x885a060 and its PLT stub at
// 0x179898e0.  The port installs a hook for the same name through the
// dlextinfo, so the slot must end up holding the port's close callback.  This
// probe reads the slot after the load and says which of the three it holds.
//
// MCPELAUNCHER_HOOK_TRACE=1 -> one [hook-trace] line, see hook_trace.h.
// Default off: the call below returns immediately and the default path is
// unchanged.
static void hookTraceGameActivityFinish() {
    argent::hookTraceGotSlot("libminecraftpe.so",
                              0x1835c308,  // .got.plt slot of GameActivity_finish
                              0x885a060,   // guest's own definition
                              0x179898e0,  // guest's PLT stub
                              reinterpret_cast<const void*>(&FakeLooper::onGameActivityClose));
}

// ARGENT 2026-12-02: opt-in trace of the guest JNI natives the port
// registers.
//
// MCPELAUNCHER_JNI_NATIVE_TRACE=1 -> [jni-native-trace] lines, see
// jni_native_trace.h.  The port hands the guest's own implementation of
// MainActivity.nativeSetIntegrityToken to RegisterNatives and, since 6532284,
// nativeSetIntegrityTokenErrorMessage as well - the only guest function that
// calls GameActivity_finish.  This probe answers at runtime whether the
// registered natives are ever called.
//
// The registration happens while the JVM is initialised, which is before the
// guest calls ALooper_prepare, so the first pass normally finds it.  A short
// retry thread covers the case where the guest reaches ALooper_prepare first.
//
// Default off: with the variable unset nothing below runs and the default
// path is unchanged.
static void jniNativeTraceIntegrityNatives() {
    if (!argent::jniNativeTraceEnabled())
        return;

    static bool announced = false;
    static bool retried = false;
    if (!announced) {
        announced = true;
        fprintf(stderr, "[jni-native-trace] jni_native_trace=on\n");
        fflush(stderr);
    }

    if (argent::jniNativeTraceScan("libminecraftpe.so"))
        return;

    if (retried)
        return;
    retried = true;
    std::thread([]() {
        for (int attempt = 0; attempt < 25; ++attempt) {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            if (argent::jniNativeTraceScan("libminecraftpe.so"))
                return;
        }
    }).detach();
}

void FakeLooper::initWindow() {
    if(!currentLooper) {
        currentLooper = std::make_unique<FakeLooper>();
    }
    currentLooper->initializeWindow();
}

void FakeLooper::initHybrisHooks(std::unordered_map<std::string, void *> &syms) {
    syms["ALooper_prepare"] = (void *)+[]() MCPE_CLIENT_GUEST_ABI {
        if(currentLooper && currentLooper->prepared)
            throw std::runtime_error("Looper already prepared");
        if(!currentLooper) {
            currentLooper = std::make_unique<FakeLooper>();
        }
        currentLooper->prepared = true;

        currentLooper->prepare();
        return (ALooper *)(void *)currentLooper.get();
    };
    syms["ALooper_addFd"] = (void *)+[](ALooper *looper, int fd, int ident, int events, ALooper_callbackFunc callback, void *data) MCPE_CLIENT_GUEST_ABI {
        return ((FakeLooper *)(void *)looper)->addFd(fd, ident, events, callback, data);
    };
    syms["ALooper_pollAll"] = (void *)+[](int timeoutMillis, int *outFd, int *outEvents, void **outData) MCPE_CLIENT_GUEST_ABI {
        return currentLooper->pollAll(timeoutMillis, outFd, outEvents, outData);
    };
    syms["ALooper_pollOnce"] = (void *)+[](int timeoutMillis, int *outFd, int *outEvents, void **outData) MCPE_CLIENT_GUEST_ABI {
        return currentLooper->pollAll(timeoutMillis, outFd, outEvents, outData);
    };
    syms["ALooper_forThread"] = (void *)+[]() MCPE_CLIENT_GUEST_ABI {
        if(!currentLooper) {
            currentLooper = std::make_unique<FakeLooper>();
        }
        return (ALooper *)(void *)currentLooper.get();
    };


    syms["AInputQueue_attachLooper"] = (void *)+[](AInputQueue *queue, ALooper *looper, int ident, ALooper_callbackFunc callback, void *data) MCPE_CLIENT_GUEST_ABI {
        ((FakeLooper *)(void *)looper)->attachInputQueue(ident, callback, data);
    };

    syms["ANativeActivity_finish"] = (void *)+[](ANativeActivity *native) MCPE_CLIENT_GUEST_ABI {
        quitTrace("ANativeActivity_finish");
        FakeJni::JniEnvContext ctx(*(FakeJni::Jvm *)native->vm);
        auto activity = std::dynamic_pointer_cast<MainActivity>(ctx.getJniEnv().resolveReference(native->clazz));
        activity->quitCallback();
    };
}

void MCPE_CLIENT_GUEST_ABI FakeLooper::onGameActivityClose(GameActivity *native) {
    quitTrace("onGameActivityClose");
    FakeJni::JniEnvContext ctx(*(FakeJni::Jvm *)native->vm);
    auto activity = std::dynamic_pointer_cast<MainActivity>(ctx.getJniEnv().resolveReference(native->javaGameActivity));
    activity->quitCallback();
}


void FakeLooper::initializeWindow() {
    if(associatedWindow) {
        return;
    }
    Log::info("Launcher", "Loading gamepad mappings");
    WindowCallbacks::loadGamepadMappings();
#ifdef MCPELAUNCHER_ENABLE_ERROR_WINDOW
    GameWindowManager::getManager()->setErrorHandler(std::make_shared<ErrorWindow>());
#endif

    Log::info("Launcher", "Creating window");
    // options.graphicsApi also selects the guest GLES2 symbol mode. On Windows
    // that fallback must not turn the host's working WGL context into a GLFW
    // EGL request; the latter needs an EGL library that this build does not ship.
    auto hostGraphicsApi = GLCorePatch::mustUseDesktopGL() ? GraphicsApi::OPENGL : options.graphicsApi;
    associatedWindow = GameWindowManager::getManager()->createWindow("Minecraft",
                                                                     options.windowWidth, options.windowHeight, hostGraphicsApi);
    FakeEGL::setupGLOverrides();
}

void FakeLooper::prepare() {
    // The guest library is mapped and relocated before the guest can call
    // ALooper_prepare, so the GOT slot already holds its final value here.
    hookTraceGameActivityFinish();
    jniNativeTraceIntegrityNatives();
    jniSupport->setLooperRunning(true);
    initializeWindow();
    jniSupport->onWindowCreated((ANativeWindow *)(void *)associatedWindow.get(),
                                (AInputQueue *)(void *)&fakeInputQueue);
    associatedWindowCallbacks = std::make_shared<WindowCallbacks>(*associatedWindow, *jniSupport, fakeInputQueue);
    associatedWindowCallbacks->registerCallbacks();

    CorePatches::setGameWindow(associatedWindow);
    CorePatches::setGameWindowCallbacks(associatedWindowCallbacks);

    associatedWindow->show();
    SplitscreenPatch::onGLContextCreated();
    ShaderErrorPatch::onGLContextCreated();
    associatedWindow->makeCurrent(false);
}

FakeLooper::~FakeLooper() {
    CorePatches::setGameWindow(nullptr);
    associatedWindow.reset();
    associatedWindowCallbacks.reset();
}

int FakeLooper::addFd(int fd, int ident, int events, ALooper_callbackFunc callback, void *data) {
    androidEvents.emplace_back(fd, ident, events, data, callback);
    return 1;
}

void FakeLooper::attachInputQueue(int ident, ALooper_callbackFunc callback, void *data) {
    if(inputEntry)
        throw std::runtime_error("attachInputQueue already called on this looper");
    if(callback != nullptr)
        throw std::runtime_error("callback is not supported");
    inputEntry = EventEntry(-1, ident, 0, data, nullptr);
}

// ARGENT 2026-12-01 (opt-in arm): honour timeoutMillis in FakeLooper::pollAll.
//
// The guest's "SwappyChoreographer" thread calls ALooper_pollOnce(-1, ...) at
// libminecraftpe.so+0x8884f96 as its only way to wait.  The old pollAll
// polled every registered fd with a zero timeout and returned straight away,
// so that thread ran a 100% CPU busy loop, and each iteration issued an AFD
// NtDeviceIoControlFile through the poll shim (libc-shim/include/poll.h ->
// getsockopt -> Winsock).  Two threads were measured burning 2.98s of CPU
// per 3s window in exactly that syscall.
//
// The arm is off by default; with it off the old code path runs unchanged.
static bool alooperBlockArm() {
    static const bool enabled = []() {
        const char* value = getenv("MCPELAUNCHER_ALOOPER_BLOCK");
        if(!value)
            return false;
        return strcmp(value, "1") == 0 || strcmp(value, "true") == 0 || strcmp(value, "on") == 0;
    }();
    static bool announced = false;
    if(enabled && !announced) {
        announced = true;
        fprintf(stderr, "[shim-arm] alooper_block=on (pollAll honours timeoutMillis)\n");
        fflush(stderr);
    }
    return enabled;
}

// Milliseconds since an arbitrary origin, for the timeout bookkeeping.
static long long nowMillis() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

int FakeLooper::pollAll(int timeoutMillis, int *outFd, int *outEvents, void **outData) {
    // Retry path for the GOT-slot probe: if the guest image was not mapped
    // yet when ALooper_prepare ran, the probe arms itself again here.  Once it
    // has printed, every further call is a single static-bool check.
    hookTraceGameActivityFinish();
    if(associatedWindowCallbacks != nullptr) {
        associatedWindowCallbacks->startSendEvents();
        if(textInput != jniSupport->getTextInputHandler().isEnabled()) {
            textInput = jniSupport->getTextInputHandler().isEnabled();
            if(textInput) {
                associatedWindow->startTextInput();
            } else {
                associatedWindow->stopTextInput();
            }
        }
    }

    bool hasCallback = false;

    if(alooperBlockArm()) {
        // Wait like Android does: the caller passes a timeout and expects the
        // call to block until an fd becomes ready or the timeout expires.
        // The wait is sliced so the window's event pump keeps running - the
        // guest has no other thread that calls ALooper_pollOnce for it.
        const int sliceMs = 50;
        long long deadline = 0;
        if(timeoutMillis > 0)
            deadline = nowMillis() + timeoutMillis;

        // ARGENT 2026-12-02: prove that the arm is really running - the first
        // measurement of this arm had no activation log, so "no change" could
        // not be told apart from "the arm never engaged".
        {
            static unsigned long long armCalls = 0;
            ++armCalls;
            if(armCalls <= 5 || (armCalls % 10000) == 0) {
                fprintf(stderr, "[shim-arm] alooper_block calls=%llu timeoutMillis=%d fds=%zu\n",
                        armCalls, timeoutMillis, androidEvents.size());
                fflush(stderr);
            }
        }

        for(;;) {
            for(auto&& androidEvent : androidEvents) {
                pollfd f;
                f.fd = androidEvent.fd;
                f.events = androidEvent.events;
                if(poll(&f, 1, 0) > 0) {
                    if(androidEvent.callback) {
                        hasCallback = true;
                        androidEvent.callback(androidEvent.fd, androidEvent.events, androidEvent.data);
                    } else {
                        androidEvent.fill(outFd, outData);
                        if(outEvents)
                            *outEvents = f.revents;
                        return androidEvent.ident;
                    }
                }
            }

            if(inputEntry && fakeInputQueue.hasEvents()) {
                inputEntry.fill(outFd, outData);
                return inputEntry.ident;
            }

            if(hasCallback) {
                if(associatedWindow != nullptr)
                    associatedWindow->pollEvents();
                if(associatedWindowCallbacks != nullptr)
                    associatedWindowCallbacks->markRequeueGamepadInput();
                return ALOOPER_POLL_CALLBACK;
            }

            if(timeoutMillis == 0) {
                if(associatedWindow != nullptr)
                    associatedWindow->pollEvents();
                if(associatedWindowCallbacks != nullptr)
                    associatedWindowCallbacks->markRequeueGamepadInput();
                return ALOOPER_POLL_TIMEOUT;
            }

            int waitMs = sliceMs;
            if(timeoutMillis > 0) {
                long long remaining = deadline - nowMillis();
                if(remaining <= 0) {
                    if(associatedWindow != nullptr)
                        associatedWindow->pollEvents();
                    if(associatedWindowCallbacks != nullptr)
                        associatedWindowCallbacks->markRequeueGamepadInput();
                    return ALOOPER_POLL_TIMEOUT;
                }
                if(remaining < waitMs)
                    waitMs = static_cast<int>(remaining);
            }

            // One poll() over every registered fd: the shim blocks on the
            // sockets with WSAPoll and probes the pipes after the wait.
            std::vector<pollfd> fds;
            fds.reserve(androidEvents.size());
            for(auto&& androidEvent : androidEvents) {
                pollfd f;
                f.fd = androidEvent.fd;
                f.events = androidEvent.events;
                f.revents = 0;
                fds.push_back(f);
            }
            if(fds.empty()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(waitMs));
            } else {
                poll(fds.data(), static_cast<nfds_t>(fds.size()), waitMs);
            }
        }
    }

    for(auto&& androidEvent : androidEvents) {
        pollfd f;
        f.fd = androidEvent.fd;
        f.events = androidEvent.events;
        if(poll(&f, 1, 0) > 0) {
            if(androidEvent.callback) {
                hasCallback = true;
                androidEvent.callback(androidEvent.fd, androidEvent.events, androidEvent.data);
            } else {
                androidEvent.fill(outFd, outData);
                if(outEvents)
                    *outEvents = f.revents;
                return androidEvent.ident;
            }
        }
    }

    if(inputEntry && fakeInputQueue.hasEvents()) {
        inputEntry.fill(outFd, outData);
        return inputEntry.ident;
    }

    if(associatedWindow != nullptr) {
        associatedWindow->pollEvents();
    }
    if(associatedWindowCallbacks != nullptr) {
        associatedWindowCallbacks->markRequeueGamepadInput();
    }
    return hasCallback ? ALOOPER_POLL_CALLBACK : ALOOPER_POLL_TIMEOUT;
}
