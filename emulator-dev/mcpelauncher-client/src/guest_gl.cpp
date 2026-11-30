#include "guest_gl.h"
#include "guest_abi.h"
#include "fake_egl.h"
#include "glad/glad.h"
#include <minecraft/imported/glesv2_symbols.h>
#include <cstring>
#include <string>
#include <log.h>
#include <type_traits>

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

// Same as above, but the host entry point is optional. The guest resolves
// core ES3 functions through eglGetProcAddress and calls them without a null
// check, so handing out a trampoline that degrades to a no-op is safer than
// handing out NULL.
template <typename Tag, typename Fn>
struct GuestGLOptionalForwarder;

template <typename Tag, typename R, typename... Args>
struct GuestGLOptionalForwarder<Tag, R (*)(Args...)> {
    inline static R (*host)(Args...) = nullptr;
    inline static const char *symbolName = "";
    inline static bool warned = false;

    static void *bind(R (*fn)(Args...), const char *name) {
        host = fn;
        symbolName = name;
        return reinterpret_cast<void *>(&invoke);
    }

    static R MCPE_CLIENT_GUEST_ABI invoke(Args... args) {
        if(host == nullptr) {
            if(!warned) {
                warned = true;
                Log::warn("FakeEGL",
                          "Guest GL symbol %s is not provided by the host OpenGL context",
                          symbolName);
            }
            if constexpr(std::is_void_v<R>) {
                return;
            } else {
                return R();
            }
        }
        return host(args...);
    }
};

// glad has no variables with the non-suffixed names of these two legacy entry
// points. These declarations are used only by unevaluated decltype expressions.
extern PFNGLFOGXOESPROC glad_glFogx;
extern PFNGLORTHOFOESPROC glad_glOrthof;

// ---------------------------------------------------------------------------
// Shader compile observer (NIMBUS, additive measurement).
//
// Symptom being explained: the guest creates the game window and reaches
// "MinecraftGame::init", but the client area stays a uniform blank and the
// process dies with an access violation a few seconds later.
//
// The guest is an OpenGL ES 3.0 application (RenderDragon). On the Windows
// port the host context is desktop GL, so the guest's "#version 300 es"
// shaders are handed to a desktop GLSL compiler, which rejects them. None of
// that is visible in the log, because the guest only asks for the status with
// glGetShaderiv and then carries on.
//
// This observer forwards the guest's shader calls unchanged and adds the
// diagnostics that are missing: the version line of every shader source, and
// the driver's compile/link info log for every program that fails.
// ---------------------------------------------------------------------------

// The member names are prefixed with "host" on purpose: glad.h defines
// macros like "#define glShaderSource glad_glShaderSource", so a bare
// "glShaderSource" in this file would silently become glad's loader variable.
struct ShaderObserverHost {
    inline static void (*hostShaderSource)(GLuint, GLsizei, const GLchar *const *, const GLint *) = nullptr;
    inline static void (*hostCompileShader)(GLuint) = nullptr;
    inline static void (*hostGetShaderiv)(GLuint, GLenum, GLint *) = nullptr;
    inline static void (*hostGetShaderInfoLog)(GLuint, GLsizei, GLsizei *, GLchar *) = nullptr;
    inline static void (*hostLinkProgram)(GLuint) = nullptr;
    inline static void (*hostGetProgramiv)(GLuint, GLenum, GLint *) = nullptr;
    inline static void (*hostGetProgramInfoLog)(GLuint, GLsizei, GLsizei *, GLchar *) = nullptr;

    // The auxiliary getters are resolved on demand: the guest may compile a
    // shader before it ever asks for glGetShaderiv, and the observer needs the
    // status right after the compile.
    static void ensure() {
        if(hostGetShaderiv != nullptr)
            return;
        hostGetShaderiv = reinterpret_cast<void (*)(GLuint, GLenum, GLint *)>(
                fake_egl::eglGetProcAddress("glGetShaderiv"));
        hostGetShaderInfoLog = reinterpret_cast<void (*)(GLuint, GLsizei, GLsizei *, GLchar *)>(
                fake_egl::eglGetProcAddress("glGetShaderInfoLog"));
        hostGetProgramiv = reinterpret_cast<void (*)(GLuint, GLenum, GLint *)>(
                fake_egl::eglGetProcAddress("glGetProgramiv"));
        hostGetProgramInfoLog = reinterpret_cast<void (*)(GLuint, GLsizei, GLsizei *, GLchar *)>(
                fake_egl::eglGetProcAddress("glGetProgramInfoLog"));
    }
};

