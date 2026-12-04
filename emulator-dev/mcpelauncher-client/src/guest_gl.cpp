#include "guest_gl.h"
#include "guest_abi.h"
#include "fake_egl.h"
#include "glad/glad.h"
#include <minecraft/imported/glesv2_symbols.h>
#include <cstring>
#include <string>
#include <tuple>
#include <utility>
#include <vector>
#include <exception>
#include <cstdlib>
#include <log.h>
#include <type_traits>

#if defined(_WIN32) && defined(__x86_64__)
namespace {

// ---------------------------------------------------------------------------
// Unhandled-exception reporter.
//
// An uncaught C++ exception in the host reaches std::terminate, which aborts
// the process without ever saying what went wrong: the crash log only shows
// "EXCEPTION_OTHER code=0x20474343", which is the abort itself and not the
// cause. Rethrowing the active exception inside the terminate handler makes
// the message visible.
//
// The handler is installed from a static initializer so that it is in place
// before main() runs. It does not change the outcome: after logging, the
// process aborts exactly as it did before.
// ---------------------------------------------------------------------------
struct UnhandledExceptionReporter {
    UnhandledExceptionReporter() {
        std::set_terminate([]() {
            try {
                throw;
            } catch(const std::exception &e) {
                Log::error("Main", "unhandled C++ exception: %s", e.what());
            } catch(...) {
                Log::error("Main", "unhandled C++ exception of an unknown type");
            }
            std::abort();
        });
    }
};

UnhandledExceptionReporter g_unhandledExceptionReporter;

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

// ---------------------------------------------------------------------------
// Out-parameters of a GLES3 entry point the host does not provide.
//
// The forwarder degrades to a no-op when the host context has no such entry
// point, and a no-op that leaves the out-parameters alone makes the guest read
// uninitialised memory: an uninitialised GLint for a capability query, an
// uninitialised name buffer for glGetProgramResourceName, an uninitialised id
// for glGenVertexArrays.  Every symbol that has an out-parameter is therefore
// described in the table further down, so that the no-op path can initialise
// them.
//
// The description of a symbol is two masks and one index:
//
//   * the scalar mask: the arguments that receive a single value;
//   * the buffer mask: the arguments that receive an array or a raw buffer;
//   * the capacity index: the argument that holds the number of elements (or
//     the number of bytes, for a raw buffer) the guest reserved.
//
// The masks are bit masks over the argument indices of the symbol, counted
// from 0 in its parameter list.  A capacity index of kCapTexLevel means that
// the capacity is not an argument but the size of a texture level, which the
// host has to be asked for.
// ---------------------------------------------------------------------------

constexpr size_t kNoCapacity = static_cast<size_t>(-1);
// The capacity is not an argument but the size of a texture level.
constexpr size_t kCapTexLevel = static_cast<size_t>(-2);
constexpr size_t kCapTexLevelCompressed = static_cast<size_t>(-3);

// The size of a compressed texture level.  The ES2 glad headers do not carry
// the token and the desktop headers spell it GL_TEXTURE_COMPRESSED_IMAGE_SIZE.
constexpr GLenum kGlTextureCompressedImageSize = 0x86A0;

// A texture level is never bigger than this.  A larger value means that the
// host did not answer the query, and the buffer is then left alone.
constexpr size_t kMaxGuestGLBufferBytes = 64u * 1024u * 1024u;

// Number of components of a texture format.
size_t glFormatComponentCount(GLenum format) {
    switch(format) {
    case GL_RED:
    case GL_ALPHA:
    case GL_LUMINANCE:
    case GL_DEPTH_COMPONENT:
    case GL_RED_INTEGER:
        return 1;
    case GL_RG:
    case GL_LUMINANCE_ALPHA:
    case GL_DEPTH_STENCIL:
    case GL_RG_INTEGER:
        return 2;
    case GL_RGB:
    case GL_BGR:
    case GL_RGB_INTEGER:
        return 3;
    case GL_RGBA:
    case GL_BGRA:
    case GL_RGBA_INTEGER:
        return 4;
    default:
        return 0;
    }
}

// Bytes per component of a pixel type.
size_t glTypeComponentSize(GLenum type) {
    switch(type) {
    case GL_UNSIGNED_BYTE:
    case GL_BYTE:
        return 1;
    case GL_UNSIGNED_SHORT:
    case GL_SHORT:
    case GL_HALF_FLOAT:
        return 2;
    case GL_UNSIGNED_INT:
    case GL_INT:
    case GL_FLOAT:
        return 4;
    default:
        return 0;
    }
}

// Bytes per pixel of a format and type pair.  Zero means that the pair is not
// known, and the buffer is then left alone.
size_t glFormatTypeByteSize(GLenum format, GLenum type) {
    switch(type) {
    // The packed types hold a whole pixel in one element.
    case GL_UNSIGNED_SHORT_4_4_4_4:
    case GL_UNSIGNED_SHORT_5_5_5_1:
    case GL_UNSIGNED_SHORT_5_6_5:
        return 2;
    case GL_UNSIGNED_INT_2_10_10_10_REV:
    case GL_UNSIGNED_INT_10F_11F_11F_REV:
    case GL_UNSIGNED_INT_24_8:
    case GL_UNSIGNED_INT_5_9_9_9_REV:
        return 4;
    default:
        break;
    }
    const size_t components = glFormatComponentCount(format);
    const size_t componentSize = glTypeComponentSize(type);
    if(components == 0 || componentSize == 0)
        return 0;
    return components * componentSize;
}

// Size of one texture level in the format and the type the guest asked for.
// The guest sizes its buffer from the requested format, so the size has to be
// computed from that format and not from the internal format of the texture:
// a texture that is stored as RGB8 but read as RGBA is written as RGBA, and
// the other way round writing the internal size would run past the end of the
// guest's buffer.
size_t hostTexLevelByteSize(GLenum target, GLint level, GLenum format, GLenum type) {
    const size_t pixelSize = glFormatTypeByteSize(format, type);
    if(pixelSize == 0)
        return 0;
    auto getLevelParam = reinterpret_cast<PFNGLGETTEXLEVELPARAMETERIVPROC>(
            fake_egl::eglGetProcAddress("glGetTexLevelParameteriv"));
    if(getLevelParam == nullptr)
        return 0;
    GLint width = 0, height = 0, depth = 0;
    getLevelParam(target, level, GL_TEXTURE_WIDTH, &width);
    getLevelParam(target, level, GL_TEXTURE_HEIGHT, &height);
    getLevelParam(target, level, GL_TEXTURE_DEPTH, &depth);
    if(width <= 0 || height <= 0)
        return 0;
    const size_t layers = depth > 0 ? static_cast<size_t>(depth) : 1;
    const size_t bytes = static_cast<size_t>(width) * static_cast<size_t>(height) *
                         layers * pixelSize;
    return bytes <= kMaxGuestGLBufferBytes ? bytes : 0;
}

// Size of one compressed texture level, measured with the host's own query.
size_t hostCompressedTexLevelByteSize(GLenum target, GLint level) {
    auto getLevelParam = reinterpret_cast<PFNGLGETTEXLEVELPARAMETERIVPROC>(
            fake_egl::eglGetProcAddress("glGetTexLevelParameteriv"));
    if(getLevelParam == nullptr)
        return 0;
    GLint size = 0;
    getLevelParam(target, level, kGlTextureCompressedImageSize, &size);
    if(size <= 0)
        return 0;
    const size_t bytes = static_cast<size_t>(size);
    return bytes <= kMaxGuestGLBufferBytes ? bytes : 0;
}

// Capacity of a buffer out-parameter, in elements.  Zero means "unknown", and
// the buffer is then left alone.
template <size_t CapIndex, typename Tuple>
size_t guestGLBufferCapacity(const Tuple &args) {
    if constexpr(CapIndex == kNoCapacity) {
        return 0;
    } else if constexpr(CapIndex == kCapTexLevel) {
        const GLenum target = static_cast<GLenum>(std::get<0>(args));
        const GLint level = static_cast<GLint>(std::get<1>(args));
        const GLenum format = static_cast<GLenum>(std::get<2>(args));
        const GLenum type = static_cast<GLenum>(std::get<3>(args));
        return hostTexLevelByteSize(target, level, format, type);
    } else if constexpr(CapIndex == kCapTexLevelCompressed) {
        const GLenum target = static_cast<GLenum>(std::get<0>(args));
        const GLint level = static_cast<GLint>(std::get<1>(args));
        return hostCompressedTexLevelByteSize(target, level);
    } else {
        const GLsizei capacity = std::get<CapIndex>(args);
        return capacity > 0 ? static_cast<size_t>(capacity) : 0;
    }
}

// The type a pointer argument points to.  A pointer that cannot be written,
// a const pointer or a pointer to a function, gets the marker type instead:
// the out-parameter tables never name such an argument, but the compiler
// still instantiates the fill code for every argument of every symbol.
struct GuestGLNotWritable {};

template <typename T>
using GuestGLPointee = std::conditional_t<
        std::is_pointer_v<T> && !std::is_const_v<std::remove_pointer_t<T>> &&
                !std::is_function_v<std::remove_pointer_t<T>>,
        std::remove_cv_t<std::remove_pointer_t<T>>, GuestGLNotWritable>;

// Initialises a single-valued out-parameter: a query that has nothing to
// report answers with zero.
template <typename T>
void fillGuestGLScalarOutParam(T value) {
    using Pointee = GuestGLPointee<T>;
    if constexpr(!std::is_same_v<Pointee, GuestGLNotWritable> &&
                 std::is_integral_v<Pointee>) {
        // Zero is the defined answer for "nothing to report".  For the name
        // generators this is also the only value that cannot be mistaken for
        // a live object: glIsVertexArray(0) is false, glDeleteVertexArrays(0)
        // is a no-op and glBindVertexArray(0) unbinds.  The entry points have
        // no return value that could carry an error code, and an exception
        // cannot cross the guest ABI boundary, so a defined id of zero is the
        // safest answer.
        if(value != nullptr)
            *value = 0;
    }
}

// Initialises an array or a raw buffer out-parameter.  The buffer is only
// written when its capacity is known: writing an unknown number of bytes
// into a buffer whose capacity the port does not know would corrupt the
// guest's heap.
template <size_t CapIndex, typename T, typename Tuple>
void fillGuestGLBufferOutParam(T value, const Tuple &args) {
    using Pointee = GuestGLPointee<T>;
    if constexpr(!std::is_same_v<Pointee, GuestGLNotWritable>) {
        const size_t capacity = guestGLBufferCapacity<CapIndex>(args);
        if(value == nullptr || capacity == 0)
            return;
        if constexpr(std::is_void_v<Pointee>) {
            // A raw buffer: the capacity is a byte count.
            std::memset(value, 0, capacity);
        } else {
            // A typed array: the capacity counts elements.
            std::memset(value, 0, capacity * sizeof(Pointee));
        }
    }
}

// The out-parameter description of a symbol.  A symbol that is not in the
// table has no out-parameters.
template <typename Tag>
struct GuestGLOutSpec {
    static constexpr size_t scalarMask = 0;
    static constexpr size_t bufferMask = 0;
    static constexpr size_t capIndex = kNoCapacity;
    // A few symbols size their out-parameters in two different ways: the
    // per-message arrays of glGetDebugMessageLog hold one entry per message
    // (count), while the message buffer holds the characters of all of them
    // (bufSize).  The second group therefore carries its own mask and its own
    // capacity argument.
    static constexpr size_t bufferMask2 = 0;
    static constexpr size_t capIndex2 = kNoCapacity;
};

// Initialises one out-parameter when its bit is set in the mask.
template <typename T>
void fillGuestGLScalarIf(size_t mask, size_t index, T value) {
    if(mask & (size_t(1) << index))
        fillGuestGLScalarOutParam(value);
}

template <size_t CapIndex, typename T, typename Tuple>
void fillGuestGLBufferIf(size_t mask, size_t index, T value, const Tuple &args) {
    if(mask & (size_t(1) << index))
        fillGuestGLBufferOutParam<CapIndex>(value, args);
}

// Initialises every out-parameter of a symbol, selected by the masks.
template <typename Tag, typename Tuple, size_t... I>
void fillGuestGLOutParams(const Tuple &args, std::index_sequence<I...>) {
    constexpr size_t scalarMask = GuestGLOutSpec<Tag>::scalarMask;
    constexpr size_t bufferMask = GuestGLOutSpec<Tag>::bufferMask;
    constexpr size_t capIndex = GuestGLOutSpec<Tag>::capIndex;
    constexpr size_t bufferMask2 = GuestGLOutSpec<Tag>::bufferMask2;
    constexpr size_t capIndex2 = GuestGLOutSpec<Tag>::capIndex2;
    (fillGuestGLScalarIf(scalarMask, I, std::get<I>(args)), ...);
    (fillGuestGLBufferIf<capIndex>(bufferMask, I, std::get<I>(args), args), ...);
    (fillGuestGLBufferIf<capIndex2>(bufferMask2, I, std::get<I>(args), args), ...);
}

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
            // The guest reads the out-parameters of the call it just made, so
            // they have to be initialised even though there is nothing to
            // forward the call to.
            fillGuestGLOutParams<Tag>(std::tie(args...), std::index_sequence_for<Args...>{});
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
    inline static void (*hostUseProgram)(GLuint) = nullptr;
    inline static void (*hostGenVertexArrays)(GLsizei, GLuint *) = nullptr;
    inline static void (*hostBindVertexArray)(GLuint) = nullptr;
    inline static GLenum (*hostGetError)() = nullptr;
    inline static void (*hostDrawArrays)(GLenum, GLint, GLsizei) = nullptr;
    inline static void (*hostDrawElements)(GLenum, GLsizei, GLenum, const void *) = nullptr;
    // The GLES3 draw entry points. The guest resolves them through
    // eglGetProcAddress, and RenderDragon draws with the instanced and the
    // indirect variants, so counting only glDrawArrays/glDrawElements reported
    // "no draws" for a guest that was visibly rendering.
    inline static void (*hostDrawArraysInstanced)(GLenum, GLint, GLsizei, GLsizei) = nullptr;
    inline static void (*hostDrawElementsInstanced)(GLenum, GLsizei, GLenum, const void *, GLsizei) = nullptr;
    inline static void (*hostDrawArraysIndirect)(GLenum, const void *) = nullptr;
    inline static void (*hostDrawElementsIndirect)(GLenum, GLenum, const void *) = nullptr;
    inline static void (*hostMultiDrawArraysIndirect)(GLenum, const void *, GLsizei, GLsizei) = nullptr;
    inline static void (*hostMultiDrawElementsIndirect)(GLenum, GLenum, const void *, GLsizei, GLsizei) = nullptr;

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
        hostUseProgram = reinterpret_cast<void (*)(GLuint)>(
                fake_egl::eglGetProcAddress("glUseProgram"));
        hostGenVertexArrays = reinterpret_cast<void (*)(GLsizei, GLuint *)>(
                fake_egl::eglGetProcAddress("glGenVertexArrays"));
        hostBindVertexArray = reinterpret_cast<void (*)(GLuint)>(
                fake_egl::eglGetProcAddress("glBindVertexArray"));
        hostGetError = reinterpret_cast<GLenum (*)()>(
                fake_egl::eglGetProcAddress("glGetError"));
    }
};

