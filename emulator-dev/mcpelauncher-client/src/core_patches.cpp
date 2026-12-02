#include "core_patches.h"
#include "fake_egl.h"

#include <mcpelauncher/linker.h>
#include <mcpelauncher/patch_utils.h>
#include <log.h>

#include <cstdint>
#include <cstring>

CorePatches::GameWindowHandle CorePatches::currentGameWindowHandle;
std::vector<std::function<void()>> CorePatches::onWindowCreatedCallbacks;

// ---------------------------------------------------------------------------
// Xbox Live (XAL) initialisation.
//
// The guest is the Android build of Minecraft PE and it starts the Microsoft
// Xbox Live SDK before it renders its first frame. XalInitialize() creates
// the XAL global state, which initialises the OneDS/EventsSDK stack. That
// stack needs the Java side of the Microsoft events SDK and a signed-in
// Microsoft account; this port has neither, because the Java layer is a
// stub. Xal::State::CreateGlobalState() therefore throws Xal::Exception,
// nobody catches it, and the guest terminates (exit 134) before the first
// draw call.
//
// Reporting success gives the guest exactly the state it expects when no
// user is signed in: the XAL stack is up but has no users. The other Xal
// entry points cope with a missing global state on their own - for example
// XalGetDeviceUserIsPresent() logs and answers "no user" when
// Xal::State::TryGetGlobalState() returns null.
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
        // Opt-in measurement arm (ARGENT, 2026-12-02): let the guest initialise
        // its own XAL stack. Requires the XAL Java surface (xal_stubs.h) and
        // NO_OPENSSL=OFF (com/microsoft/xal/crypto/* registration).
        if(getenv("MCPELAUNCHER_XBL_GUEST_XAL") != nullptr) {
            Log::info("CorePatches", "Guest XalInitialize is NOT stubbed - the guest will initialise its own XAL stack");
        } else {
            PatchUtils::patchReturnZero(xalInitialize);
            Log::info("CorePatches", "Stubbed guest XalInitialize - Xbox Live is unavailable on this port");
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
