#include "fake_egl.h"
#include "gl_core_patch.h"
#include "guest_gl.h"
#include "settings.h"
#include "imgui_ui.h"
#include <map>

#define __ANDROID__
#include <EGL/egl.h>
#undef __ANDROID__
#include <log.h>
#include <cstring>
#include <cctype>
#include <cstdlib>
#include <chrono>
#include <game_window.h>
#include <mcpelauncher/linker.h>
#ifdef USE_ARMHF_SUPPORT
#include "armhf_support.h"
#endif

std::vector<FakeEGL::SwapBuffersCallback> FakeEGL::swapBuffersCallbacks = {};
std::mutex FakeEGL::swapBuffersCallbacksLock;

namespace fake_egl {

static thread_local EGLSurface currentDrawSurface;
static void *(*hostProcAddrFn)(const char *);
static std::unordered_map<std::string, void *> guestProcOverrides;

MCPE_CLIENT_GUEST_ABI EGLBoolean eglInitialize(EGLDisplay display, EGLint *major, EGLint *minor) {
    if(major)
        *major = 1;
    if(minor)
        *minor = 5;
    return EGL_TRUE;
}

MCPE_CLIENT_GUEST_ABI EGLBoolean eglTerminate(EGLDisplay display) {
    return EGL_TRUE;
}

MCPE_CLIENT_GUEST_ABI EGLint eglGetError() {
    return EGL_SUCCESS;
}

MCPE_CLIENT_GUEST_ABI char const *eglQueryString(EGLDisplay display, EGLint name) {
    if(name == EGL_VENDOR)
        return "mcpelauncher";
    if(name == EGL_VERSION)
        return "1.5 mcpelauncher";
    if(name == EGL_EXTENSIONS)
        return "";
    Log::warn("FakeEGL", "eglQueryString %x", name);
    return nullptr;
}

MCPE_CLIENT_GUEST_ABI EGLDisplay eglGetDisplay(EGLNativeDisplayType dp) {
    return (EGLDisplay *)1;
}

MCPE_CLIENT_GUEST_ABI EGLDisplay eglGetCurrentDisplay() {
    return (EGLDisplay *)1;
}

MCPE_CLIENT_GUEST_ABI EGLContext eglGetCurrentContext() {
    return currentDrawSurface ? (EGLContext *)1 : (EGLContext *)0;
}

MCPE_CLIENT_GUEST_ABI EGLBoolean eglChooseConfig(EGLDisplay display, EGLint const *attrib_list, EGLConfig *configs, EGLint config_size, EGLint *num_config) {
    *num_config = 1;
    return EGL_TRUE;
}

MCPE_CLIENT_GUEST_ABI EGLBoolean eglGetConfigAttrib(EGLDisplay display, EGLConfig config, EGLint attribute, EGLint *value) {
    if(attribute == EGL_NATIVE_VISUAL_ID) {
        *value = 0;
        return EGL_TRUE;
    }
    if(attribute == EGL_RED_SIZE || attribute == EGL_GREEN_SIZE || attribute == EGL_BLUE_SIZE || attribute == EGL_ALPHA_SIZE || attribute == EGL_DEPTH_SIZE || attribute == EGL_STENCIL_SIZE) {
        *value = 8;
        return EGL_TRUE;
    }
    Log::warn("FakeEGL", "eglGetConfigAttrib %x", attribute);
    return EGL_TRUE;
}

MCPE_CLIENT_GUEST_ABI EGLSurface eglCreateWindowSurface(EGLDisplay display, EGLConfig config, EGLNativeWindowType native_window, EGLint const *attrib_list) {
    return native_window;
}

MCPE_CLIENT_GUEST_ABI EGLBoolean eglDestroySurface(EGLDisplay display, EGLSurface surface) {
    return EGL_TRUE;
}

MCPE_CLIENT_GUEST_ABI EGLContext eglCreateContext(EGLDisplay display, EGLConfig config, EGLContext share_context, EGLint const *attrib_list) {
    return (EGLContext *)1;
}

MCPE_CLIENT_GUEST_ABI EGLBoolean eglDestroyContext(EGLDisplay display, EGLContext context) {
    return EGL_TRUE;
}

MCPE_CLIENT_GUEST_ABI EGLBoolean eglMakeCurrent(EGLDisplay display, EGLSurface draw, EGLSurface read, EGLContext context) {
    if(draw != nullptr) {
        ((GameWindow *)draw)->makeCurrent(true);
#ifdef USE_IMGUI
        ImGuiUIInit((GameWindow *)draw);
#endif
    } else {
        ((GameWindow *)currentDrawSurface)->makeCurrent(false);
    }
    currentDrawSurface = draw;
    return EGL_TRUE;
}

MCPE_CLIENT_GUEST_ABI EGLBoolean eglSwapBuffers(EGLDisplay display, EGLSurface surface) {
    if(FakeEGL::swapBuffersCallbacksLock.try_lock()) {
        for(size_t i = 0; i < FakeEGL::swapBuffersCallbacks.size(); i++) {
            FakeEGL::swapBuffersCallbacks[i].callback(FakeEGL::swapBuffersCallbacks[i].user, display, surface);
        }
        FakeEGL::swapBuffersCallbacksLock.unlock();
    }
    //    Log::trace("FakeEGL", "eglSwapBuffers");
#ifdef USE_IMGUI
    ImGuiUIDrawFrame((GameWindow *)surface);
#endif
    ((GameWindow *)surface)->swapBuffers();
    return EGL_TRUE;
}

MCPE_CLIENT_GUEST_ABI EGLBoolean eglSwapInterval(EGLDisplay display, EGLint interval) {
    //((GameWindow *)currentDrawSurface)->setSwapInterval(interval);
    return EGL_TRUE;
}

MCPE_CLIENT_GUEST_ABI EGLBoolean eglQuerySurface(EGLDisplay display, EGLSurface surface, EGLint attribute, EGLint *value) {
    if(attribute == EGL_WIDTH || attribute == EGL_HEIGHT) {
        int w, h;
        ((GameWindow *)surface)->getWindowSize(w, h);
        *value = (attribute == EGL_WIDTH ? w : h - Settings::menubarsize.load());
        return EGL_TRUE;
    }
    Log::warn("FakeEGL", "eglQuerySurface %x", attribute);
    return EGL_TRUE;
}

void *eglGetProcAddress(const char *name) {
    return hostProcAddrFn ? hostProcAddrFn(name) : nullptr;
}

void *eglGetProcAddressForGuest(const char *name) {
    if(name == nullptr)
        return nullptr;
    auto it = guestProcOverrides.find(name);
    if(it != guestProcOverrides.end())
        return it->second;
    return resolveGuestGLSymbol(name, eglGetProcAddress(name));
}

MCPE_CLIENT_GUEST_ABI void *eglGetProcAddressGuest(const char *name) {
    return eglGetProcAddressForGuest(name);
}

// ---------------------------------------------------------------------------
// Timer query.
//
// The guest polls GL_QUERY_RESULT_AVAILABLE through glGetQueryObjectivEXT -
// it is the only timer-query entry point it resolves through
// eglGetProcAddress, and the client log shows the host cannot provide it:
//
//   Warn [FakeEGL] Guest GL symbol glGetQueryObjectivEXT is not provided by
//   the host OpenGL context
//
// Desktop GL has the core entry points only (glGetQueryObjectiv and
// friends), so the generic ES3 forwarder degraded the EXT symbol into a
// no-op trampoline. The poll then never saw the query as complete, the
// guest's frame timer consumer loop spun on it, and the game stopped at the
// 39% loading bar with the CPU pinned.
//
// The aliases below point every timer-query name the guest can ask for at
// the host's core implementation. When the host has no core entry point
// either, the alias reports the query as complete instead of spinning, so
// the port can never be worse than the no-op it replaces.
// ---------------------------------------------------------------------------

namespace {

constexpr unsigned int kGlQueryResult = 0x8866;
constexpr unsigned int kGlQueryResultAvailable = 0x8867;

// Host entry points, resolved on first use: the GL context has to be current
// when the pointer is taken.
struct HostTimerQuery {
    void (*getQueryObjectiv)(unsigned int, unsigned int, int *) = nullptr;
    void (*getQueryObjectuiv)(unsigned int, unsigned int, unsigned int *) = nullptr;
    void (*getQueryObjectui64v)(unsigned int, unsigned int, unsigned long long *) = nullptr;
    void (*queryCounter)(unsigned int, unsigned int) = nullptr;
};

HostTimerQuery &hostTimerQuery() {
    static HostTimerQuery table;
    if(table.getQueryObjectiv == nullptr) {
        if(auto fn = reinterpret_cast<void (*)(unsigned int, unsigned int, int *)>(hostProcAddrFn("glGetQueryObjectiv")))
            table.getQueryObjectiv = fn;
    }
    if(table.getQueryObjectuiv == nullptr) {
        if(auto fn = reinterpret_cast<void (*)(unsigned int, unsigned int, unsigned int *)>(hostProcAddrFn("glGetQueryObjectuiv")))
            table.getQueryObjectuiv = fn;
    }
    if(table.getQueryObjectui64v == nullptr) {
        if(auto fn = reinterpret_cast<void (*)(unsigned int, unsigned int, unsigned long long *)>(hostProcAddrFn("glGetQueryObjectui64v")))
            table.getQueryObjectui64v = fn;
    }
    if(table.queryCounter == nullptr) {
        if(auto fn = reinterpret_cast<void (*)(unsigned int, unsigned int)>(hostProcAddrFn("glQueryCounter")))
            table.queryCounter = fn;
    }
    return table;
}

// Monotonic nanosecond counter, used when the host cannot answer a timer
// query at all: the guest only needs a plausible elapsed time, and a stalled
// poll is much worse than an approximate one.
unsigned long long syntheticTimerNanos() {
    static auto start = std::chrono::steady_clock::now();
    return (unsigned long long)std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count();
}

unsigned int timerQueryPollCount = 0;

void noteTimerQueryPoll(const char *name, unsigned int id, unsigned int pname, long long value) {
    if(++timerQueryPollCount <= 4)
        Log::info("FakeEGL", "timer query: %s id=%u pname=0x%x value=%lld (poll #%u)", name, id, pname, value, timerQueryPollCount);
}

}  // namespace

// The guest reads the result of a timer query through glGetQueryObjectivEXT.
// It is aliased onto the host's core glGetQueryObjectiv, which understands
// the same enums (GL_QUERY_RESULT / GL_QUERY_RESULT_AVAILABLE).
void *makeGetQueryObjectivEXT() {
    return (void *)+[](unsigned int id, unsigned int pname, int *params) MCPE_CLIENT_GUEST_ABI {
        auto &host = hostTimerQuery();
        if(host.getQueryObjectiv != nullptr) {
            host.getQueryObjectiv(id, pname, params);
            if(params != nullptr)
                noteTimerQueryPoll("glGetQueryObjectivEXT", id, pname, *params);
            return;
        }
        // No host entry point: answer the poll instead of leaving the guest
        // waiting for a result that will never arrive.
        if(params == nullptr)
            return;
        if(pname == kGlQueryResultAvailable)
            *params = 1;
        else if(pname == kGlQueryResult)
            *params = (int)(syntheticTimerNanos() & 0x7fffffff);
        noteTimerQueryPoll("glGetQueryObjectivEXT", id, pname, *params);
    };
}

void *makeGetQueryObjectui64vEXT() {
    return (void *)+[](unsigned int id, unsigned int pname, unsigned long long *params) MCPE_CLIENT_GUEST_ABI {
        auto &host = hostTimerQuery();
        if(host.getQueryObjectui64v != nullptr) {
            host.getQueryObjectui64v(id, pname, params);
            if(params != nullptr)
                noteTimerQueryPoll("glGetQueryObjectui64vEXT", id, pname, (long long)*params);
            return;
        }
        if(params == nullptr)
            return;
        if(pname == kGlQueryResultAvailable)
            *params = 1;
        else if(pname == kGlQueryResult)
            *params = syntheticTimerNanos();
        noteTimerQueryPoll("glGetQueryObjectui64vEXT", id, pname, (long long)*params);
    };
}

void *makeGetQueryObjectuivEXT() {
    return (void *)+[](unsigned int id, unsigned int pname, unsigned int *params) MCPE_CLIENT_GUEST_ABI {
        auto &host = hostTimerQuery();
        if(host.getQueryObjectuiv != nullptr) {
            host.getQueryObjectuiv(id, pname, params);
            if(params != nullptr)
                noteTimerQueryPoll("glGetQueryObjectuivEXT", id, pname, (long long)*params);
            return;
        }
        if(params == nullptr)
            return;
        if(pname == kGlQueryResultAvailable)
            *params = 1;
        else if(pname == kGlQueryResult)
            *params = (unsigned int)(syntheticTimerNanos() & 0xffffffff);
        noteTimerQueryPoll("glGetQueryObjectuivEXT", id, pname, (long long)*params);
    };
}

void *makeQueryCounterEXT() {
    return (void *)+[](unsigned int id, unsigned int target) MCPE_CLIENT_GUEST_ABI {
        auto &host = hostTimerQuery();
        if(host.queryCounter != nullptr) {
            host.queryCounter(id, target);
            return;
        }
        // No host counter: the query is reported as complete by the getters
        // above, so the guest never waits on it.
    };
}

// The core names are aliased as well: the guest ships both spellings and
// asks for whichever its own loader picks.
void *makeGetQueryObjectiv() {
    return makeGetQueryObjectivEXT();
}

void *makeGetQueryObjectuiv() {
    return makeGetQueryObjectuivEXT();
}

void *makeGetQueryObjectui64v() {
    return makeGetQueryObjectui64vEXT();
}

void *makeQueryCounter() {
    return makeQueryCounterEXT();
}

}  // namespace fake_egl

