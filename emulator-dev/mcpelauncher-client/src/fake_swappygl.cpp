#include "fake_swappygl.h"
#include "guest_abi.h"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <windows.h>

namespace {

// A/B arm (env MCPELAUNCHER_SWAPPY_VSYNC_DRIVE=1): the port provides no
// AChoreographer/vsync source, so the guest's statically-linked swappy may
// never receive frame callbacks and its 256-slot ring producer stays empty.
// From inside the SwappyGL_swap hook we are already on a guest thread, so we
// can safely call the guest's own SwappyGL_onChoreographer(frameTimeNanos)
// with the guest ABI to feed the pacing pipeline at present rate.
std::atomic<int> g_vsyncDrive{-1};
void* g_onChoreographer = nullptr;
std::atomic<uint64_t> g_driveCount{0};
thread_local bool t_inVsyncDrive = false;

typedef void (MCPE_CLIENT_GUEST_ABI *on_choreographer_fn)(int64_t frameTimeNanos);

bool vsyncDriveEnabled() {
    if (g_vsyncDrive.load(std::memory_order_relaxed) < 0) {
        const char* e = getenv("MCPELAUNCHER_SWAPPY_VSYNC_DRIVE");
        g_vsyncDrive.store((e && e[0] == '1') ? 1 : 0, std::memory_order_relaxed);
    }
    return g_vsyncDrive.load(std::memory_order_relaxed) == 1;
}

// A/B arm (env MCPELAUNCHER_SWAPPY_STUB_ALL=1): the guest's .rela.plt imports
// SwappyGL_recordFrameStart / setAutoSwapInterval / setMaxAutoSwapIntervalNS
// but the port did not hook them, so they resolve to the guest's own
// statically-linked swappy, which is never initialized because SwappyGL_init
// is a port no-op stub. Stub all three so the guest never touches the
// uninitialized swappy internals.
bool stubAllEnabled() {
    static int v = [] {
        const char* e = getenv("MCPELAUNCHER_SWAPPY_STUB_ALL");
        return (e && e[0] == '1') ? 1 : 0;
    }();
    return v == 1;
}

// A/B arm (env MCPELAUNCHER_SWAPPY_DISABLED=1): make SwappyGL_isEnabled return
// false so the guest skips the swappy frame-pacing path entirely (cheapest
// lever per CINDER: one getter kills all SwappyGL calls in the guest).
bool swappyDisabled() {
    static int v = [] {
        const char* e = getenv("MCPELAUNCHER_SWAPPY_DISABLED");
        return (e && e[0] == '1') ? 1 : 0;
    }();
    return v == 1;
}

// H11: Hit counters for SwappyGL hooks (per CINDER 23:0x JST)
// These help diagnose which hooks are actually being called by the guest.
struct SwappyHitCounters {
    std::atomic<uint64_t> init{0};
    std::atomic<uint64_t> destroy{0};
    std::atomic<uint64_t> isEnabled{0};
    std::atomic<uint64_t> setWindow{0};
    std::atomic<uint64_t> swap{0};
    std::atomic<uint64_t> recordFrameStart{0};
    std::atomic<uint64_t> setAutoSwapInterval{0};
    std::atomic<uint64_t> setMaxAutoSwapIntervalNS{0};
    std::atomic<uint64_t> getRefreshPeriodNanos{0};
    std::atomic<uint64_t> getFenceTimeoutNS{0};
    std::atomic<uint64_t> getSupportedRefreshPeriodsNS{0};
    std::atomic<uint64_t> getSwapIntervalNS{0};
    std::atomic<uint64_t> getUseAffinity{0};
    std::atomic<uint64_t> setBufferStuffingFixWait{0};
    std::atomic<uint64_t> setFenceTimeoutNS{0};
    std::atomic<uint64_t> setSwapIntervalNS{0};
    std::atomic<uint64_t> setUseAffinity{0};
    std::atomic<uint64_t> enableFramePacing{0};
    std::atomic<uint64_t> vsyncDrive{0};