// ---------------------------------------------------------------------------
// Desktop-GL compatibility layer.
//
// The guest is an OpenGL ES 3.x application (RenderDragon). The host context
// on Windows is a desktop GL core-profile context, because this build ships
// no EGL/GLES implementation. The two differ in one way that breaks every
// draw call without producing any visible error:
//
//   * GLES has a default vertex array object (0) that is always bound, so
//     glVertexAttribPointer and every draw call just work.
//   * A desktop GL *core profile* context has no default VAO. With VAO 0
//     unbound, glVertexAttribPointer, glDrawElements and friends raise
//     GL_INVALID_OPERATION and draw nothing.
//
// GLCorePatch emulated this for the pre-RenderDragon Minecraft, but it
// refuses to install itself on RenderDragon (install() throws when the guest
// exports bgfx_init), so on this game no emulation was active at all and the
// window stayed blank.
//
// The emulation below lives in the file that already owns the guest's GL entry
// points, so it applies to every guest that reaches the host through the
// SysV forwarders. It is only active when the host really is a desktop GL
// context; with a real ES context the guest's own semantics are correct and
// nothing has to be emulated.
// ---------------------------------------------------------------------------
struct GLCompat {
    static bool probed;
    static bool desktopGL;
    static bool vaoReady;
    static GLuint compatVao;
    static bool vaoWarned;

