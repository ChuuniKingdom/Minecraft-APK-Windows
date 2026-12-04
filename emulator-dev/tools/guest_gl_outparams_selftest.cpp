// Self test for the guest GL no-op forwarder's out-parameters.
//
// The guest resolves its GL entry points through eglGetProcAddress and calls
// them without a null check.  When the host context does not provide an ES3
// entry point, the client hands out a no-op trampoline so that the guest does
// not call through a null pointer - but the no-op used to return without
// writing the out-parameters, so the guest then read uninitialised memory:
// an uninitialised capability value, an uninitialised name buffer, an
// uninitialised object id.
//
// This test drives the real production code (the guest_gl.cpp object of the
// client) through fake_egl::resolveGuestGLSymbol with a host pointer of
// nullptr, which is exactly the "host does not provide the symbol" case, and
// checks that every out-parameter is initialised and that no buffer is written
// past its capacity:
//
//   * the name generators (glGenVertexArrays / glGenSamplers / glGenQueries)
//     answer with defined ids;
//   * the single-value queries answer with 0;
//   * the array and raw-buffer queries are zeroed over exactly the capacity
//     the guest reserved;
//   * glGetDebugMessageLog zeroes its per-message arrays over count entries
//     and its message buffer over bufSize characters - the two capacities are
//     different, and the arrays must not be written over bufSize entries;
//   * a symbol without out-parameters does not touch its arguments;
//   * a symbol the host does provide is still forwarded to the host.
//
// The three project symbols that guest_gl.cpp needs from the rest of the
// client are stubbed out here: the log, the swap-buffers callback and the
// host proc-address resolver.  The resolver stub answers one texture query so
// that the capacity of the two texture read-back entry points is known.
//
// Build and run (MSYS2 clang64, from emulator-dev).  The client has to be
// built first, because the test links the client's own object file:
//
//   /c/msys64/clang64/bin/ninja.exe -C build-stage5 mcpelauncher-client
//   clang++ -std=c++17 \
//           -I mcpelauncher-client/src \
//           -I logger/include \
//           -I external/android-support-headers/include \
//           tools/guest_gl_outparams_selftest.cpp \
//           build-stage5/client/CMakeFiles/mcpelauncher-client.dir/src/guest_gl.cpp.obj \
//           -o guest_gl_outparams_selftest.exe
//   ./guest_gl_outparams_selftest.exe
//
// Expected output: GUEST_GL_OUTPARAMS_SELFTEST_OK

#include "guest_abi.h"
#include "guest_gl.h"
#include "fake_egl.h"
#include "glad/glad.h"

#include <log.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const char *what) {
    if(condition) {
        printf("ok   - %s\n", what);
    } else {
        printf("FAIL - %s\n", what);
        failures++;
    }
    // The output is flushed after every check: a regression that writes past
    // a buffer can take the process down, and the checks that ran before it
    // are then the only evidence of what happened.
    fflush(stdout);
}

// The byte the test fills its buffers with before the call.  The buffers are
// checked after the call: the out-parameters have to be zero and everything
// behind them has to be untouched.
constexpr unsigned char kPoison = 0xAA;

template <typename T>
std::vector<T> poisoned(size_t count) {
    std::vector<T> buffer(count, static_cast<T>(kPoison));
    return buffer;
}

template <typename T>
bool isZeroed(const std::vector<T> &buffer, size_t count) {
    for(size_t i = 0; i < count; i++)
        if(buffer[i] != static_cast<T>(0))
            return false;
    return true;
}

template <typename T>
bool isPoisoned(const std::vector<T> &buffer, size_t from, size_t to) {
    for(size_t i = from; i < to; i++)
        if(buffer[i] != static_cast<T>(kPoison))
            return false;
    return true;
}

bool isZeroedBytes(const void *buffer, size_t count) {
    const unsigned char *bytes = static_cast<const unsigned char *>(buffer);
    for(size_t i = 0; i < count; i++)
        if(bytes[i] != 0)
            return false;
    return true;
}

bool isPoisonedBytes(const void *buffer, size_t from, size_t to) {
    const unsigned char *bytes = static_cast<const unsigned char *>(buffer);
    for(size_t i = from; i < to; i++)
        if(bytes[i] != kPoison)
            return false;
    return true;
}

