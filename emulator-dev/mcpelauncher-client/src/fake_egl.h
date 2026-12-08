#pragma once
#include "guest_abi.h"
#define __ANDROID__
#include <EGL/egl.h>
#undef __ANDROID__
#ifdef USE_ARMHF_SUPPORT
#include "armhf_support.h"
#endif
#include <mutex>
#include <vector>

namespace fake_egl {

MCPE_CLIENT_GUEST_ABI EGLBoolean eglInitialize(EGLDisplay display, EGLint *major, EGLint *minor);
MCPE_CLIENT_GUEST_ABI EGLBoolean eglTerminate(EGLDisplay display);
MCPE_CLIENT_GUEST_ABI EGLint eglGetError();
MCPE_CLIENT_GUEST_ABI char const *eglQueryString(EGLDisplay display, EGLint name);
MCPE_CLIENT_GUEST_ABI EGLDisplay eglGetDisplay(EGLNativeDisplayType dp);
MCPE_CLIENT_GUEST_ABI EGLDisplay eglGetCurrentDisplay();
MCPE_CLIENT_GUEST_ABI EGLContext eglGetCurrentContext();
MCPE_CLIENT_GUEST_ABI EGLBoolean eglChooseConfig(EGLDisplay display, EGLint const *attrib_list, EGLConfig *configs, EGLint config_size, EGLint *num_config);
MCPE_CLIENT_GUEST_ABI EGLBoolean eglGetConfigAttrib(EGLDisplay display, EGLConfig config, EGLint attribute, EGLint *value);
MCPE_CLIENT_GUEST_ABI EGLSurface eglCreateWindowSurface(EGLDisplay display, EGLConfig config, EGLNativeWindowType native_window, EGLint const *attrib_list);
MCPE_CLIENT_GUEST_ABI EGLBoolean eglDestroySurface(EGLDisplay display, EGLSurface surface);
MCPE_CLIENT_GUEST_ABI EGLContext eglCreateContext(EGLDisplay display, EGLConfig config, EGLContext share_context, EGLint const *attrib_list);
MCPE_CLIENT_GUEST_ABI EGLBoolean eglDestroyContext(EGLDisplay display, EGLContext context);
MCPE_CLIENT_GUEST_ABI EGLBoolean eglMakeCurrent(EGLDisplay display, EGLSurface draw, EGLSurface read, EGLContext context);
MCPE_CLIENT_GUEST_ABI EGLBoolean eglSwapBuffers(EGLDisplay display, EGLSurface surface);
MCPE_CLIENT_GUEST_ABI EGLBoolean eglSwapInterval(EGLDisplay display, EGLint interval);
MCPE_CLIENT_GUEST_ABI EGLBoolean eglQuerySurface(EGLDisplay display, EGLSurface surface, EGLint attribute, EGLint *value);

// Raw host resolver used only by glad and host-side GL patches.
void *eglGetProcAddress(const char *name);
// Host-ABI adapter used by setupGLES2Symbols; its return values are guest-ABI
// wrappers. eglGetProcAddressGuest is the SysV export for guest resolution.
void *eglGetProcAddressForGuest(const char *name);
MCPE_CLIENT_GUEST_ABI void *eglGetProcAddressGuest(const char *name);

}  // namespace fake_egl

struct FakeEGL {
    struct SwapBuffersCallback {
        void *user;
        void (MCPE_CLIENT_GUEST_ABI *callback)(void *user, EGLDisplay display, EGLSurface surface);
    };
    static std::vector<SwapBuffersCallback> swapBuffersCallbacks;
    static std::mutex swapBuffersCallbacksLock;

    static void setProcAddrFunction(void *(*fn)(const char *));

    static void addSwapBuffersCallback(void *user, void (MCPE_CLIENT_GUEST_ABI *callback)(void *user, EGLDisplay display, EGLSurface surface));

    static void installLibrary();

    static void setupGLOverrides();

    static bool enableTexturePatch;

    // Timer query alias (EXT_timer_query -> host core timer query). Set
    // MCPELAUNCHER_GL_QUERY_ALIAS=0 to restore the old no-op behaviour.
    static bool timerQueryAliasEnabled();
};