struct ShaderObserver {
    static unsigned int shaders;
    static unsigned int programs;
    static unsigned int compileFailures;
    static unsigned int linkFailures;

    // First two lines of a shader source, trimmed. Enough to identify the
    // GLSL dialect without flooding the log with full sources.
    static std::string head(const char *src) {
        std::string out;
        if(src == nullptr)
            return "<null>";
        for(int line = 0; line < 2; line++) {
            const char *end = src;
            while(*end != '\0' && *end != '\n')
                end++;
            out.append(src, end - src);
            if(*end == '\0')
                break;
            out.append(" | ");
            src = end + 1;
        }
        if(out.size() > 200)
            out.resize(200);
        return out;
    }

    static std::string infoLog(void (*getLog)(GLuint, GLsizei, GLsizei *, GLchar *), GLuint id) {
        if(getLog == nullptr)
            return "<no info log>";
        GLchar buf[1024];
        GLsizei written = 0;
        buf[0] = '\0';
        getLog(id, (GLsizei)sizeof(buf) - 1, &written, buf);
        if(written < 0 || written >= (GLsizei)sizeof(buf))
            written = (GLsizei)sizeof(buf) - 1;
        buf[written] = '\0';
        std::string s(buf);
        if(s.size() > 400)
            s.resize(400);
        return s;
    }
};

unsigned int ShaderObserver::shaders = 0;
unsigned int ShaderObserver::programs = 0;
unsigned int ShaderObserver::compileFailures = 0;
unsigned int ShaderObserver::linkFailures = 0;

void MCPE_CLIENT_GUEST_ABI observerShaderSource(GLuint shader, GLsizei count, const GLchar *const *string, const GLint *length) {
    ShaderObserver::shaders++;
    if(ShaderObserver::shaders <= 64) {
        const char *first = (count > 0 && string != nullptr) ? string[0] : nullptr;
        Log::info("FakeEGL", "guest shader #%u source: %s", ShaderObserver::shaders,
                  ShaderObserver::head(first).c_str());
    }
    if(ShaderObserverHost::hostShaderSource != nullptr)
        ShaderObserverHost::hostShaderSource(shader, count, string, length);
}

void MCPE_CLIENT_GUEST_ABI observerCompileShader(GLuint shader) {
    ShaderObserverHost::ensure();
    if(ShaderObserverHost::hostCompileShader == nullptr)
        return;
    ShaderObserverHost::hostCompileShader(shader);
    if(ShaderObserverHost::hostGetShaderiv == nullptr)
        return;
    GLint status = 0;
    ShaderObserverHost::hostGetShaderiv(shader, 0x8B81 /* GL_COMPILE_STATUS */, &status);
    if(status == 0) {
        ShaderObserver::compileFailures++;
        Log::warn("FakeEGL", "guest shader #%u FAILED to compile: %s", shader,
                  ShaderObserver::infoLog(ShaderObserverHost::hostGetShaderInfoLog, shader).c_str());
    }
}

void MCPE_CLIENT_GUEST_ABI observerLinkProgram(GLuint program) {
    ShaderObserver::programs++;
    ShaderObserverHost::ensure();
    if(ShaderObserverHost::hostLinkProgram == nullptr)
        return;
    ShaderObserverHost::hostLinkProgram(program);
    if(ShaderObserverHost::hostGetProgramiv == nullptr)
        return;
    GLint status = 0;
    ShaderObserverHost::hostGetProgramiv(program, 0x8B82 /* GL_LINK_STATUS */, &status);
    if(status == 0) {
        ShaderObserver::linkFailures++;
        Log::warn("FakeEGL", "guest program #%u FAILED to link: %s", program,
                  ShaderObserver::infoLog(ShaderObserverHost::hostGetProgramInfoLog, program).c_str());
    }
}

// Guest-ABI trampolines for the observed entry points.
template <typename Tag, typename Fn>
struct GuestGLObserverForwarder;