// The host context of this test knows one texture: 4 x 4, stored as RGBA8,
// and a compressed level of 12 bytes.  guest_gl.cpp asks the host for the
// size of a texture level through glGetTexLevelParameteriv before it zeroes
// the read-back buffer.
void hostGetTexLevelParameteriv(GLenum target, GLint level, GLenum pname, GLint *params) {
    (void)target;
    (void)level;
    if(params == nullptr)
        return;
    if(pname == GL_TEXTURE_WIDTH)
        *params = 4;
    else if(pname == GL_TEXTURE_HEIGHT)
        *params = 4;
    else if(pname == GL_TEXTURE_DEPTH)
        *params = 0;
    else if(pname == GL_TEXTURE_COMPRESSED_IMAGE_SIZE)
        *params = 12;
    else
        *params = 0;
}

// The host entry point of the one symbol the test forwards to the host.
void hostGenVertexArrays(GLsizei n, GLuint *arrays) {
    for(GLsizei i = 0; i < n; i++)
        arrays[i] = 7 + static_cast<GLuint>(i);
}

// ---------------------------------------------------------------------------
// The stubs for the three project symbols guest_gl.cpp needs.  They have to
// have external linkage: the client object refers to them by their own
// names.
// ---------------------------------------------------------------------------

}  // namespace

void Log::vlog(LogLevel level, const char *tag, const char *text, va_list args) {
    (void)level;
    (void)tag;
    (void)text;
    (void)args;
}

void FakeEGL::addSwapBuffersCallback(void *user,
                                     void (MCPE_CLIENT_GUEST_ABI *callback)(void *, EGLDisplay, EGLSurface)) {
    (void)user;
    (void)callback;
}

namespace fake_egl {
void *eglGetProcAddress(const char *name) {
    if(name != nullptr && std::strcmp(name, "glGetTexLevelParameteriv") == 0)
        return reinterpret_cast<void *>(&hostGetTexLevelParameteriv);
    return nullptr;
}
}  // namespace fake_egl

namespace {

// ---------------------------------------------------------------------------
// The guest ABI of the entry points.  The trampolines that
// fake_egl::resolveGuestGLSymbol hands out are compiled for the Android SysV
// ABI, so every call has to go through a pointer that carries the attribute
// as well.
// ---------------------------------------------------------------------------

using GenNamesFn = void (MCPE_CLIENT_GUEST_ABI *)(GLsizei, GLuint *);
using GetInteger64vFn = void (MCPE_CLIENT_GUEST_ABI *)(GLenum, GLint64 *);
using GetQueryObjectui64vFn = void (MCPE_CLIENT_GUEST_ABI *)(GLuint, GLenum, GLuint64 *);
using GetQueryObjectivFn = void (MCPE_CLIENT_GUEST_ABI *)(GLuint, GLenum, GLint *);
using GetProgramInterfaceivFn = void (MCPE_CLIENT_GUEST_ABI *)(GLuint, GLenum, GLenum, GLint *);
using GetProgramResourceivFn = void (MCPE_CLIENT_GUEST_ABI *)(GLuint, GLenum, GLuint, GLsizei,
                                                              const GLenum *, GLsizei, GLsizei *, GLint *);
using GetProgramResourceNameFn = void (MCPE_CLIENT_GUEST_ABI *)(GLuint, GLenum, GLuint, GLsizei,
                                                               GLsizei *, GLchar *);
using GetTranslatedShaderSourceFn = void (MCPE_CLIENT_GUEST_ABI *)(GLuint, GLsizei, GLsizei *, GLchar *);
using GetProgramBinaryFn = void (MCPE_CLIENT_GUEST_ABI *)(GLuint, GLsizei, GLsizei *, GLenum *, void *);
using GetDebugMessageLogFn = GLuint (MCPE_CLIENT_GUEST_ABI *)(GLuint, GLsizei, GLenum *, GLenum *,
                                                             GLuint *, GLenum *, GLsizei *, GLchar *);
using GetInternalformativFn = void (MCPE_CLIENT_GUEST_ABI *)(GLenum, GLenum, GLenum, GLsizei, GLint *);
using GetInternalformati64vFn = void (MCPE_CLIENT_GUEST_ABI *)(GLenum, GLenum, GLenum, GLsizei, GLint64 *);
using GetTexImageFn = void (MCPE_CLIENT_GUEST_ABI *)(GLenum, GLint, GLenum, GLenum, void *);
using GetCompressedTexImageFn = void (MCPE_CLIENT_GUEST_ABI *)(GLenum, GLint, void *);
using PointSizeFn = void (MCPE_CLIENT_GUEST_ABI *)(GLfloat);
using ClearBufferivFn = void (MCPE_CLIENT_GUEST_ABI *)(GLenum, GLint, const GLint *);

template <typename Fn>
Fn resolveNoHost(const char *name) {
    void *symbol = fake_egl::resolveGuestGLSymbol(name, nullptr);
    if(symbol == nullptr) {
        printf("FAIL - %s is not resolved at all\n", name);
        failures++;
        return nullptr;
    }
    return reinterpret_cast<Fn>(symbol);
}

}  // namespace

