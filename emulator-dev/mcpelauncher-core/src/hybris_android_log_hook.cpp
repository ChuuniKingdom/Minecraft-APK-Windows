#include <mcpelauncher/hybris_utils.h>
#include <mcpelauncher/path_helper.h>
#include <mcpelauncher/linker.h>
#include <log.h>
#include <stdexcept>
#ifdef _WIN32
#include <mcpelauncher/guest_abi.h>
#endif

#ifndef _WIN32
enum class AndroidLogPriority {
    ANDROID_LOG_UNKNOWN = 0,
    ANDROID_LOG_DEFAULT,
    ANDROID_LOG_VERBOSE,
    ANDROID_LOG_DEBUG,
    ANDROID_LOG_INFO,
    ANDROID_LOG_WARN,
    ANDROID_LOG_ERROR,
    ANDROID_LOG_FATAL,
    ANDROID_LOG_SILENT
};

static LogLevel convertAndroidLogLevel(int level) {
    if (level <= (int) AndroidLogPriority::ANDROID_LOG_VERBOSE)
        return LogLevel::LOG_TRACE;
    if (level == (int) AndroidLogPriority::ANDROID_LOG_DEBUG)
        return LogLevel::LOG_DEBUG;
    if (level == (int) AndroidLogPriority::ANDROID_LOG_INFO)
        return LogLevel::LOG_INFO;
    if (level == (int) AndroidLogPriority::ANDROID_LOG_WARN)
        return LogLevel::LOG_WARN;
    if (level >= (int) AndroidLogPriority::ANDROID_LOG_ERROR)
        return LogLevel::LOG_ERROR;
    return LogLevel::LOG_ERROR;
}
static void __android_log_vprint(int prio, const char *tag, const char *fmt, va_list args) {
    Log::vlog(convertAndroidLogLevel(prio), tag, fmt, args);
}
static void __android_log_print(int prio, const char *tag, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    Log::vlog(convertAndroidLogLevel(prio), tag, fmt, args);
    va_end(args);
}
static void __android_log_write(int prio, const char *tag, const char *text) {
    Log::log(convertAndroidLogLevel(prio), tag, "%s", text);
}
static void __android_log_assert(const char* cond, const char* tag, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    if (fmt) {
        Log::vlog(LogLevel::LOG_ERROR, tag, fmt, args);
    } else {
        Log::log(LogLevel::LOG_ERROR, tag, "Assertion failed: %s", cond);
    }
    va_end(args);
    abort();
}

void HybrisUtils::hookAndroidLog() {
    linker::load_library("liblog.so", {
        {"__android_log_print", (void*) __android_log_print},
        {"__android_log_vprint", (void*) __android_log_vprint},
        {"__android_log_write", (void*) __android_log_write},
        {"__android_log_assert", (void*) __android_log_assert},
    });
}

#else // _WIN32

// Guests call these with the SysV ABI, so the registered values must be
// SysV functions. The two non-variadic ones are SysV shims directly; the
// variadic pair (__android_log_print / __android_log_assert) cannot be
// compiled SysV on Windows (va_start refused), so they live in the guest
// bridge ELF: MceSysV_LoadGuestBridge dlopens it and relocates its
// forwarders over this virtual library's symbol table.

static void __attribute__((sysv_abi)) win_android_log_vprint(int prio, const char *tag, const char *fmt, void *args) {
    std::string s = MceSysVFormat(fmt, args);
    Log::log(MceSysV_AndroidLogLevel(prio), tag, "%s", s.c_str());
}
static void __attribute__((sysv_abi)) win_android_log_write(int prio, const char *tag, const char *text) {
    Log::log(MceSysV_AndroidLogLevel(prio), tag, "%s", text ? text : "(null)");
}

void HybrisUtils::hookAndroidLog() {
    linker::load_library("liblog.so", {
        {"__android_log_vprint", (void*) win_android_log_vprint},
        {"__android_log_write", (void*) win_android_log_write},
        {"__android_log_assert_v", (void*) &MceSysV_android_log_assert_v},
    });
    // Loads the bridge ELF and injects __android_log_print / __android_log_assert
    // over the liblog.so table just registered. The loader explicitly checks
    // the executable directory before game-data/CWD fallbacks. Continuing
    // without these required variadic forwarders would fail later in a less
    // diagnosable relocation or, worse, dispatch with the wrong ABI.
    if(!MceSysV_LoadGuestBridge("bridge.so"))
        throw std::runtime_error("Required SysV guest bridge.so could not be loaded");
}

#endif // _WIN32