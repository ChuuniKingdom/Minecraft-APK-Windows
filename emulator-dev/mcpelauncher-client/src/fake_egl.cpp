#include "fake_egl.h"
#include "gl_core_patch.h"
#include "guest_gl.h"
#include "settings.h"
#include "imgui_ui.h"
#include <map>
#include <atomic>

#define __ANDROID__
#include <EGL/egl.h>
#undef __ANDROID__
#include <log.h>
#include <cstring>
#include <cctype>
#include <cstdlib>
#include <chrono>
#include <mutex>
#include <unordered_map>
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
    void *host = eglGetProcAddress(name);
    void *resolved = resolveGuestGLSymbol(name, host);
    Log::trace("FakeEGL", "guest GL resolve %-42s host=%p resolved=%p", name, host, resolved);
    return resolved;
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
// the host's core implementation.
//
// Two id-space problems have to be bridged:
//
//  * The guest is a GLES application and allocates its timer-query names in
//    the compatibility profile, where every unused integer is a legal query
//    object name. The names it uses (1, 2, ...) are therefore *not* names the
//    host handed out, and desktop GL runs the core profile, where
//    glQueryCounter rejects such a name with INVALID_OPERATION: the host
//    never records the timestamp and glGetQueryObject* leaves the caller's
//    buffer untouched. That is where the guest's "frame times" came from -
//    garbage values 1 microsecond apart instead of one frame (16 ms). The
//    port therefore owns a private id space and allocates the host names
//    with the host's own glGenQueries.
//
//  * The host's glQueryCounter takes (id, target) - the id first, exactly
//    like the EXT spelling - so the alias passes the mapped host name
//    through unchanged.
//
// When the host has no core entry point at all, the alias reports the query
// as complete instead of spinning, so the port can never be worse than the
// no-op it replaces.
// ---------------------------------------------------------------------------

