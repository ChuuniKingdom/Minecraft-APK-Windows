#pragma once
#include "guest_abi.h"

class SplitscreenPatch {
private:
    static void (*glScissor)(int x, int y, unsigned int w, unsigned int h);

    static void MCPE_CLIENT_GUEST_ABI setScissorRect(void*, int x, int y, unsigned int w, unsigned int h);

public:
    static void install(void* handle);

    static void onGLContextCreated();
};