template <typename Tag, typename R, typename... Args>
struct GuestGLObserverForwarder<Tag, R (*)(Args...)> {
    inline static R (*host)(Args...) = nullptr;
    inline static R (*MCPE_CLIENT_GUEST_ABI trampoline)(Args...) = nullptr;

    static void *bind(R (*fn)(Args...), R (*MCPE_CLIENT_GUEST_ABI tramp)(Args...)) {
        host = fn;
        trampoline = tramp;
        return reinterpret_cast<void *>(&invoke);
    }

    static R MCPE_CLIENT_GUEST_ABI invoke(Args... args) {
        return trampoline(args...);
    }
};

struct observerShaderSourceTag;
struct observerCompileShaderTag;
struct observerLinkProgramTag;

void *bindObserverSymbol(const char *symbolName, void *host) {
    if(host == nullptr)
        return nullptr;
    if(std::strcmp(symbolName, "glShaderSource") == 0) {
        using Fn = void (*)(GLuint, GLsizei, const GLchar *const *, const GLint *);
        ShaderObserverHost::hostShaderSource = reinterpret_cast<Fn>(host);
        return GuestGLObserverForwarder<observerShaderSourceTag, Fn>::bind(
                reinterpret_cast<Fn>(host), &observerShaderSource);
    }
    if(std::strcmp(symbolName, "glCompileShader") == 0) {
        using Fn = void (*)(GLuint);
        ShaderObserverHost::hostCompileShader = reinterpret_cast<Fn>(host);
        return GuestGLObserverForwarder<observerCompileShaderTag, Fn>::bind(
                reinterpret_cast<Fn>(host), &observerCompileShader);
    }
    if(std::strcmp(symbolName, "glLinkProgram") == 0) {
        using Fn = void (*)(GLuint);
        ShaderObserverHost::hostLinkProgram = reinterpret_cast<Fn>(host);
        return GuestGLObserverForwarder<observerLinkProgramTag, Fn>::bind(
                reinterpret_cast<Fn>(host), &observerLinkProgram);
    }
    return nullptr;
}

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

// ---------------------------------------------------------------------------
// GLES3 / ES3.1 entry points.
//
// The guest resolves these through eglGetProcAddress, but the GLES2 symbol
// table (minecraft-imported-symbols/include/minecraft/imported/glesv2_symbols.h)
// only carries the 166 entry points that the GLES2 loader declares. Every
// GLES3 function therefore used to resolve to NULL, and a guest that calls
// such a pointer without a null check aborts.
//
// The signatures are spelled out here, following the Khronos registry: the
// desktop GL declaration (glext.h) and the OpenGL ES 3.1/3.2 declaration
// agree for every name below, so one forwarder is correct for both the host
// context and the guest. glad.h carries the same declarations and is the
// reference the list is checked against by
// emulator-dev/phoenix-workspace/cmd11/check_gles3_sigs.py
//
// The list is the set that the guest actually asked for, measured from the
// run log. Parameter names are omitted so that the list can be used both as a
// function pointer type and as a forwarding call.
//
// A raw host pointer cannot be handed to the guest: Android x86_64 uses the
// SysV ABI (integer arguments in RDI/RSI/RDX/RCX/R8/R9) while the host is
// Win64 (RCX/RDX/R8/R9), and from the fifth integer argument on the stack
// layout differs as well. Each function therefore gets its own typed
// forwarder whose invoke() is declared with the guest ABI, so the compiler
// performs the register/stack shuffle.
// ---------------------------------------------------------------------------

