#include "fake_looper.h"
#include "main.h"
#include "shader_error_patch.h"
#include "splitscreen_patch.h"
#include "gl_core_patch.h"
#include "core_patches.h"
#include "fake_egl.h"

#include <sys/poll.h>
#include <thread>

#include <game_window_manager.h>
#include <log.h>
#ifdef MCPELAUNCHER_ENABLE_ERROR_WINDOW
#include <errorwindow.h>
#endif

JniSupport *FakeLooper::jniSupport;
thread_local std::unique_ptr<FakeLooper> FakeLooper::currentLooper;

// PHX-CMD11 diagnostic: identify which host thread runs each guest looper call.
static unsigned long fakeLooperThreadId() {
    return (unsigned long) std::hash<std::thread::id>{}(std::this_thread::get_id());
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

        Log::info("FakeLooper", "PHX: ALooper_prepare thread=%lu", fakeLooperThreadId());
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
        FakeJni::JniEnvContext ctx(*(FakeJni::Jvm *)native->vm);
        auto activity = std::dynamic_pointer_cast<MainActivity>(ctx.getJniEnv().resolveReference(native->clazz));
        activity->quitCallback();
    };
}

void MCPE_CLIENT_GUEST_ABI FakeLooper::onGameActivityClose(GameActivity *native) {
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
    Log::info("FakeLooper", "PHX: ALooper_addFd thread=%lu fd=%d ident=%d events=0x%x cb=%p",
              fakeLooperThreadId(), fd, ident, events, (void *) callback);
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

int FakeLooper::pollAll(int timeoutMillis, int *outFd, int *outEvents, void **outData) {
    // PHX-CMD11 diagnostic: the guest's app thread may be spinning here without
    // ever registering its command pipe. Log the first few polls and then
    // periodically, so a busy loop does not flood the log.
    static unsigned long pollCount = 0;
    unsigned long n = pollCount++;
    if (n < 3 || (n % 2000) == 0) {
        Log::info("FakeLooper", "PHX: ALooper_pollAll thread=%lu n=%lu timeout=%d fds=%zu",
                  fakeLooperThreadId(), n, timeoutMillis, androidEvents.size());
    }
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
    
    for(auto&& androidEvent : androidEvents) {
        pollfd f;
        f.fd = androidEvent.fd;
        f.events = androidEvent.events;
        if(poll(&f, 1, 0) > 0) {
            Log::info("FakeLooper", "PHX: ALooper_pollAll fd=%d ident=%d revents=0x%x cb=%p",
                      androidEvent.fd, androidEvent.ident, f.revents, (void *) androidEvent.callback);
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