    // Draw-call accounting. This is the only hard evidence that the guest is
    // actually rendering rather than just talking to the driver.
    static unsigned long long draws;
    static unsigned long long drawErrors;
    static unsigned long long firstError;
    // Which entry point the last counted draw came through. The guest renders
    // through several of them and only one of them says anything about the
    // shape of the frame.
    static const char *lastDrawKind;

    // Present (buffer swap) accounting. A present is the strongest evidence
    // that a frame reached the window: a draw can be issued and still never
    // become visible. The guest presents through SwappyGL, which ends up in
    // FakeEGL::eglSwapBuffers, so the count is taken from there.
    static unsigned long long presents;

    // Set once the instrumentation is installed, so that a log without any
    // counter line means "the guest never got that far" rather than "the
    // counter was never there".
    static bool instrumented;

    static void init() {
        if(probed)
            return;
        probed = true;
        auto getString = reinterpret_cast<const GLubyte *(*) (GLenum)>(
                fake_egl::eglGetProcAddress("glGetString"));
        if(getString != nullptr) {
            const char *version = reinterpret_cast<const char *>(getString(0x1F02 /* GL_VERSION */));
            // "OpenGL ES ..." is a real ES context; anything else is desktop GL.
            desktopGL = version != nullptr && std::strncmp(version, "OpenGL ES", 9) != 0;
            Log::info("FakeEGL", "host GL context: %s", version != nullptr ? version : "<unknown>");
        } else {
            desktopGL = true;
        }
    }