#define MCPELAUNCHER_GLES3_FOR_EACH_SYMBOL(X)                                                                    \
    X(glVertexAttribIPointer, void, (GLuint, GLint, GLenum, GLsizei, const void *))                            \
    X(glGetInternalformativ, void, (GLenum, GLenum, GLenum, GLsizei, GLint *))                                  \
    X(glGetInternalformati64v, void, (GLenum, GLenum, GLenum, GLsizei, GLint64 *))                              \
    X(glPointSize, void, (GLfloat))                                                                              \
    X(glPolygonMode, void, (GLenum, GLenum))                                                                     \
    X(glCopyImageSubDataEXT, void, (GLuint, GLenum, GLint, GLint, GLint, GLint, GLuint, GLenum, GLint, GLint, GLint, GLint, GLsizei, GLsizei, GLsizei))     \
    X(glDebugMessageControl, void, (GLenum, GLenum, GLenum, GLsizei, const GLuint *, GLboolean))                  \
    X(glDebugMessageInsert, void, (GLenum, GLenum, GLuint, GLenum, GLsizei, const GLchar *))                     \
    X(glDebugMessageCallback, void, (GLDEBUGPROC, const void *))                                                 \
    X(glGetDebugMessageLog, GLuint, (GLuint, GLsizei, GLenum *, GLenum *, GLuint *, GLenum *, GLsizei *, GLchar *)) \
    X(glGetCompressedTexImage, void, (GLenum, GLint, void *))                                           \
    X(glGetTexImage, void, (GLenum, GLint, GLenum, GLenum, void *))                                              \
    X(glClearBufferiv, void, (GLenum, GLint, const GLint *))                                                     \
    X(glClearBufferuiv, void, (GLenum, GLint, const GLuint *))                                                    \
    X(glClearBufferfv, void, (GLenum, GLint, const GLfloat *))                                                   \
    X(glClearBufferfi, void, (GLenum, GLint, GLfloat, GLint))                                                    \
    X(glPopDebugGroup, void, ())                                                                                 \
    X(glPushDebugGroup, void, (GLenum, GLuint, GLsizei, const GLchar *))                                         \
    X(glTexImage3D, void, (GLenum, GLint, GLint, GLsizei, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) \
    X(glTexSubImage3D, void, (GLenum, GLint, GLint, GLint, GLint, GLsizei, GLsizei, GLsizei, GLenum, GLenum, const void *)) \
    X(glCompressedTexImage3D, void, (GLenum, GLint, GLenum, GLsizei, GLsizei, GLsizei, GLint, GLsizei, const void *)) \
    X(glCompressedTexSubImage3D, void, (GLenum, GLint, GLint, GLint, GLint, GLsizei, GLsizei, GLsizei, GLenum, GLsizei, const void *)) \
    X(glTexStorage2D, void, (GLenum, GLsizei, GLenum, GLsizei, GLsizei))                                        \
    X(glTexStorage3D, void, (GLenum, GLsizei, GLenum, GLsizei, GLsizei, GLsizei))                                \
    X(glTexImage2DMultisample, void, (GLenum, GLsizei, GLenum, GLsizei, GLsizei, GLboolean))                    \
    X(glTexImage3DMultisample, void, (GLenum, GLsizei, GLenum, GLsizei, GLsizei, GLsizei, GLboolean))            \
    X(glFramebufferTextureLayer, void, (GLenum, GLenum, GLuint, GLint, GLint))                                   \
    X(glObjectLabel, void, (GLenum, GLuint, GLsizei, const GLchar *))                                            \
    X(glDrawArraysIndirect, void, (GLenum, const void *))                                                        \
    X(glDrawElementsIndirect, void, (GLenum, GLenum, const void *))                                              \
    X(glMultiDrawArraysIndirect, void, (GLenum, const void *, GLsizei, GLsizei))                                 \
    X(glMultiDrawElementsIndirect, void, (GLenum, GLenum, const void *, GLsizei, GLsizei))                       \
    X(glGetProgramBinary, void, (GLuint, GLsizei, GLsizei *, GLenum *, void *))                                  \
    X(glProgramBinary, void, (GLuint, GLenum, const void *, GLsizei))                                  \
    X(glVertexAttribDivisor, void, (GLuint, GLuint))                                                             \
    X(glDrawArraysInstanced, void, (GLenum, GLint, GLsizei, GLsizei))                                            \
    X(glDrawElementsInstanced, void, (GLenum, GLsizei, GLenum, const void *, GLsizei))                           \
    X(glBindVertexArray, void, (GLuint))                                                                         \
    X(glDeleteVertexArrays, void, (GLsizei, const GLuint *))                                                     \
    X(glGenVertexArrays, void, (GLsizei, GLuint *))                                                              \
    X(glClipControl, void, (GLenum, GLenum))                                                                     \
    X(glEnablei, void, (GLenum, GLuint))                                                                         \
    X(glDisablei, void, (GLenum, GLuint))                                                                        \
    X(glBlendEquationi, void, (GLuint, GLenum))                                                                  \
    X(glBlendEquationSeparatei, void, (GLuint, GLenum, GLenum))                                                  \
    X(glBlendFunci, void, (GLuint, GLenum, GLenum))                                                              \
    X(glBlendFuncSeparatei, void, (GLuint, GLenum, GLenum, GLenum, GLenum))                                      \
    X(glDrawBuffer, void, (GLenum))                                                                              \
    X(glReadBuffer, void, (GLenum))                                                                              \
    X(glGenSamplers, void, (GLsizei, GLuint *))                                                                  \
    X(glDeleteSamplers, void, (GLsizei, const GLuint *))                                                         \
    X(glBindSampler, void, (GLuint, GLuint))                                                                     \
    X(glSamplerParameterf, void, (GLuint, GLenum, GLfloat))                                                      \
    X(glSamplerParameteri, void, (GLuint, GLenum, GLint))                                                        \
    X(glSamplerParameterfv, void, (GLuint, GLenum, const GLfloat *))                                             \
    X(glBindBufferBase, void, (GLenum, GLuint, GLuint))                                                          \
    X(glBindBufferRange, void, (GLenum, GLuint, GLuint, GLintptr, GLsizeiptr))                                   \
    X(glBindImageTexture, void, (GLuint, GLuint, GLint, GLboolean, GLint, GLenum, GLenum))                        \
    X(glGetProgramInterfaceiv, void, (GLuint, GLenum, GLenum, GLint *))                                          \
    X(glGetProgramResourceIndex, GLuint, (GLuint, GLenum, const GLchar *))                                               \
    X(glGetProgramResourceiv, void, (GLuint, GLenum, GLuint, GLsizei, const GLenum *, GLsizei, GLsizei *, GLint *))               \
    X(glGetProgramResourceName, void, (GLuint, GLenum, GLuint, GLsizei, GLsizei *, GLchar *))                    \
    X(glGetProgramResourceLocation, GLint, (GLuint, GLenum, const GLchar *))                                             \
    X(glGetProgramResourceLocationIndex, GLint, (GLuint, GLenum, const GLchar *))                                       \
    X(glMemoryBarrier, void, (GLbitfield))                                                                       \
    X(glDispatchCompute, void, (GLuint, GLuint, GLuint))                                                         \
    X(glDispatchComputeIndirect, void, (const void *))                                                           \
    X(glDrawBuffers, void, (GLsizei, const GLenum *))                                                            \
    X(glGenQueries, void, (GLsizei, GLuint *))                                                                   \
    X(glDeleteQueries, void, (GLsizei, const GLuint *))                                                          \
    X(glBeginQuery, void, (GLenum, GLuint))                                                                      \
    X(glEndQuery, void, (GLenum))                                                                                \
    X(glGetQueryObjectui64vEXT, void, (GLuint, GLenum, GLuint64 *))                                              \
    X(glQueryCounterEXT, void, (GLuint, GLenum))                                                                 \
    X(glGetInteger64v, void, (GLenum, GLint64 *))                                                                 \
    X(glGetQueryObjectivEXT, void, (GLuint, GLenum, GLint *))                                                     \
    X(glGetTranslatedShaderSourceANGLE, void, (GLuint, GLsizei, GLsizei *, GLchar *))                   \
    X(glBlitFramebufferANGLE, void, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum)) \
    X(glRenderbufferStorageMultisampleANGLE, void, (GLenum, GLsizei, GLenum, GLsizei, GLsizei))                   \
    X(glInsertEventMarker, void, (GLsizei, const GLchar *))                                                       \
    X(glPushGroupMarker, void, (GLsizei, const GLchar *))                                                         \
    X(glPopGroupMarker, void, ())                                                                                 \
    X(glFrameTerminatorGREMEDY, void, ())                                                                   \
    X(glStringMarkerGREMEDY, void, (GLsizei, const GLchar *))

