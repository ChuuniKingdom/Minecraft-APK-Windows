#include "guest_gl.h"
#include "guest_abi.h"
#include "glad/glad.h"
#include <minecraft/imported/glesv2_symbols.h>
#include <cstring>
#include <log.h>

#if defined(_WIN32) && defined(__x86_64__)
namespace {

// Each imported symbol gets a distinct tag and therefore a distinct host slot.
// The typed invoke function converts both integer/pointer and floating-point
// argument placement from Android SysV to the host's Win64 convention.
template <typename Tag, typename Fn>
struct GuestGLForwarder;

template <typename Tag, typename R, typename... Args>
struct GuestGLForwarder<Tag, R (*)(Args...)> {
    inline static R (*host)(Args...) = nullptr;

    static void *bind(R (*fn)(Args...)) {
        host = fn;
        return reinterpret_cast<void *>(&invoke);
    }

    static R MCPE_CLIENT_GUEST_ABI invoke(Args... args) {
        return host(args...);
    }
};

// glad has no variables with the non-suffixed names of these two legacy entry
// points. These declarations are used only by unevaluated decltype expressions.
extern PFNGLFOGXOESPROC glad_glFogx;
extern PFNGLORTHOFOESPROC glad_glOrthof;

#define MCPELAUNCHER_DECLARE_GL_TAG(name) struct name##GuestTag;
MCPELAUNCHER_GLES2_FOR_EACH_SYMBOL(MCPELAUNCHER_DECLARE_GL_TAG)
#undef MCPELAUNCHER_DECLARE_GL_TAG

void *bindKnownGLSymbol(const char *symbolName, void *host) {
#define MCPELAUNCHER_BIND_GL(name)                                             \
    if(std::strcmp(symbolName, #name) == 0) {                                  \
        using Fn = decltype(glad_##name);                                      \
        return GuestGLForwarder<name##GuestTag, Fn>::bind(                     \
            reinterpret_cast<Fn>(host));                                       \
    }
    MCPELAUNCHER_GLES2_FOR_EACH_SYMBOL(MCPELAUNCHER_BIND_GL)
#undef MCPELAUNCHER_BIND_GL
    return nullptr;
}

}  // namespace
#endif

namespace fake_egl {

void *resolveGuestGLSymbol(const char *name, void *host) {
    if(name == nullptr || host == nullptr)
        return nullptr;
#if defined(_WIN32) && defined(__x86_64__)
    if(auto *wrapped = bindKnownGLSymbol(name, host))
        return wrapped;
    Log::warn("FakeEGL", "No SysV forwarder for guest GL symbol %s", name);
    // A raw Win64 pointer would corrupt guest arguments/registers. Fail the
    // symbol lookup explicitly instead of crashing later in unrelated code.
    return nullptr;
#else
    return host;
#endif
}

}  // namespace fake_egl
