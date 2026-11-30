#include "fake_window.h"
#include "guest_abi.h"
#include "settings.h"
#include <game_window.h>

void FakeWindow::initHybrisHooks(std::unordered_map<std::string, void*>& syms) {
    syms["ANativeWindow_getWidth"] = (void*)+[](void* window) MCPE_CLIENT_GUEST_ABI -> int32_t {
        int width, height;
        ((GameWindow*)window)->getWindowSize(width, height);
        return width;
    };
    syms["ANativeWindow_getHeight"] = (void*)+[](void* window) MCPE_CLIENT_GUEST_ABI -> int32_t {
        int width, height;
        ((GameWindow*)window)->getWindowSize(width, height);
        return height - Settings::menubarsize.load();
    };
}