namespace {

constexpr unsigned int kGlQueryResult = 0x8866;
constexpr unsigned int kGlQueryResultAvailable = 0x8867;
constexpr unsigned int kGlTimestamp = 0x8e28;

// The guest spins on the availability answer, so this is the last line of
// defence against a host that never completes the query.
constexpr unsigned int kMaxAvailabilityPolls = 512;

// Host entry points, resolved on first use: the GL context has to be current
// when the pointer is taken.
struct HostTimerQuery {
    void (*getQueryObjectiv)(unsigned int, unsigned int, int *) = nullptr;
    void (*getQueryObjectuiv)(unsigned int, unsigned int, unsigned int *) = nullptr;
    void (*getQueryObjectui64v)(unsigned int, unsigned int, unsigned long long *) = nullptr;
    void (*getQueryObjecti64v)(unsigned int, unsigned int, long long *) = nullptr;
    void (*queryCounter)(unsigned int, unsigned int) = nullptr;
    void (*queryCounterEXT)(unsigned int, unsigned int) = nullptr;
    void (*genQueries)(unsigned int, unsigned int *) = nullptr;
    void (*getInteger64v)(unsigned int, long long *) = nullptr;
    bool reported = false;
};

void *hostProc(const char *name) {
    return hostProcAddrFn ? hostProcAddrFn(name) : nullptr;
}

HostTimerQuery &hostTimerQuery() {
    static HostTimerQuery table;
    if(table.getQueryObjectiv == nullptr) {
        if(auto fn = reinterpret_cast<void (*)(unsigned int, unsigned int, int *)>(hostProc("glGetQueryObjectiv")))
            table.getQueryObjectiv = fn;
    }
    if(table.getQueryObjectuiv == nullptr) {
        if(auto fn = reinterpret_cast<void (*)(unsigned int, unsigned int, unsigned int *)>(hostProc("glGetQueryObjectuiv")))
            table.getQueryObjectuiv = fn;
    }
    if(table.getQueryObjectui64v == nullptr) {
        if(auto fn = reinterpret_cast<void (*)(unsigned int, unsigned int, unsigned long long *)>(hostProc("glGetQueryObjectui64v")))
            table.getQueryObjectui64v = fn;
    }
    if(table.getQueryObjecti64v == nullptr) {
        if(auto fn = reinterpret_cast<void (*)(unsigned int, unsigned int, long long *)>(hostProc("glGetQueryObjecti64v")))
            table.getQueryObjecti64v = fn;
    }
    if(table.queryCounter == nullptr) {
        if(auto fn = reinterpret_cast<void (*)(unsigned int, unsigned int)>(hostProc("glQueryCounter")))
            table.queryCounter = fn;
    }
    if(table.queryCounterEXT == nullptr) {
        if(auto fn = reinterpret_cast<void (*)(unsigned int, unsigned int)>(hostProc("glQueryCounterEXT")))
            table.queryCounterEXT = fn;
    }
    if(table.genQueries == nullptr) {
        if(auto fn = reinterpret_cast<void (*)(unsigned int, unsigned int *)>(hostProc("glGenQueries")))
            table.genQueries = fn;
    }
    if(table.getInteger64v == nullptr) {
        if(auto fn = reinterpret_cast<void (*)(unsigned int, long long *)>(hostProc("glGetInteger64v")))
            table.getInteger64v = fn;
    }
    if(!table.reported) {
        table.reported = true;
        Log::info("FakeEGL", "timer query host: getQueryObjectiv=%p getQueryObjectuiv=%p getQueryObjectui64v=%p queryCounter=%p queryCounterEXT=%p genQueries=%p getInteger64v=%p",
                  (void *)table.getQueryObjectiv, (void *)table.getQueryObjectuiv, (void *)table.getQueryObjectui64v,
                  (void *)table.queryCounter, (void *)table.queryCounterEXT, (void *)table.genQueries,
                  (void *)table.getInteger64v);
    }
    return table;
}

// The port's private query id space: the guest's id -> a name the host
// handed out with its own glGenQueries.
std::mutex timerQueryLock;
std::unordered_map<unsigned int, unsigned int> guestToHostQueryId;
std::unordered_map<unsigned int, unsigned int> guestQueryPolls;
std::unordered_map<unsigned int, bool> guestQueryStuck;
std::unordered_map<unsigned int, long long> lastTimerResult;
unsigned int nextPrivateQueryId = 0x40000000u;

bool timerQueryIdMapEnabled() {
    // Default on. MCPELAUNCHER_GL_QUERY_IDMAP=0 hands the guest's own query
    // id straight to the host, which is the behaviour from before the map
    // was introduced - so the two can be compared on a single binary.
    const char *value = std::getenv("MCPELAUNCHER_GL_QUERY_IDMAP");
    if(value == nullptr)
        return true;
    std::string text(value);
    for(auto &c : text)
        c = (char)std::tolower((unsigned char)c);
    return !(text == "0" || text == "off" || text == "false" || text == "no");
}

unsigned int hostQueryIdFor(unsigned int guestId) {
    if(!timerQueryIdMapEnabled())
        return guestId;
    std::lock_guard<std::mutex> lock(timerQueryLock);
    auto it = guestToHostQueryId.find(guestId);
    if(it != guestToHostQueryId.end())
        return it->second;
    auto &host = hostTimerQuery();
    unsigned int hostId = 0;
    if(host.genQueries != nullptr) {
        host.genQueries(1, &hostId);
        if(hostId == 0)
            hostId = nextPrivateQueryId++;
    } else {
        hostId = nextPrivateQueryId++;
    }
    guestToHostQueryId[guestId] = hostId;
    return hostId;
}

bool guestQueryKnown(unsigned int guestId) {
    if(!timerQueryIdMapEnabled())
        return true;
    std::lock_guard<std::mutex> lock(timerQueryLock);
    return guestToHostQueryId.find(guestId) != guestToHostQueryId.end();
}

// Counts the consecutive "not available" answers of one query. Returns true
// once the count passes the limit: the host is not going to complete that
// query, so the alias has to answer it itself instead of letting the guest
// spin for ever.
bool availabilityPollTimedOut(unsigned int guestId) {
    std::lock_guard<std::mutex> lock(timerQueryLock);
    unsigned int &count = guestQueryPolls[guestId];
    if(++count > kMaxAvailabilityPolls) {
        guestQueryStuck[guestId] = true;
        return true;
    }
    return false;
}

void resetAvailabilityPolls(unsigned int guestId) {
    std::lock_guard<std::mutex> lock(timerQueryLock);
    guestQueryPolls[guestId] = 0;
    guestQueryStuck.erase(guestId);
}

bool guestQueryIsStuck(unsigned int guestId) {
    std::lock_guard<std::mutex> lock(timerQueryLock);
    auto it = guestQueryStuck.find(guestId);
    return it != guestQueryStuck.end() && it->second;
}

// A/B arm (env MCPELAUNCHER_GL_QUERY_FORCE_AVAIL=1): mark a host query as
// complete on the first "not available" answer, in every glGetQueryObject*
// variant. Default off: only the iv variant has the 512-poll timeout forcing;
// the ui64v/i64v/uiv variants answer 0 forever for a host query that never
// completes, so a guest polling availability through them spins forever.
bool forceAvailEnabled() {
    static int v = [] {
        const char *e = std::getenv("MCPELAUNCHER_GL_QUERY_FORCE_AVAIL");
        return (e != nullptr && e[0] == '1') ? 1 : 0;
    }();
    return v == 1;
}

void forceQueryAvailable(unsigned int guestId) {
    std::lock_guard<std::mutex> lock(timerQueryLock);
    guestQueryStuck[guestId] = true;
}

// Monotonic nanosecond counter, used when the host cannot answer a timer
// query at all: the guest only needs a plausible elapsed time, and a stalled
// poll is much worse than an approximate one.
//
// The values are anchored to the host's own GL_TIMESTAMP, so that they live
// in the same epoch as the GL_TIMESTAMP the guest reads for itself - the
// guest compares the two.
unsigned long long syntheticTimerNanos() {
    static auto start = std::chrono::steady_clock::now();
    unsigned long long local = (unsigned long long)std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count();
    auto &host = hostTimerQuery();
    if(host.getInteger64v != nullptr) {
        long long hostStamp = 0;
        host.getInteger64v(kGlTimestamp, &hostStamp);
        if(hostStamp > 0) {
            static unsigned long long anchorHost = 0;
            static unsigned long long anchorLocal = 0;
            if(anchorHost == 0) {
                anchorHost = (unsigned long long)hostStamp;
                anchorLocal = local;
            }
            return anchorHost + (local - anchorLocal);
        }
    }
    return local;
}

std::atomic<unsigned int> timerQueryPollCount{0};
std::atomic<unsigned int> timerQueryCounterCount{0};

// The per-call logs below are capped at the first few entries, so a reader
// could mistake "no more log lines" for "the guest stopped polling".  A
// census line every N calls keeps the poll / counter rate measurable
// without flooding the log.
constexpr unsigned int timerQueryCensusPeriod = 500;

void noteTimerQueryPoll(const char *name, unsigned int id, unsigned int pname, long long value) {
    unsigned int poll = ++timerQueryPollCount;
    if(poll <= 4)
        Log::info("FakeEGL", "timer query: %s id=%u pname=0x%x value=%lld (poll #%u)", name, id, pname, value, poll);
    if((poll % timerQueryCensusPeriod) == 0)
        Log::info("FakeEGL", "timer query census: polls=%u counters=%u id=%u pname=0x%x value=%lld", poll,
                  timerQueryCounterCount.load(), id, pname, value);
    // A timestamp result is only useful together with its distance to the
    // previous one: that distance is the guest's frame time.
    if(pname == kGlQueryResult) {
        std::lock_guard<std::mutex> lock(timerQueryLock);
        auto it = lastTimerResult.find(id);
        long long delta = -1;
        if(it != lastTimerResult.end())
            delta = value - it->second;
        lastTimerResult[id] = value;
        if(poll <= 16)
            Log::info("FakeEGL", "timer result: %s id=%u value=%lld delta=%lld ns (#%u)", name, id, value, delta, poll);
    }
}

void noteTimerQueryCounter(unsigned int guestId, unsigned int target, unsigned int hostId) {
    unsigned int counter = ++timerQueryCounterCount;
    if(counter <= 4)
        Log::info("FakeEGL", "timer counter: guest id=%u target=0x%x -> host id=%u (#%u)", guestId, target, hostId, counter);
    if((counter % timerQueryCensusPeriod) == 0)
        Log::info("FakeEGL", "timer counter census: counters=%u polls=%u guest id=%u target=0x%x -> host id=%u", counter,
                  timerQueryPollCount.load(), guestId, target, hostId);
}

}  // namespace