bool FakeEGL::enableTexturePatch = false;

bool FakeEGL::timerQueryAliasEnabled() {
    // Default on. MCPELAUNCHER_GL_QUERY_ALIAS=0 turns the alias off, which
    // restores the no-op trampoline the guest used to spin on, so the A/B
    // runs on a single binary.
    const char *value = std::getenv("MCPELAUNCHER_GL_QUERY_ALIAS");
    if(value == nullptr)
        return true;
    std::string text(value);
    for(auto &c : text)
        c = (char)std::tolower((unsigned char)c);
    return !(text == "0" || text == "off" || text == "false" || text == "no");
}

void FakeEGL::setProcAddrFunction(void *(*fn)(const char *)) {
    fake_egl::hostProcAddrFn = fn;
}

void FakeEGL::addSwapBuffersCallback(void *user, void (MCPE_CLIENT_GUEST_ABI *callback)(void *user, EGLDisplay display, EGLSurface surface)) {
    swapBuffersCallbacksLock.lock();
    swapBuffersCallbacks.emplace_back(SwapBuffersCallback{.user = user, .callback = callback});
    swapBuffersCallbacksLock.unlock();
}

void FakeEGL::installLibrary() {
    std::unordered_map<std::string, void *> syms;
    syms["eglInitialize"] = (void *)fake_egl::eglInitialize;
    syms["eglTerminate"] = (void *)fake_egl::eglTerminate;
    syms["eglGetError"] = (void *)fake_egl::eglGetError;
    syms["eglQueryString"] = (void *)fake_egl::eglQueryString;
    syms["eglGetDisplay"] = (void *)fake_egl::eglGetDisplay;
    syms["eglGetCurrentDisplay"] = (void *)fake_egl::eglGetCurrentDisplay;
    syms["eglGetCurrentContext"] = (void *)fake_egl::eglGetCurrentContext;
    syms["eglChooseConfig"] = (void *)fake_egl::eglChooseConfig;
    syms["eglGetConfigAttrib"] = (void *)fake_egl::eglGetConfigAttrib;
    syms["eglCreateWindowSurface"] = (void *)fake_egl::eglCreateWindowSurface;
    syms["eglDestroySurface"] = (void *)fake_egl::eglDestroySurface;
    syms["eglCreateContext"] = (void *)fake_egl::eglCreateContext;
    syms["eglDestroyContext"] = (void *)fake_egl::eglDestroyContext;
    syms["eglMakeCurrent"] = (void *)fake_egl::eglMakeCurrent;
    syms["eglSwapBuffers"] = (void *)fake_egl::eglSwapBuffers;
    syms["eglSwapInterval"] = (void *)fake_egl::eglSwapInterval;
    syms["eglQuerySurface"] = (void *)fake_egl::eglQuerySurface;
    syms["eglGetProcAddress"] = (void *)fake_egl::eglGetProcAddressGuest;
    syms["eglWaitClient"] = (void *)+[]() MCPE_CLIENT_GUEST_ABI -> EGLBoolean {
        return EGL_TRUE;
    };
    linker::load_library("libEGL.so", syms);
}