// One tag per symbol, so every forwarder gets its own host slot.
#define MCPELAUNCHER_DECLARE_GLES3_TAG(name, ret, params) struct name##GuestTag;
MCPELAUNCHER_GLES3_FOR_EACH_SYMBOL(MCPELAUNCHER_DECLARE_GLES3_TAG)
#undef MCPELAUNCHER_DECLARE_GLES3_TAG

// ---------------------------------------------------------------------------
// glDebugMessageCallback is the one entry point that hands a function pointer
// back to the host. The guest's debug callback is compiled for the Android
// SysV ABI (integer arguments in RDI/RSI/RDX/RCX/R8/R9), while the host calls
// it back with the Win64 convention (RCX/RDX/R8/R9). Passing the guest's
// pointer straight through would scramble the arguments, so a Win64 thunk sits
// in between and re-issues the call with the guest ABI.
// ---------------------------------------------------------------------------

using GuestDebugMessageProc = void (MCPE_CLIENT_GUEST_ABI *)(GLenum, GLenum, GLuint, GLenum, GLsizei, const GLchar *, const void *);

GuestDebugMessageProc guestDebugMessageProc = nullptr;
PFNGLDEBUGMESSAGECALLBACKPROC glDebugMessageCallbackHost = nullptr;
bool glDebugMessageCallbackHostMissing = false;