    // Makes sure the compatibility vertex array object exists. It is only
    // *bound* when the guest asks for the default object (0), because the
    // guest's own objects must stay bound.
    static void ensureVao() {
        init();
        if(!desktopGL || vaoReady)
            return;
        ShaderObserverHost::ensure();
        if(ShaderObserverHost::hostGenVertexArrays == nullptr ||
           ShaderObserverHost::hostBindVertexArray == nullptr)
            return;
        GLuint vao = 0;
        ShaderObserverHost::hostGenVertexArrays(1, &vao);
        compatVao = vao;
        vaoReady = true;
        Log::info("FakeEGL", "desktop GL core profile: created compatibility VAO %u", vao);
    }

    // The vertex array object the guest last asked for. 0 means "the default
    // object", which does not exist in a desktop GL core profile.
    static GLuint currentVao;

    // Called before every draw call: in a core profile a draw without a bound
    // vertex array object is rejected, and the guest only leaves the default
    // object bound when it never uses VAOs at all.
    static void beforeDraw() {
        init();
        if(!desktopGL)
            return;
        ensureVao();
        if(currentVao == 0 && vaoReady &&
           ShaderObserverHost::hostBindVertexArray != nullptr) {
            ShaderObserverHost::hostBindVertexArray(compatVao);
        }
    }

