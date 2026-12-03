#include "core_patches.h"
#include "fake_egl.h"

#include <mcpelauncher/linker.h>
#include <mcpelauncher/patch_utils.h>
#include <log.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <string>

CorePatches::GameWindowHandle CorePatches::currentGameWindowHandle;
std::vector<std::function<void()>> CorePatches::onWindowCreatedCallbacks;

namespace {

// Reads a boolean-ish environment variable:
// -1 when it is not set, 0 when it is set to a "false" value, 1 otherwise.
int envFlag(const char* name) {
    const char* value = getenv(name);
    if (!value || !*value) {
        return -1;
    }
    std::string text(value);
    for (auto& c : text) {
        c = (char) std::tolower((unsigned char) c);
    }
    if (text == "0" || text == "off" || text == "false") {
        return 0;
    }
    return 1;
}

}  // namespace

// ---------------------------------------------------------------------------
// Xbox Live (XAL) initialisation.
//
// The guest is the Android build of Minecraft PE and it starts the Microsoft
// Xbox Live SDK before it renders its first frame. XalInitialize() creates
// the XAL global state, which initialises the OneDS/EventsSDK stack.
//
// This port used to stub that call, because the guest had no Java side for
// the XAL SDK: Xal::State::CreateGlobalState() threw Xal::Exception, nobody
// caught it and the guest terminated (exit 134) before the first draw call.
// The Java surface that it needs is now part of the build (jni/xal_stubs.h:
// com/microsoft/xal/androidjava/XalInitTelemetry.initOneDS and
// com/microsoft/xal/androidjava/DeviceInfo.GetOsVersion), and the crypto
// registration it needs comes with NO_OPENSSL=OFF.
//
// The stub therefore made the port report "success" without ever creating
// the state, and the guest ended up with no XAL stack at all: the Microsoft
// sign-in flow (sisu -> browser -> OAuth code -> token) was never started
// and "Sign in" did nothing.
//
// XalInitialize is NOT stubbed any more - like upstream mcpelauncher, which
// does not touch the symbol either. MCPELAUNCHER_XBL_STUB_XAL=1 brings the
// old behaviour back for runs that must not reach the network (to compare
// the two arms).
//
// The return value is an HRESULT-like code: the real implementation returns
// E_INVALIDARG (0x80070057) when it is called without arguments, so 0 means
// success.
//
// The stub cannot be a host function: the guest libraries are mapped far
// away from the host executable, so a 32-bit relative jump from the guest to
// the host is out of range (patchCallInstruction refuses it with "out of
// range"). The entry is therefore replaced with an immediate "return 0"
// inside the guest's own address space.
// ---------------------------------------------------------------------------

void CorePatches::install(void* handle) {
    // void* ptr = linker::dlsym(handle, "_ZN3web4http6client7details35verify_cert_chain_platform_specificERN5boost4asio3ssl14verify_contextERKSs");
    // PatchUtils::patchCallInstruction(ptr, (void*) +[]() { return true; }, true);

    void* appPlatform = linker::dlsym(handle, "_ZTV21AppPlatform_android23");
    if(appPlatform) {
        void** vta = &((void**)appPlatform)[2];
        PatchUtils::VtableReplaceHelper vtr(handle, vta, vta);
        vtr.replace("_ZN11AppPlatform16hideMousePointerEv", &hideMousePointer);
        vtr.replace("_ZN11AppPlatform16showMousePointerEv", &showMousePointer);
    } else {
        Log::debug("CorePatches", "Failed to patch, vtable _ZTV21AppPlatform_android23 not found");
    }

    // See the comment above.
    void* xalInitialize = linker::dlsym(handle, "XalInitialize");
    if(xalInitialize != nullptr) {
        // The guest's own XAL stack is the default: it is what drives the
        // Microsoft sign-in flow. MCPELAUNCHER_XBL_STUB_XAL=1 turns it off
        // (the old behaviour); MCPELAUNCHER_XBL_GUEST_XAL=0 does the same, so
        // that the measurement arms of the team keep working.
        int stub = envFlag("MCPELAUNCHER_XBL_STUB_XAL");
        int guest = envFlag("MCPELAUNCHER_XBL_GUEST_XAL");
        if(stub == 1 || guest == 0) {
            PatchUtils::patchReturnZero(xalInitialize);
            Log::info("CorePatches", "Stubbed guest XalInitialize - Xbox Live is unavailable on this port");
        } else {
            Log::info("CorePatches", "Guest XalInitialize is NOT stubbed - the guest will initialise its own XAL stack");
        }
    } else {
        Log::warn("CorePatches", "XalInitialize not found - the guest will abort during Xbox Live init");
    }
}