void APIENTRY hostDebugMessageThunk(GLenum source, GLenum type, GLuint id, GLenum severity,
                                    GLsizei length, const GLchar *message, const void *userParam) {
    auto proc = guestDebugMessageProc;
    if(proc != nullptr)
        proc(source, type, id, severity, length, message, userParam);
}

void MCPE_CLIENT_GUEST_ABI glDebugMessageCallbackInvoke(GLDEBUGPROC callback, const void *userParam) {
    guestDebugMessageProc = reinterpret_cast<GuestDebugMessageProc>(callback);
    if(glDebugMessageCallbackHost == nullptr) {
        if(!glDebugMessageCallbackHostMissing) {
            glDebugMessageCallbackHostMissing = true;
            Log::warn("FakeEGL",
                      "Guest GL symbol %s is not provided by the host OpenGL context",
                      "glDebugMessageCallback");
        }
        return;
    }
    glDebugMessageCallbackHost(&hostDebugMessageThunk, userParam);
}

// Binds a GLES3 symbol. `host` may be NULL: the forwarder is still handed to
// the guest so that it never has to call through a NULL pointer, and the
// trampoline degrades to a no-op.
void *bindKnownGLES3Symbol(const char *symbolName, void *host) {
    // The debug callback entry points carry a function pointer, so they need
    // the ABI fixing thunk instead of the generic forwarder. They are handled
    // before the macro loop so the generic binder never wins.
    if(std::strcmp(symbolName, "glDebugMessageCallback") == 0 ||
       std::strcmp(symbolName, "glDebugMessageCallbackARB") == 0 ||
       std::strcmp(symbolName, "glDebugMessageCallbackKHR") == 0) {
        glDebugMessageCallbackHost = reinterpret_cast<PFNGLDEBUGMESSAGECALLBACKPROC>(host);
        return reinterpret_cast<void *>(&glDebugMessageCallbackInvoke);
    }
#define MCPELAUNCHER_BIND_GLES3(name, ret, params)                               \
    if(std::strcmp(symbolName, #name) == 0) {                                   \
        using Fn = ret (*)params;                                               \
        return GuestGLOptionalForwarder<name##GuestTag, Fn>::bind(              \
            reinterpret_cast<Fn>(host), #name);                                 \
    }
    MCPELAUNCHER_GLES3_FOR_EACH_SYMBOL(MCPELAUNCHER_BIND_GLES3)
#undef MCPELAUNCHER_BIND_GLES3
    return nullptr;
}

}  // namespace
#endif

namespace fake_egl {

void *resolveGuestGLSymbol(const char *name, void *host) {
    if(name == nullptr)
        return nullptr;
#if defined(_WIN32) && defined(__x86_64__)
    // Shader observer first: it has to wrap the guest's own entry points, so
    // it must win over the generic GLES2 forwarder for those three names.
    if(auto *observed = bindObserverSymbol(name, host))
        return observed;
    // GLES2 set: the host has to provide the function, a NULL host pointer
    // cannot be wrapped into a callable trampoline.
    if(host != nullptr) {
        if(auto *wrapped = bindKnownGLSymbol(name, host))
            return wrapped;
    }
    // GLES3 set: always wrapped, even when the host context does not expose
    // the entry point. A guest that calls a core ES3 function through a NULL
    // pointer aborts, so a no-op trampoline is the safer answer.
    if(auto *wrapped = bindKnownGLES3Symbol(name, host))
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