    static void noteDraw(const char *kind) {
        draws++;
        lastDrawKind = kind;
        if(draws == 1) {
            Log::info("FakeEGL", "guest draw call #1 seen (%s)", kind);
        } else if(draws % 2000 == 0) {
            Log::info("FakeEGL", "guest draw calls: %llu (errors: %llu, last: %s)",
                      draws, drawErrors, kind);
        }
        if(drawErrors != 0 || draws > 512)
            return;
        ShaderObserverHost::ensure();
        if(ShaderObserverHost::hostGetError == nullptr)
            return;
        GLenum err = ShaderObserverHost::hostGetError();
        if(err == 0)
            return;
        if(firstError == 0)
            firstError = err;
        drawErrors++;
        if(drawErrors == 1) {
            Log::warn("FakeEGL", "guest draw call raised GL error 0x%x (vao bound: %s)",
                      err, vaoReady ? "yes" : "no");
        }
    }

    // One present per swapped frame.
    static void notePresent() {
        presents++;
        if(presents == 1) {
            Log::info("FakeEGL", "guest present #1 seen");
        } else if(presents % 200 == 0) {
            Log::info("FakeEGL", "guest presents: %llu (draws: %llu)", presents, draws);
        }
    }

    // Called from the swap path (FakeEGL::eglSwapBuffers runs the registered
    // callbacks before it hands the frame to the window).
    static void MCPE_CLIENT_GUEST_ABI onSwapBuffers(void *user, EGLDisplay display, EGLSurface surface) {
        notePresent();
    }

    // Installs the present counter. This is called from the guest's own
    // symbol resolution, which happens well after main() started, so the
    // static members of FakeEGL are constructed by then.
    static void installInstrumentation() {
        if(instrumented)
            return;
        instrumented = true;
        Log::info("FakeEGL", "guest GL draw/present instrumentation installed");
        FakeEGL::addSwapBuffersCallback(nullptr, &onSwapBuffers);
    }
};

bool GLCompat::probed = false;
bool GLCompat::desktopGL = false;
bool GLCompat::vaoReady = false;
GLuint GLCompat::compatVao = 0;
bool GLCompat::vaoWarned = false;
GLuint GLCompat::currentVao = 0;
unsigned long long GLCompat::draws = 0;
unsigned long long GLCompat::drawErrors = 0;
unsigned long long GLCompat::firstError = 0;
const char *GLCompat::lastDrawKind = nullptr;
unsigned long long GLCompat::presents = 0;
bool GLCompat::instrumented = false;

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
    if(ShaderObserverHost::hostShaderSource == nullptr)
        return;

    // Desktop GLSL has no "#version 300 es" dialect, and the ES dialect is
    // not what the host's compiler is going to accept. The guest's own shader
    // preamble ("#define texture2DLod textureLod") shows that the sources are
    // written to be usable as desktop GLSL as well, so the version line is
    // rewritten instead of the source being rejected.
    //
    // The rewrite is done on a copy: the guest's string array is const, and
    // when the caller supplied per-string lengths the lengths would have to
    // be patched as well. If nothing has to be rewritten the original
    // pointers and lengths are passed through untouched.
    GLCompat::init();
    if(!GLCompat::desktopGL || count <= 0 || string == nullptr) {
        ShaderObserverHost::hostShaderSource(shader, count, string, length);
        return;
    }

    static const char kEsVersion[] = "#version 300 es";
    static const char kGlVersion[] = "#version 410";
    std::vector<std::string> owned;
    std::vector<const GLchar *> pointers;
    bool rewritten = false;
    owned.reserve((size_t) count);
    pointers.reserve((size_t) count);
    for(GLsizei i = 0; i < count; i++) {
        const char *src = string[i];
        std::string copy = src != nullptr ? std::string(src) : std::string();
        if(copy.compare(0, sizeof(kEsVersion) - 1, kEsVersion) == 0) {
            copy.replace(0, sizeof(kEsVersion) - 1, kGlVersion);
            rewritten = true;
        }
        owned.push_back(std::move(copy));
        pointers.push_back(owned.back().c_str());
    }

    if(rewritten) {
        // The copies are null terminated, so the driver may derive the
        // lengths itself.
        ShaderObserverHost::hostShaderSource(shader, count, pointers.data(), nullptr);
    } else {
        ShaderObserverHost::hostShaderSource(shader, count, string, length);
    }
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