// The guest reads the result of a timer query through glGetQueryObjectivEXT.
// It is aliased onto the host's core glGetQueryObjectiv, which understands
// the same enums (GL_QUERY_RESULT / GL_QUERY_RESULT_AVAILABLE).
//
// The guest's id is translated into a name the host handed out, because the
// guest's own names are not legal on the host (see the header comment).
void *makeGetQueryObjectivEXT() {
    return (void *)+[](unsigned int id, unsigned int pname, int *params) MCPE_CLIENT_GUEST_ABI {
        auto &host = hostTimerQuery();
        if(params == nullptr)
            return;
        if(host.getQueryObjectiv != nullptr && guestQueryKnown(id) && !guestQueryIsStuck(id)) {
            host.getQueryObjectiv(hostQueryIdFor(id), pname, params);
            if(pname == kGlQueryResultAvailable) {
                if(*params == 0) {
                    // The host will not complete this query: answer it here
                    // instead of letting the guest spin for ever.
                    if(forceAvailEnabled()) {
                        forceQueryAvailable(id);
                        *params = 1;
                    } else if(availabilityPollTimedOut(id))
                        *params = 1;
                } else {
                    resetAvailabilityPolls(id);
                }
            }
            noteTimerQueryPoll("glGetQueryObjectivEXT", id, pname, *params);
            return;
        }
        // No host entry point, an id the guest never started, or a query the
        // host abandoned: answer the poll instead of leaving the guest
        // waiting for a result that will never arrive.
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
        if(params == nullptr)
            return;
        if(host.getQueryObjectui64v != nullptr && guestQueryKnown(id) && !guestQueryIsStuck(id)) {
            host.getQueryObjectui64v(hostQueryIdFor(id), pname, params);
            if(pname == kGlQueryResultAvailable && *params == 0 && forceAvailEnabled()) {
                forceQueryAvailable(id);
                *params = 1;
            }
            noteTimerQueryPoll("glGetQueryObjectui64vEXT", id, pname, (long long)*params);
            return;
        }
        if(pname == kGlQueryResultAvailable)
            *params = 1;
        else if(pname == kGlQueryResult)
            *params = syntheticTimerNanos();
        noteTimerQueryPoll("glGetQueryObjectui64vEXT", id, pname, (long long)*params);
    };
}

