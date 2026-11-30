#pragma once

static const char* egl_symbols[] = {
        "eglGetCurrentDisplay",
        "eglChooseConfig",
        "eglGetError",
        "eglCreateWindowSurface",
        "eglGetConfigAttrib",
        "eglCreateContext",
        "eglDestroySurface",
        "eglSwapBuffers",
        "eglMakeCurrent",
        "eglDestroyContext",
        "eglTerminate",
        "eglGetDisplay",
        "eglInitialize",
        "eglQuerySurface",
        "eglSwapInterval",
        "eglQueryString",
        // libminecraftpe.so imports these two as GLOBAL (not weak), so the
        // loader cannot fall back to a null binding for them. The product
        // client already exports both from mcpelauncher-client/src/fake_egl.cpp
        // (fake_egl::eglGetProcAddressGuest and a lambda for eglWaitClient);
        // this list is what the probes use to register the virtual libEGL.so.
        "eglGetProcAddress",
        "eglWaitClient",
        nullptr
};