// The guest manages its own vertex array objects (GLES 3.x has them, and
// RenderDragon uses them). The only incompatibility is the *default* object:
// in GLES, VAO 0 is always bound and always valid, while in a desktop GL core
// profile VAO 0 does not exist and every draw call with it is rejected with
// GL_INVALID_OPERATION.
//
// So the mapping is: VAO 0 becomes the compatibility object, every other
// object is the guest's own and is passed through unchanged.
void MCPE_CLIENT_GUEST_ABI observerBindVertexArray(GLuint array) {
    ShaderObserverHost::ensure();
    if(ShaderObserverHost::hostBindVertexArray == nullptr)
        return;
    GLCompat::init();
    if(!GLCompat::desktopGL) {
        ShaderObserverHost::hostBindVertexArray(array);
        return;
    }
    if(array != 0) {
        // The guest's own object: it is a real object in the host context as
        // well, because glGenVertexArrays went straight to the host.
        GLCompat::currentVao = array;
        ShaderObserverHost::hostBindVertexArray(array);
        return;
    }
    GLCompat::currentVao = 0;
    GLCompat::ensureVao();
    ShaderObserverHost::hostBindVertexArray(GLCompat::compatVao);
}

void MCPE_CLIENT_GUEST_ABI observerUseProgram(GLuint program) {
    ShaderObserverHost::ensure();
    if(ShaderObserverHost::hostUseProgram == nullptr)
        return;
    ShaderObserverHost::hostUseProgram(program);
    GLCompat::ensureVao();
}

void MCPE_CLIENT_GUEST_ABI observerDrawArrays(GLenum mode, GLint first, GLsizei count) {
    ShaderObserverHost::ensure();
    GLCompat::beforeDraw();
    if(ShaderObserverHost::hostDrawArrays != nullptr)
        ShaderObserverHost::hostDrawArrays(mode, first, count);
    GLCompat::noteDraw("glDrawArrays");
}

void MCPE_CLIENT_GUEST_ABI observerDrawElements(GLenum mode, GLsizei count, GLenum type, const void *indices) {
    ShaderObserverHost::ensure();
    GLCompat::beforeDraw();
    if(ShaderObserverHost::hostDrawElements != nullptr)
        ShaderObserverHost::hostDrawElements(mode, count, type, indices);
    GLCompat::noteDraw("glDrawElements");
}