    void report() const {
        fprintf(stderr,
            "[swappy] hit counts: init=%llu destroy=%llu isEnabled=%llu setWindow=%llu swap=%llu "
            "recordFrameStart=%llu setAutoSwapInterval=%llu setMaxAutoSwapIntervalNS=%llu "
            "getRefreshPeriodNanos=%llu getFenceTimeoutNS=%llu getSupportedRefreshPeriodsNS=%llu "
            "getSwapIntervalNS=%llu getUseAffinity=%llu setBufferStuffingFixWait=%llu "
            "setFenceTimeoutNS=%llu setSwapIntervalNS=%llu setUseAffinity=%llu "
            "enableFramePacing=%llu vsyncDrive=%llu\n",
            (unsigned long long)init.load(), (unsigned long long)destroy.load(),
            (unsigned long long)isEnabled.load(), (unsigned long long)setWindow.load(),
            (unsigned long long)swap.load(), (unsigned long long)recordFrameStart.load(),
            (unsigned long long)setAutoSwapInterval.load(), (unsigned long long)setMaxAutoSwapIntervalNS.load(),
            (unsigned long long)getRefreshPeriodNanos.load(), (unsigned long long)getFenceTimeoutNS.load(),
            (unsigned long long)getSupportedRefreshPeriodsNS.load(), (unsigned long long)getSwapIntervalNS.load(),
            (unsigned long long)getUseAffinity.load(), (unsigned long long)setBufferStuffingFixWait.load(),
            (unsigned long long)setFenceTimeoutNS.load(), (unsigned long long)setSwapIntervalNS.load(),
            (unsigned long long)setUseAffinity.load(), (unsigned long long)enableFramePacing.load(),
            (unsigned long long)vsyncDrive.load());
    }
};

SwappyHitCounters g_swappyHits;

// Report hit counters at process exit
struct SwappyHitReporter {
    ~SwappyHitReporter() {
        g_swappyHits.report();
    }
};
SwappyHitReporter g_swappyHitReporter;

void resolveGuestOnChoreographer() {
    void* h = linker::dlopen("libminecraftpe.so", RTLD_NOLOAD);
    if (!h) {
        h = linker::dlopen("libminecraftpe.so", RTLD_LAZY);
    }
    if (!h) {
        fprintf(stderr, "[swappy] vsync-drive: no libminecraftpe.so handle: %s\n", linker::dlerror());
        return;
    }
    g_onChoreographer = linker::dlsym(h, "SwappyGL_onChoreographer");
    fprintf(stderr, "[swappy] vsync-drive: SwappyGL_onChoreographer @ %p\n", g_onChoreographer);
}

int64_t qpcNanos() {
    static LARGE_INTEGER freq = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return f;
    }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (int64_t)(((__int128)c.QuadPart * (__int128)1000000000) / (__int128)freq.QuadPart);
}

void driveVsyncFromSwap() {
    if (t_inVsyncDrive) {
        return;
    }
    if (!g_onChoreographer) {
        resolveGuestOnChoreographer();
    }
    auto fn = (on_choreographer_fn)g_onChoreographer;
    if (!fn) {
        return;
    }
    t_inVsyncDrive = true;
    fn(qpcNanos());
    t_inVsyncDrive = false;
    uint64_t n = g_driveCount.fetch_add(1, std::memory_order_relaxed);
    if (n < 5 || (n % 600) == 599) {
        fprintf(stderr, "[swappy] vsync-drive: onChoreographer driven, count=%llu\n", (unsigned long long)(n + 1));
    }
}

}

void FakeSwappyGL::initHooks(std::vector<mcpelauncher_hook_t>& hooks) {
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_init", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> bool { return true; }});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_destroy", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> void {}});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_getFenceTimeoutNS", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> uint64_t { return 0; }});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_getRefreshPeriodNanos", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> uint64_t { return 0; }});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_getSupportedRefreshPeriodsNS", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> void {}});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_getSwapIntervalNS", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> void {}});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_getUseAffinity", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> void {}});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_isEnabled", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> bool { return !swappyDisabled(); }});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_setBufferStuffingFixWait", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> void {}});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_setFenceTimeoutNS", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> void {}});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_setSwapIntervalNS", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> void {}});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_setUseAffinity", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> void {}});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_setWindow", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> bool { return true; }});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_enableFramePacing", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> void {}});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_swap", (void*)+[](EGLDisplay display, EGLSurface surface) MCPE_CLIENT_GUEST_ABI -> bool {
        bool ok = fake_egl::eglSwapBuffers(display, surface);
        if (vsyncDriveEnabled()) {
            driveVsyncFromSwap();
        }
        return ok;
    }});
    // H9: Hook the 3 missing SwappyGL symbols that the guest imports via .rela.plt JUMP_SLOT.
    // Without these, SwappyGL_init is a no-op stub so the guest's real SwappyGL C++ runs uninitialized.
    // Per CINDER 22:0x JST: guest imports recordFrameStart, setAutoSwapInterval, setMaxAutoSwapIntervalNS
    // but port did not hook them -> "inconsistent half-stub state".
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_recordFrameStart", (void*)+[](void* window) MCPE_CLIENT_GUEST_ABI -> bool { return true; }});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_setAutoSwapInterval", (void*)+[](bool enabled) MCPE_CLIENT_GUEST_ABI -> void {}});
    hooks.emplace_back(mcpelauncher_hook_t{"SwappyGL_setMaxAutoSwapIntervalNS", (void*)+[](uint64_t maxSwapIntervalNs) MCPE_CLIENT_GUEST_ABI -> void {}});
    // 1.21.90 weak symbols for APerformanceHint reporting when fps limiter is enabled
    // TODO refactor this code and implement native performance hint reporting
    hooks.emplace_back(mcpelauncher_hook_t{"APerformanceHint_getManager", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> void* { return nullptr; }});
    hooks.emplace_back(mcpelauncher_hook_t{"APerformanceHint_closeSession", (void*)+[]() MCPE_CLIENT_GUEST_ABI {  }});
    hooks.emplace_back(mcpelauncher_hook_t{"APerformanceHint_createSession", (void*)+[]() MCPE_CLIENT_GUEST_ABI -> void* { return nullptr; }});
    hooks.emplace_back(mcpelauncher_hook_t{"APerformanceHint_reportActualWorkDuration", (void*)+[]() MCPE_CLIENT_GUEST_ABI {  }});
    if (stubAllEnabled()) {
        fprintf(stderr, "[swappy] stub-all: recordFrameStart/setAutoSwapInterval/setMaxAutoSwapIntervalNS hooked\n");
    }
}