void *makeGetQueryObjecti64vEXT() {
    return (void *)+[](unsigned int id, unsigned int pname, long long *params) MCPE_CLIENT_GUEST_ABI {
        auto &host = hostTimerQuery();
        if(params == nullptr)
            return;
        if(host.getQueryObjecti64v != nullptr && guestQueryKnown(id) && !guestQueryIsStuck(id)) {
            host.getQueryObjecti64v(hostQueryIdFor(id), pname, params);
            if(pname == kGlQueryResultAvailable && *params == 0 && forceAvailEnabled()) {
                forceQueryAvailable(id);
                *params = 1;
            }
            noteTimerQueryPoll("glGetQueryObjecti64vEXT", id, pname, *params);
            return;
        }
        if(pname == kGlQueryResultAvailable)
            *params = 1;
        else if(pname == kGlQueryResult)
            *params = (long long)syntheticTimerNanos();
        noteTimerQueryPoll("glGetQueryObjecti64vEXT", id, pname, *params);
    };
}

void *makeGetQueryObjectuivEXT() {
    return (void *)+[](unsigned int id, unsigned int pname, unsigned int *params) MCPE_CLIENT_GUEST_ABI {
        auto &host = hostTimerQuery();
        if(params == nullptr)
            return;
        if(host.getQueryObjectuiv != nullptr && guestQueryKnown(id) && !guestQueryIsStuck(id)) {
            host.getQueryObjectuiv(hostQueryIdFor(id), pname, params);
            if(pname == kGlQueryResultAvailable && *params == 0 && forceAvailEnabled()) {
                forceQueryAvailable(id);
                *params = 1;
            }
            noteTimerQueryPoll("glGetQueryObjectuivEXT", id, pname, (long long)*params);
            return;
        }
        if(pname == kGlQueryResultAvailable)
            *params = 1;
        else if(pname == kGlQueryResult)
            *params = (unsigned int)(syntheticTimerNanos() & 0xffffffff);
        noteTimerQueryPoll("glGetQueryObjectuivEXT", id, pname, (long long)*params);
    };
}

// The guest starts a timestamp query with glQueryCounterEXT(id, target).
// The host's glQueryCounter takes the very same two arguments (the Khronos
// registry defines glQueryCounterEXT as an alias of glQueryCounter), so the
// only thing that has to change is the id: the guest's names are not names
// the host knows.
void *makeQueryCounterEXT() {
    return (void *)+[](unsigned int id, unsigned int target) MCPE_CLIENT_GUEST_ABI {
        auto &host = hostTimerQuery();
        resetAvailabilityPolls(id);
        if(host.queryCounterEXT != nullptr) {
            unsigned int hostId = hostQueryIdFor(id);
            host.queryCounterEXT(hostId, target);
            noteTimerQueryCounter(id, target, hostId);
            return;
        }
        if(host.queryCounter != nullptr) {
            unsigned int hostId = hostQueryIdFor(id);
            host.queryCounter(hostId, target);
            noteTimerQueryCounter(id, target, hostId);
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

void *makeGetQueryObjecti64v() {
    return makeGetQueryObjecti64vEXT();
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
        fake_egl::guestProcOverrides["glGetQueryObjecti64vEXT"] = fake_egl::makeGetQueryObjecti64vEXT();
        fake_egl::guestProcOverrides["glQueryCounterEXT"] = fake_egl::makeQueryCounterEXT();
        fake_egl::guestProcOverrides["glGetQueryObjectiv"] = fake_egl::makeGetQueryObjectiv();
        fake_egl::guestProcOverrides["glGetQueryObjectuiv"] = fake_egl::makeGetQueryObjectuiv();
        fake_egl::guestProcOverrides["glGetQueryObjectui64v"] = fake_egl::makeGetQueryObjectui64v();
        fake_egl::guestProcOverrides["glGetQueryObjecti64v"] = fake_egl::makeGetQueryObjecti64v();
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