// The GLES3 draw entry points.
//
// The guest resolves these through eglGetProcAddress and calls them without a
// null check. The generic forwarder hands out a no-op trampoline when the host
// context does not provide the entry point, so the observer keeps that
// behaviour: it warns once and counts the attempt, but it never calls a null
// pointer. Counting the attempt is the point - a guest that draws through a
// path the host lacks must not look like a guest that never draws.
#define MCPELAUNCHER_OBSERVED_GLES3_DRAW(sym, slot, fn, params, args)          \
    void MCPE_CLIENT_GUEST_ABI fn params {                                     \
        GLCompat::beforeDraw();                                                \
        if(ShaderObserverHost::host##slot != nullptr) {                        \
            ShaderObserverHost::host##slot args;                               \
        } else {                                                               \
            static bool warned = false;                                        \
            if(!warned) {                                                      \
                warned = true;                                                 \
                Log::warn("FakeEGL",                                          \
                          "Guest GL symbol %s is not provided by the host OpenGL context", \
                          #sym);                                               \
            }                                                                  \
        }                                                                      \
        GLCompat::noteDraw(#sym);                                              \
    }

MCPELAUNCHER_OBSERVED_GLES3_DRAW(glDrawArraysInstanced, DrawArraysInstanced, observerDrawArraysInstanced,
                                 (GLenum mode, GLint first, GLsizei count, GLsizei instanceCount),
                                 (mode, first, count, instanceCount))
MCPELAUNCHER_OBSERVED_GLES3_DRAW(glDrawElementsInstanced, DrawElementsInstanced, observerDrawElementsInstanced,
                                 (GLenum mode, GLsizei count, GLenum type, const void *indices, GLsizei instanceCount),
                                 (mode, count, type, indices, instanceCount))
MCPELAUNCHER_OBSERVED_GLES3_DRAW(glDrawArraysIndirect, DrawArraysIndirect, observerDrawArraysIndirect,
                                 (GLenum mode, const void *indirect),
                                 (mode, indirect))
MCPELAUNCHER_OBSERVED_GLES3_DRAW(glDrawElementsIndirect, DrawElementsIndirect, observerDrawElementsIndirect,
                                 (GLenum mode, GLenum type, const void *indirect),
                                 (mode, type, indirect))
MCPELAUNCHER_OBSERVED_GLES3_DRAW(glMultiDrawArraysIndirect, MultiDrawArraysIndirect, observerMultiDrawArraysIndirect,
                                 (GLenum mode, const void *indirect, GLsizei drawcount, GLsizei stride),
                                 (mode, indirect, drawcount, stride))
MCPELAUNCHER_OBSERVED_GLES3_DRAW(glMultiDrawElementsIndirect, MultiDrawElementsIndirect, observerMultiDrawElementsIndirect,
                                 (GLenum mode, GLenum type, const void *indirect, GLsizei drawcount, GLsizei stride),
                                 (mode, type, indirect, drawcount, stride))

#undef MCPELAUNCHER_OBSERVED_GLES3_DRAW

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
struct observerUseProgramTag;
struct observerBindVertexArrayTag;
struct observerDrawArraysTag;
struct observerDrawElementsTag;
struct observerDrawArraysInstancedTag;
struct observerDrawElementsInstancedTag;
struct observerDrawArraysIndirectTag;
struct observerDrawElementsIndirectTag;
struct observerMultiDrawArraysIndirectTag;
struct observerMultiDrawElementsIndirectTag;

// The GLES3 draw entry points are observed even when the host does not provide
// them. The generic forwarder hands out a no-op trampoline in that case, and
// the guest calls it without a null check, so the observer keeps that
// behaviour - but it counts the attempt, because a guest that draws through a
// path the host lacks must not look like a guest that never draws.
void *bindObserverDrawSymbol(const char *symbolName, void *host) {
    if(symbolName == nullptr)
        return nullptr;
    if(std::strcmp(symbolName, "glDrawArraysInstanced") == 0) {
        using Fn = void (*)(GLenum, GLint, GLsizei, GLsizei);
        ShaderObserverHost::hostDrawArraysInstanced = reinterpret_cast<Fn>(host);
        return GuestGLObserverForwarder<observerDrawArraysInstancedTag, Fn>::bind(
                reinterpret_cast<Fn>(host), &observerDrawArraysInstanced);
    }
    if(std::strcmp(symbolName, "glDrawElementsInstanced") == 0) {
        using Fn = void (*)(GLenum, GLsizei, GLenum, const void *, GLsizei);
        ShaderObserverHost::hostDrawElementsInstanced = reinterpret_cast<Fn>(host);
        return GuestGLObserverForwarder<observerDrawElementsInstancedTag, Fn>::bind(
                reinterpret_cast<Fn>(host), &observerDrawElementsInstanced);
    }
    if(std::strcmp(symbolName, "glDrawArraysIndirect") == 0) {
        using Fn = void (*)(GLenum, const void *);
        ShaderObserverHost::hostDrawArraysIndirect = reinterpret_cast<Fn>(host);
        return GuestGLObserverForwarder<observerDrawArraysIndirectTag, Fn>::bind(
                reinterpret_cast<Fn>(host), &observerDrawArraysIndirect);
    }
    if(std::strcmp(symbolName, "glDrawElementsIndirect") == 0) {
        using Fn = void (*)(GLenum, GLenum, const void *);
        ShaderObserverHost::hostDrawElementsIndirect = reinterpret_cast<Fn>(host);
        return GuestGLObserverForwarder<observerDrawElementsIndirectTag, Fn>::bind(
                reinterpret_cast<Fn>(host), &observerDrawElementsIndirect);
    }
    if(std::strcmp(symbolName, "glMultiDrawArraysIndirect") == 0) {
        using Fn = void (*)(GLenum, const void *, GLsizei, GLsizei);
        ShaderObserverHost::hostMultiDrawArraysIndirect = reinterpret_cast<Fn>(host);
        return GuestGLObserverForwarder<observerMultiDrawArraysIndirectTag, Fn>::bind(
                reinterpret_cast<Fn>(host), &observerMultiDrawArraysIndirect);
    }
    if(std::strcmp(symbolName, "glMultiDrawElementsIndirect") == 0) {
        using Fn = void (*)(GLenum, GLenum, const void *, GLsizei, GLsizei);
        ShaderObserverHost::hostMultiDrawElementsIndirect = reinterpret_cast<Fn>(host);
        return GuestGLObserverForwarder<observerMultiDrawElementsIndirectTag, Fn>::bind(
                reinterpret_cast<Fn>(host), &observerMultiDrawElementsIndirect);
    }
    return nullptr;
}

void *bindObserverSymbol(const char *symbolName, void *host) {
    if(symbolName == nullptr)
        return nullptr;
    if(auto *observed = bindObserverDrawSymbol(symbolName, host))
        return observed;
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
    if(std::strcmp(symbolName, "glUseProgram") == 0) {
        using Fn = void (*)(GLuint);
        ShaderObserverHost::hostUseProgram = reinterpret_cast<Fn>(host);
        return GuestGLObserverForwarder<observerUseProgramTag, Fn>::bind(
                reinterpret_cast<Fn>(host), &observerUseProgram);
    }
    if(std::strcmp(symbolName, "glBindVertexArray") == 0) {
        using Fn = void (*)(GLuint);
        ShaderObserverHost::hostBindVertexArray = reinterpret_cast<Fn>(host);
        return GuestGLObserverForwarder<observerBindVertexArrayTag, Fn>::bind(
                reinterpret_cast<Fn>(host), &observerBindVertexArray);
    }
    if(std::strcmp(symbolName, "glDrawArrays") == 0) {
        using Fn = void (*)(GLenum, GLint, GLsizei);
        ShaderObserverHost::hostDrawArrays = reinterpret_cast<Fn>(host);
        return GuestGLObserverForwarder<observerDrawArraysTag, Fn>::bind(
                reinterpret_cast<Fn>(host), &observerDrawArrays);
    }
    if(std::strcmp(symbolName, "glDrawElements") == 0) {
        using Fn = void (*)(GLenum, GLsizei, GLenum, const void *);
        ShaderObserverHost::hostDrawElements = reinterpret_cast<Fn>(host);
        return GuestGLObserverForwarder<observerDrawElementsTag, Fn>::bind(
                reinterpret_cast<Fn>(host), &observerDrawElements);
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

// The out-parameters of the GLES3 symbols that have them.
//
//   X(name, scalar mask, buffer mask, capacity argument,
//     second buffer mask, second capacity argument)
//
// The masks are bit masks over the argument indices of the symbol, and the
// capacity argument is the argument that holds the number of elements (or the
// number of bytes, for a raw buffer) that the guest reserved for the buffer.
// The capacity argument of glGetProgramResourceiv is the count argument, the
// number of GLint values that are written to params; the ES form of the
// function has no bufSize argument.  The second mask and the second capacity
// argument describe a second group of buffers that is sized in a different
// way, which only glGetDebugMessageLog needs: its per-message arrays hold one
// entry per message (count) while its message buffer holds the characters of
// all of them (bufSize).
//
// The list is separate from the symbol table above because a macro argument
// cannot expand into two arguments: the preprocessor splits the arguments of
// a macro call on the commas before it expands them, so a helper macro that
// expands to "mask, capacity" would leave the callers with one argument too
// few.
#define MCPELAUNCHER_GLES3_FOR_EACH_OUT_SPEC(X)                                        \
    X(glGetInternalformativ, 0x00, 0x10, 3, 0x00, kNoCapacity)                          \
    X(glGetInternalformati64v, 0x00, 0x10, 3, 0x00, kNoCapacity)                        \
    X(glGetDebugMessageLog, 0x00, 0x7C, 0, 0x80, 1)                                     \
    X(glGetCompressedTexImage, 0x00, 0x04, kCapTexLevelCompressed, 0x00, kNoCapacity)   \
    X(glGetTexImage, 0x00, 0x10, kCapTexLevel, 0x00, kNoCapacity)                       \
    X(glGetProgramBinary, 0x0C, 0x10, 1, 0x00, kNoCapacity)                             \
    X(glGenVertexArrays, 0x00, 0x02, 0, 0x00, kNoCapacity)                              \
    X(glGenSamplers, 0x00, 0x02, 0, 0x00, kNoCapacity)                                  \
    X(glGetProgramInterfaceiv, 0x08, 0x00, kNoCapacity, 0x00, kNoCapacity)              \
    X(glGetProgramResourceiv, 0x40, 0x80, 5, 0x00, kNoCapacity)                         \
    X(glGetProgramResourceName, 0x10, 0x20, 3, 0x00, kNoCapacity)                       \
    X(glGenQueries, 0x00, 0x02, 0, 0x00, kNoCapacity)                                   \
    X(glGetInteger64v, 0x02, 0x00, kNoCapacity, 0x00, kNoCapacity)                      \
    X(glGetQueryObjectui64vEXT, 0x04, 0x00, kNoCapacity, 0x00, kNoCapacity)             \
    X(glGetQueryObjectivEXT, 0x04, 0x00, kNoCapacity, 0x00, kNoCapacity)                \
    X(glGetTranslatedShaderSourceANGLE, 0x04, 0x08, 1, 0x00, kNoCapacity)

// One out-parameter description per symbol that has one.
#define MCPELAUNCHER_DECLARE_GLES3_OUT_SPEC(name, outScalarMask, outBufferMask, outCapIndex, \
                                            outBufferMask2, outCapIndex2)                    \
    template <>                                                                    \
    struct GuestGLOutSpec<name##GuestTag> {                                       \
        static constexpr size_t scalarMask = (outScalarMask);                     \
        static constexpr size_t bufferMask = (outBufferMask);                     \
        static constexpr size_t capIndex = (outCapIndex);                         \
        static constexpr size_t bufferMask2 = (outBufferMask2);                   \
        static constexpr size_t capIndex2 = (outCapIndex2);                       \
    };
MCPELAUNCHER_GLES3_FOR_EACH_OUT_SPEC(MCPELAUNCHER_DECLARE_GLES3_OUT_SPEC)
#undef MCPELAUNCHER_DECLARE_GLES3_OUT_SPEC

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
    // Install the present counter before anything else. The guest resolves its
    // GL symbols during its own startup, which is the earliest point at which
    // the static members of FakeEGL are guaranteed to be constructed.
    GLCompat::installInstrumentation();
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
