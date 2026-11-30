#include "fake_swappygl.h"
#include "guest_abi.h"

void FakeSwappyGL::initHooks(std::vector<mcpelauncher_hook_t>& hooks) {
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_init", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> bool { return true; }});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_destroy", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> void {}});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_getFenceTimeoutNS", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> uint64_t { return 0; }});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_getRefreshPeriodNanos", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> uint64_t { return 0; }});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_getSupportedRefreshPeriodsNS", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> void {}});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_getSwapIntervalNS", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> void {}});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_getUseAffinity", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> void {}});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_isEnabled", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> bool { return true; }});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_setBufferStuffingFixWait", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> void {}});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_setFenceTimeoutNS", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> void {}});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_setSwapIntervalNS", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> void {}});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_setUseAffinity", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> void {}});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_setWindow", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> bool { return true; }});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_enableFramePacing", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> void {}});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_swap", (void*)+[](EGLDisplay display, EGLSurface surface) MCPE_CLIENT_GUEST_ABI -> bool { return fake_egl::eglSwapBuffers(display, surface); }});
    // 1.21.90 weak symbols for APerformanceHint reporting when fps limiter is enabled
    // TODO refactor this code and implement native performance hint reporting
    hooks.emplace_back(mcpelauncher_hook_t{"APerformanceHint_getManager", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> void* { return nullptr; }});
    hooks.emplace_back(mcpelauncher_hook_t{"APerformanceHint_closeSession", (void*)+[]() MCPE_CLIENT_GUEST_ABI {  }});
    hooks.emplace_back(mcpelauncher_hook_t{"APerformanceHint_createSession", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> void* { return nullptr; }});
    hooks.emplace_back(mcpelauncher_hook_t{"APerformanceHint_reportActualWorkDuration", (void*)+[]() MCPE_CLIENT_GUEST_ABI {  }});
}