void CorePatches::showMousePointer() {
    currentGameWindowHandle.mouseLocked = false;
    currentGameWindowHandle.callbacks->setCursorLocked(false);
}

void CorePatches::hideMousePointer() {
    currentGameWindowHandle.mouseLocked = true;
    currentGameWindowHandle.callbacks->setCursorLocked(true);
}

bool CorePatches::isMouseLocked() {
    return currentGameWindowHandle.mouseLocked;
}

void CorePatches::setFullscreen(void* t, bool fullscreen) {
    currentGameWindowHandle.callbacks->setFullscreen(fullscreen);
}

void CorePatches::setPendingDelayedPaste() {
    currentGameWindowHandle.callbacks->setDelayedPaste();
}

void CorePatches::setGameWindow(std::shared_ptr<GameWindow> gameWindow) {
    currentGameWindowHandle.window = gameWindow;
}

void CorePatches::setGameWindowCallbacks(std::shared_ptr<WindowCallbacks> gameWindowCallbacks) {
    currentGameWindowHandle.callbacks = gameWindowCallbacks;
    for(size_t i = 0; i < onWindowCreatedCallbacks.size(); i++) {
        onWindowCreatedCallbacks[i]();
    }
}

void CorePatches::loadGameWindowLibrary() {
    std::unordered_map<std::string, void*> syms;

    syms["game_window_get_primary_window"] = (void*)+[]() MCPE_CLIENT_GUEST_ABI -> GameWindowHandle* {
        return &currentGameWindowHandle;
    };

    syms["game_window_is_mouse_locked"] = (void*)+[](GameWindowHandle* handle) MCPE_CLIENT_GUEST_ABI -> bool {
        return handle->mouseLocked;
    };

    syms["game_window_get_input_mode"] = (void*)+[](GameWindowHandle* handle) MCPE_CLIENT_GUEST_ABI -> int {
        return (int)handle->callbacks->getInputMode();
    };

    syms["game_window_add_keyboard_callback"] = (void*)+[](GameWindowHandle* handle, void* user, bool (MCPE_CLIENT_GUEST_ABI *callback)(void* user, int keyCode, int action)) MCPE_CLIENT_GUEST_ABI {
        handle->callbacks->addKeyboardCallback(user, callback);
    };

    syms["game_window_add_mouse_button_callback"] = (void*)+[](GameWindowHandle* handle, void* user, bool (MCPE_CLIENT_GUEST_ABI *callback)(void* user, double x, double y, int button, int action)) MCPE_CLIENT_GUEST_ABI {
        handle->callbacks->addMouseButtonCallback(user, callback);
    };

    syms["game_window_add_mouse_position_callback"] = (void*)+[](GameWindowHandle* handle, void* user, bool (MCPE_CLIENT_GUEST_ABI *callback)(void* user, double x, double y, bool relative)) MCPE_CLIENT_GUEST_ABI {
        handle->callbacks->addMousePositionCallback(user, callback);
    };

    syms["game_window_add_mouse_scroll_callback"] = (void*)+[](GameWindowHandle* handle, void* user, bool (MCPE_CLIENT_GUEST_ABI *callback)(void* user, double x, double y, double dx, double dy)) MCPE_CLIENT_GUEST_ABI {
        handle->callbacks->addMouseScrollCallback(user, callback);
    };

    syms["game_window_add_window_creation_callback"] = (void*)+[](void* user, void (MCPE_CLIENT_GUEST_ABI *onCreated)(void* user)) MCPE_CLIENT_GUEST_ABI {
        onWindowCreatedCallbacks.emplace_back(std::bind(onCreated, user));
    };

    syms["game_window_add_swap_buffers_callback"] = (void*)+[](void* user, void (MCPE_CLIENT_GUEST_ABI *callback)(void* user, EGLDisplay display, EGLSurface surface)) MCPE_CLIENT_GUEST_ABI {
        FakeEGL::addSwapBuffersCallback(user, callback);
    };

    linker::load_library("libmcpelauncher_gamewindow.so", syms);
}