void FakeEGL::setupGLOverrides() {
#ifdef USE_ARMHF_SUPPORT
    ArmhfSupport::install(fake_egl::guestProcOverrides);
#endif
    // fake_egl::guestProcOverrides["glViewport"] = (void *)+[](int x,
    // int y,
    // int width,
    // int height) {
    //     ((void (*)(int x,
    // int y,
    // int width,
    // int height))(fake_egl::hostProcAddrFn("glViewport")))(x, y, width, height);

    // };
    // MESA 23.1 blackscreen Workaround Start for 1.18.30+, bgfy will disable the extension and the game works
    fake_egl::guestProcOverrides["glDrawElementsInstancedOES"] = nullptr;
    fake_egl::guestProcOverrides["glDrawArraysInstancedOES"] = nullptr;
    fake_egl::guestProcOverrides["glVertexAttribDivisorOES"] = nullptr;
    // MESA 23.1 blackscreen Workaround End
    fake_egl::guestProcOverrides["glInvalidateFramebuffer"] = (void *)+[]() MCPE_CLIENT_GUEST_ABI {};  // Stub for a NVIDIA bug
    // Timer query: alias the EXT and core spellings onto the host's core
    // timer-query implementation. Without this the EXT spelling resolves to a
    // no-op trampoline and the guest spins on GL_QUERY_RESULT_AVAILABLE for
    // ever (the 39% loading stall).
    //
    // MCPELAUNCHER_GL_QUERY_ALIAS=0 keeps the old no-op behaviour, so the
    // A/B can be run on one binary.
    if(FakeEGL::timerQueryAliasEnabled()) {
        fake_egl::guestProcOverrides["glGetQueryObjectivEXT"] = fake_egl::makeGetQueryObjectivEXT();
        fake_egl::guestProcOverrides["glGetQueryObjectui64vEXT"] = fake_egl::makeGetQueryObjectui64vEXT();
        fake_egl::guestProcOverrides["glGetQueryObjectuivEXT"] = fake_egl::makeGetQueryObjectuivEXT();
        fake_egl::guestProcOverrides["glQueryCounterEXT"] = fake_egl::makeQueryCounterEXT();
        fake_egl::guestProcOverrides["glGetQueryObjectiv"] = fake_egl::makeGetQueryObjectiv();
        fake_egl::guestProcOverrides["glGetQueryObjectuiv"] = fake_egl::makeGetQueryObjectuiv();
        fake_egl::guestProcOverrides["glGetQueryObjectui64v"] = fake_egl::makeGetQueryObjectui64v();
        fake_egl::guestProcOverrides["glQueryCounter"] = fake_egl::makeQueryCounter();
    }
    if(FakeEGL::enableTexturePatch) {
        // Minecraft Intel/Amd Texture Bug 1.16.210-1.17.2 and beyond
        // This patch reduces the visual glitch of blocks, does not work with high resolution textures
        // TODO improve Bugdetection
        fake_egl::guestProcOverrides["glTexSubImage2D"] = (void *)+[](unsigned int target, int level, int xoffset, int yoffset, int width, int height, unsigned int format, unsigned int type, const void *data) MCPE_CLIENT_GUEST_ABI {
            if(width == 1024 && height == 1024) {
                size_t z = 0;
                for(long long y = 0; y < height; ++y) {
                    if(*((int32_t *)data + 987 + y * width) == *((int32_t *)data + 988 + y * width) && *((int32_t *)data + 988 + y * width) == *((int32_t *)data + 989 + y * width) && *((int32_t *)data + 989 + y * width) == *((int32_t *)data + 990 + y * width) && *((int32_t *)data + 990 + y * width) != *((int32_t *)data + 991 + y * width)) {
                        z++;
                    }
                }
                if(z >= 64) {
                    for(long long y = 0; y < 32; ++y) {
                        memmove((char *)data + y * width * 4 + 32 * 4, (char *)data + y * width * 4 + 31 * 4, width * 4 - 32 * 4);
                    }
                    for(long long y = height - 2; y >= 31; --y) {
                        memcpy((char *)data + (y + 1) * width * 4 + 32 * 4, (char *)data + y * width * 4 + 31 * 4, width * 4 - 32 * 4);
                        memcpy((char *)data + (y + 1) * width * 4, (char *)data + y * width * 4, 32 * 4);
                    }
                }
            }
            if(width == 2048 && height == 1024) {
                if(*((int32_t *)data + 989 + 1024) == *((int32_t *)data + 990 + 1024) && *((int32_t *)data + 990 + 1024) != *((int32_t *)data + 991 + 1024)) {
                    for(long long y = 0; y < 32; ++y) {
                        memmove((char *)data + y * width * 4 + 32 * 4, (char *)data + y * width * 4 + 31 * 4, width * 4 - 32 * 4);
                    }
                    for(long long y = height - 2; y >= 31; --y) {
                        memcpy((char *)data + (y + 1) * width * 4 + 32 * 4, (char *)data + y * width * 4 + 31 * 4, width * 4 - 32 * 4);
                        memcpy((char *)data + (y + 1) * width * 4, (char *)data + y * width * 4, 32 * 4);
                    }
                }
            }

            if(width == 512 && height == 512) {
                size_t uscore = 0;
                size_t itemscorea = 0, itemscoreb = 0, itemscorec = 0, itemscored = 0;
                for(int y = 0; y < height; ++y) {
                    if(*((uint32_t *)data + y * width + 511 - 14) != 0) {
                        ++itemscorea;
                    }
                    if(*((uint32_t *)data + y * width + 511 - 13) != 0) {
                        ++itemscoreb;
                    }
                    if(*((uint32_t *)data + y * width + 511 - 12) != 0) {
                        ++itemscorec;
                    }
                    if(*((uint32_t *)data + y * width + 511 - 11) == 0) {
                        ++itemscored;
                    }
                }
                for(int x = 0; x < width; ++x) {
                    if(*((uint32_t *)data + 1 * width + x) != 0) {
                        ++uscore;
                    }
                }
                size_t z = 0;
                for(long long y = 0; y < height; ++y) {
                    if(*((int32_t *)data + 511 - 20 + y * width) == *((int32_t *)data + 511 - 19 + y * width) && *((int32_t *)data + 511 - 19 + y * width) == *((int32_t *)data + 511 - 18 + y * width) && *((int32_t *)data + 511 - 18 + y * width) == *((int32_t *)data + 511 - 17 + y * width) && *((int32_t *)data + 511 - 17 + y * width) != *((int32_t *)data + 511 - 16 + y * width)) {
                        z++;
                    }
                }
                if(z >= 64 || (itemscorea > 64 && itemscoreb > 64 && itemscorec > 64 && itemscored > 64)) {
                    if(z >= 64 || uscore < 16) {
                        for(long long y = 0; y < 16; ++y) {
                            memmove((char *)data + y * width * 4 + 16 * 4, (char *)data + y * width * 4 + 15 * 4, width * 4 - 16 * 4);
                        }
                    } else {
                        for(long long y = 15; y >= 0; --y) {
                            memcpy((char *)data + (y + 1) * width * 4 + 16 * 4, (char *)data + y * width * 4 + 15 * 4, width * 4 - 16 * 4);
                        }
                    }
                    if(z >= 64) {
                        for(long long y = height - 2; y >= 16; --y) {
                            memcpy((char *)data + (y + 1) * width * 4 + 16 * 4, (char *)data + y * width * 4 + 15 * 4, width * 4 - 16 * 4);
                            memcpy((char *)data + (y + 1) * width * 4, (char *)data + y * width * 4, 16 * 4);
                        }
                    } else {
                        for(long long y = height - 2; y >= 16; --y) {
                            memcpy((char *)data + (y + 1) * width * 4 + 4, (char *)data + y * width * 4 + 0, width * 4 - 4);
                        }
                    }
                }
            }
            ((void (*)(unsigned int target, int level, int xoffset, int yoffset, int width, int height, unsigned int format, unsigned int type, const void *data))(fake_egl::hostProcAddrFn("glTexSubImage2D")))(target, level, xoffset, yoffset, width, height, format, type, data);
        };
    }
    GLCorePatch::installGL(fake_egl::guestProcOverrides, fake_egl::eglGetProcAddress);
}