int main() {
    // 1. The name generators.  The guest reads the ids it just asked for, so
    //    they have to be defined.  Zero is the "no object" answer: it is not
    //    a name that glIsVertexArray, glIsSampler or glIsQuery would report
    //    as live.
    {
        auto genVertexArrays = resolveNoHost<GenNamesFn>("glGenVertexArrays");
        auto genSamplers = resolveNoHost<GenNamesFn>("glGenSamplers");
        auto genQueries = resolveNoHost<GenNamesFn>("glGenQueries");
        if(genVertexArrays != nullptr) {
            auto ids = poisoned<GLuint>(4);
            genVertexArrays(4, ids.data());
            check(isZeroed(ids, 4), "glGenVertexArrays answers with defined ids");
        }
        if(genSamplers != nullptr) {
            auto ids = poisoned<GLuint>(3);
            genSamplers(3, ids.data());
            check(isZeroed(ids, 3), "glGenSamplers answers with defined ids");
        }
        if(genQueries != nullptr) {
            auto ids = poisoned<GLuint>(2);
            genQueries(2, ids.data());
            check(isZeroed(ids, 2), "glGenQueries answers with defined ids");
        }
    }

    // 2. The single-value queries.
    {
        auto getInteger64v = resolveNoHost<GetInteger64vFn>("glGetInteger64v");
        if(getInteger64v != nullptr) {
            auto value = poisoned<GLint64>(1);
            getInteger64v(GL_MAX_VERTEX_ATTRIBS, value.data());
            check(isZeroed(value, 1), "glGetInteger64v answers with 0");
        }

        auto getQueryObjectui64v = resolveNoHost<GetQueryObjectui64vFn>("glGetQueryObjectui64vEXT");
        if(getQueryObjectui64v != nullptr) {
            auto value = poisoned<GLuint64>(1);
            getQueryObjectui64v(1, 0x8867 /* GL_QUERY_RESULT_AVAILABLE */, value.data());
            check(isZeroed(value, 1), "glGetQueryObjectui64vEXT answers with 0");
        }

        auto getQueryObjectiv = resolveNoHost<GetQueryObjectivFn>("glGetQueryObjectivEXT");
        if(getQueryObjectiv != nullptr) {
            auto value = poisoned<GLint>(1);
            getQueryObjectiv(1, 0x8867 /* GL_QUERY_RESULT_AVAILABLE */, value.data());
            check(isZeroed(value, 1), "glGetQueryObjectivEXT answers with 0");
        }

        auto getProgramInterfaceiv = resolveNoHost<GetProgramInterfaceivFn>("glGetProgramInterfaceiv");
        if(getProgramInterfaceiv != nullptr) {
            auto value = poisoned<GLint>(1);
            getProgramInterfaceiv(1, 0x8B8D /* GL_PROGRAM_INPUT */, 0x8B89 /* GL_ACTIVE_RESOURCES */,
                                  value.data());
            check(isZeroed(value, 1), "glGetProgramInterfaceiv answers with 0");
        }
    }

    // 3. glGetProgramResourceiv: the length is a single value, the params
    //    array holds one GLint per requested property.  The capacity of the
    //    array is the count argument, so count entries are zeroed and the
    //    entry behind them is left alone.
    {
        auto getProgramResourceiv = resolveNoHost<GetProgramResourceivFn>("glGetProgramResourceiv");
        if(getProgramResourceiv != nullptr) {
            auto length = poisoned<GLsizei>(1);
            auto params = poisoned<GLint>(4);
            getProgramResourceiv(1, 0x8B8D /* GL_PROGRAM_INPUT */, 0, 0, nullptr, 3, length.data(),
                                 params.data());
            check(isZeroed(length, 1), "glGetProgramResourceiv answers with a length of 0");
            check(isZeroed(params, 3), "glGetProgramResourceiv zeroes count params");
            check(isPoisoned(params, 3, 4), "glGetProgramResourceiv does not write past count params");
        }
    }

    // 4. glGetProgramResourceName: the length is a single value, the name
    //    buffer holds bufSize characters.
    {
        auto getProgramResourceName = resolveNoHost<GetProgramResourceNameFn>("glGetProgramResourceName");
        if(getProgramResourceName != nullptr) {
            auto length = poisoned<GLsizei>(1);
            auto name = poisoned<GLchar>(18);
            getProgramResourceName(1, 0x8B8D /* GL_PROGRAM_INPUT */, 0, 16, length.data(), name.data());
            check(isZeroed(length, 1), "glGetProgramResourceName answers with a length of 0");
            check(isZeroed(name, 16), "glGetProgramResourceName zeroes the name buffer");
            check(isPoisoned(name, 16, 18), "glGetProgramResourceName does not write past the name buffer");
        }
    }

    // 5. glGetTranslatedShaderSourceANGLE: the entry point does not exist in
    //    desktop GL at all, so the guest always reads an uninitialised source
    //    buffer without this.
    {
        auto getTranslatedShaderSource =
                resolveNoHost<GetTranslatedShaderSourceFn>("glGetTranslatedShaderSourceANGLE");
        if(getTranslatedShaderSource != nullptr) {
            auto length = poisoned<GLsizei>(1);
            auto source = poisoned<GLchar>(34);
            getTranslatedShaderSource(1, 32, length.data(), source.data());
            check(isZeroed(length, 1), "glGetTranslatedShaderSourceANGLE answers with a length of 0");
            check(isZeroed(source, 32), "glGetTranslatedShaderSourceANGLE zeroes the source buffer");
            check(isPoisoned(source, 32, 34), "glGetTranslatedShaderSourceANGLE does not write past the source");
        }
    }

    // 6. glGetProgramBinary: two single values and a raw buffer of bufSize
    //    bytes.
    {
        auto getProgramBinary = resolveNoHost<GetProgramBinaryFn>("glGetProgramBinary");
        if(getProgramBinary != nullptr) {
            auto length = poisoned<GLsizei>(1);
            auto format = poisoned<GLenum>(1);
            auto binary = poisoned<unsigned char>(26);
            getProgramBinary(1, 24, length.data(), format.data(), binary.data());
            check(isZeroed(length, 1), "glGetProgramBinary answers with a length of 0");
            check(isZeroed(format, 1), "glGetProgramBinary answers with a format of 0");
            check(isZeroedBytes(binary.data(), 24), "glGetProgramBinary zeroes the binary buffer");
            check(isPoisonedBytes(binary.data(), 24, 26), "glGetProgramBinary does not write past the binary");
        }
    }

    // 7. glGetDebugMessageLog: the per-message arrays hold one entry per
    //    message (count), the message buffer holds bufSize characters.  The
    //    two capacities are different, so the arrays must be zeroed over
    //    count entries only - zeroing them over bufSize entries would run
    //    past the end of the guest's arrays.
    {
        auto getDebugMessageLog = resolveNoHost<GetDebugMessageLogFn>("glGetDebugMessageLog");
        if(getDebugMessageLog != nullptr) {
            const GLuint count = 3;
            const GLsizei bufSize = 64;
            auto sources = poisoned<GLenum>(count + 1);
            auto types = poisoned<GLenum>(count + 1);
            auto ids = poisoned<GLuint>(count + 1);
            auto severities = poisoned<GLenum>(count + 1);
            auto lengths = poisoned<GLsizei>(count + 1);
            auto message = poisoned<GLchar>(bufSize + 1);
            GLuint read = getDebugMessageLog(count, bufSize, sources.data(), types.data(), ids.data(),
                                             severities.data(), lengths.data(), message.data());
            check(read == 0, "glGetDebugMessageLog reports no message");
            check(isZeroed(sources, count), "glGetDebugMessageLog zeroes the sources");
            check(isZeroed(types, count), "glGetDebugMessageLog zeroes the types");
            check(isZeroed(ids, count), "glGetDebugMessageLog zeroes the ids");
            check(isZeroed(severities, count), "glGetDebugMessageLog zeroes the severities");
            check(isZeroed(lengths, count), "glGetDebugMessageLog zeroes the lengths");
            check(isPoisoned(sources, count, count + 1), "glGetDebugMessageLog does not write past count sources");
            check(isPoisoned(types, count, count + 1), "glGetDebugMessageLog does not write past count types");
            check(isPoisoned(ids, count, count + 1), "glGetDebugMessageLog does not write past count ids");
            check(isPoisoned(severities, count, count + 1),
                  "glGetDebugMessageLog does not write past count severities");
            check(isPoisoned(lengths, count, count + 1), "glGetDebugMessageLog does not write past count lengths");
            check(isZeroed(message, bufSize), "glGetDebugMessageLog zeroes the message buffer");
            check(isPoisoned(message, bufSize, bufSize + 1), "glGetDebugMessageLog does not write past the message");
        }
    }

    // 8. The internal format queries: the params array holds bufSize
    //    elements.
    {
        auto getInternalformativ = resolveNoHost<GetInternalformativFn>("glGetInternalformativ");
        if(getInternalformativ != nullptr) {
            auto params = poisoned<GLint>(8);
            getInternalformativ(GL_TEXTURE_2D, GL_RGBA, 0x8C33 /* GL_NUM_SAMPLE_COUNTS */, 6, params.data());
            check(isZeroed(params, 6), "glGetInternalformativ zeroes the params");
            check(isPoisoned(params, 6, 8), "glGetInternalformativ does not write past the params");
        }

        auto getInternalformati64v = resolveNoHost<GetInternalformati64vFn>("glGetInternalformati64v");
        if(getInternalformati64v != nullptr) {
            auto params = poisoned<GLint64>(5);
            getInternalformati64v(GL_TEXTURE_2D, GL_RGBA, 0x8C33 /* GL_NUM_SAMPLE_COUNTS */, 3, params.data());
            check(isZeroed(params, 3), "glGetInternalformati64v zeroes the params");
            check(isPoisoned(params, 3, 5), "glGetInternalformati64v does not write past the params");
        }
    }

    // 9. The texture read-back entry points: the capacity is the size of the
    //    texture level, which the port asks the host for.  The host of this
    //    test reports a 4 x 4 RGBA8 level (64 bytes) and a compressed level
    //    of 12 bytes.
    {
        auto getTexImage = resolveNoHost<GetTexImageFn>("glGetTexImage");
        if(getTexImage != nullptr) {
            auto pixels = poisoned<unsigned char>(68);
            getTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            check(isZeroedBytes(pixels.data(), 64), "glGetTexImage zeroes the texture level");
            check(isPoisonedBytes(pixels.data(), 64, 68), "glGetTexImage does not write past the texture level");
        }

        auto getCompressedTexImage = resolveNoHost<GetCompressedTexImageFn>("glGetCompressedTexImage");
        if(getCompressedTexImage != nullptr) {
            auto pixels = poisoned<unsigned char>(16);
            getCompressedTexImage(GL_TEXTURE_2D, 0, pixels.data());
            check(isZeroedBytes(pixels.data(), 12), "glGetCompressedTexImage zeroes the compressed level");
            check(isPoisonedBytes(pixels.data(), 12, 16),
                  "glGetCompressedTexImage does not write past the compressed level");
        }
    }

    // 10. The symbols without out-parameters are untouched: the no-op path
    //     must not write into the arguments of a symbol that has no
    //     out-parameter.
    {
        auto pointSize = resolveNoHost<PointSizeFn>("glPointSize");
        if(pointSize != nullptr) {
            pointSize(1.0f);
            check(true, "glPointSize is a no-op without out-parameters");
        }

        auto clearBufferiv = resolveNoHost<ClearBufferivFn>("glClearBufferiv");
        if(clearBufferiv != nullptr) {
            GLint value[4] = {1, 2, 3, 4};
            clearBufferiv(GL_COLOR, 0, value);
            check(value[0] == 1 && value[1] == 2 && value[2] == 3 && value[3] == 4,
                  "glClearBufferiv does not touch its input");
        }
    }

    // 11. A symbol the host does provide is still forwarded to the host.
    //     This has to run after the no-op test of the same symbol: the
    //     forwarder keeps the host pointer in a static slot.
    {
        void *symbol = fake_egl::resolveGuestGLSymbol(
                "glGenVertexArrays", reinterpret_cast<void *>(&hostGenVertexArrays));
        auto genVertexArrays = reinterpret_cast<GenNamesFn>(symbol);
        if(genVertexArrays == nullptr) {
            printf("FAIL - glGenVertexArrays is not resolved with a host pointer\n");
            failures++;
        } else {
            auto ids = poisoned<GLuint>(4);
            genVertexArrays(4, ids.data());
            check(ids[0] == 7 && ids[1] == 8 && ids[2] == 9 && ids[3] == 10,
                  "a symbol the host provides is forwarded to the host");
        }
    }

    if(failures != 0) {
        printf("GUEST_GL_OUTPARAMS_SELFTEST_FAILED (%d)\n", failures);
        return 1;
    }
    printf("GUEST_GL_OUTPARAMS_SELFTEST_OK\n");
    return 0;
}
