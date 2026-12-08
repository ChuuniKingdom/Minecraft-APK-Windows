// Guest-callable SysV ABI shims (Windows build only).
// See guest_abi.h for the architecture notes.
#ifdef _WIN32

#include <mcpelauncher/guest_abi.h>
#include <mcpelauncher/linker.h>
#include <dlfcn.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <utility>
#include <stdexcept>
#include <mcpelauncher/path_helper.h>

// ---------------------------------------------------------------------------
// SysV va_list tag walker + printf-style formatter
// ---------------------------------------------------------------------------

namespace {

// System V AMD64 va_list as produced by guest ELF code compiled with a
// Linux target: a pointer to __va_list_tag {gp_offset, fp_offset,
// overflow_arg_area, reg_save_area}. reg_save_area layout: rdi,rsi,rdx,
// rcx,r8,r9 (8 bytes each), then xmm0..xmm7 (16 bytes each).
struct SysVVaTag {
    unsigned int gp_offset;
    unsigned int fp_offset;
    void* overflow_arg_area;
    void* reg_save_area;
};

unsigned long long SysVGp(SysVVaTag* tag) {
    unsigned long long val;
    if (tag->gp_offset < 48) {
        val = *(unsigned long long*)((char*)tag->reg_save_area + tag->gp_offset);
        tag->gp_offset += 8;
    } else {
        val = *(unsigned long long*)tag->overflow_arg_area;
        tag->overflow_arg_area = (char*)tag->overflow_arg_area + 8;
    }
    return val;
}

// Rebuilds one conversion spec verbatim from specStart (pointing at '%')
// up to convPos (the conversion char), dropping the ' flag (UCRT has no
// thousands separator) and appending conv. Width/precision digits survive
// verbatim; '*' widths/precisions are handled by the caller's arg order.
void BuildSpec(std::string& out, const char* specStart, const char* convPos, char conv) {
    out.push_back('%');
    for (const char* q = specStart + 1; q < convPos; q++) {
        if (*q != '\'')
            out.push_back(*q);
    }
    out.push_back(conv);
}

double SysVFp(SysVVaTag* tag) {
    double val;
    if (tag->fp_offset < 176) {
        val = *(double*)((char*)tag->reg_save_area + tag->fp_offset);
        tag->fp_offset += 16;
    } else {
        val = *(double*)tag->overflow_arg_area;
        tag->overflow_arg_area = (char*)tag->overflow_arg_area + 8;
    }
    return val;
}

} // namespace

std::string MceSysVFormat(const char* fmt, void* tag) {
    std::string out;
    if (!fmt)
        return out;
    SysVVaTag* va = (SysVVaTag*)tag;
    const char* p = fmt;
    char buf[512];
    while (*p) {
        if (*p != '%') {
            out.push_back(*p++);
            continue;
        }
        const char* specStart = p;
        p++; // '%'
        while (*p == '-' || *p == '+' || *p == ' ' || *p == '#' || *p == '0' || *p == '\'')
            p++; // flags (' is dropped below - UCRT lacks it)
        // Width
        bool widthStar = false;
        int width = 0;
        if (*p == '*') {
            widthStar = true;
            width = (int)SysVGp(va);
            p++;
        } else {
            width = (int)strtoul(p, (char**)&p, 10);
        }
        // Precision
        bool precStar = false;
        int prec = -1;
        if (*p == '.') {
            p++;
            if (*p == '*') {
                precStar = true;
                prec = (int)SysVGp(va);
                p++;
            } else {
                prec = (int)strtoul(p, (char**)&p, 10);
            }
        }
        (void)width; (void)prec; // '*' cases pass them as varargs below
        // Length modifier
        enum Length { LEN_NONE, LEN_HH, LEN_H, LEN_L, LEN_LL, LEN_Z, LEN_J, LEN_T, LEN_BIGL } len = LEN_NONE;
        switch (*p) {
        case 'h': p++; len = (*p == 'h') ? (p++, LEN_HH) : LEN_H; break;
        case 'l': p++; len = (*p == 'l') ? (p++, LEN_LL) : LEN_L; break;
        case 'z': p++; len = LEN_Z; break;
        case 'j': p++; len = LEN_J; break;
        case 't': p++; len = LEN_T; break;
        case 'L': p++; len = LEN_BIGL; break;
        default: break;
        }
        char conv = *p;
        if (conv == '\0')
            break;
        p++;
        const char* convPos = p - 1;

        if (conv == '%') {
            out.push_back('%');
            continue;
        }

        // Rebuild the spec verbatim: everything between '%' and the
        // conversion char, minus ' (UCRT has no thousands separator).
        // Width/precision digits survive; we always fetch 8 GP bytes, and
        // UCRT understands hh/h/l/ll/z/j/t, so the length modifier is
        // passed through unchanged.
        std::string s2;
        s2.reserve((size_t)(convPos - specStart) + 1);
        s2.push_back('%');
        for (const char* q = specStart + 1; q < convPos; q++) {
            if (*q != '\'')
                s2.push_back(*q);
        }
        s2.push_back(conv);

        // snprintf returns the would-be length on truncation; cap the
        // append so a long conversion cannot read past buf.
        auto appendFmt = [&](int n) {
            if (n < 0)
                return;
            size_t cnt = (size_t)n < sizeof(buf) ? (size_t)n : sizeof(buf) - 1;
            out.append(buf, cnt);
        };

        // T81bd fix: the guest is a Linux target where `long` is 64-bit, but
        // UCRT `long` is 32-bit. We always fetch the full 8 GP bytes, so a
        // lone `l` modifier must be normalized to `ll` or values above
        // 2^31 (and sign extension) get truncated. z/j/t already mean
        // 64-bit types on Win64 and pass through safely.
        if (conv == 'd' || conv == 'i' || conv == 'u' || conv == 'o' ||
            conv == 'x' || conv == 'X') {
            for (size_t k = 1; k + 1 < s2.size(); k++) {
                if (s2[k] == 'l' && s2[k + 1] != 'l') {
                    s2.insert(k, 1, 'l');
                    break;
                }
            }
        }

        switch (conv) {
        case 'd': case 'i': case 'u': case 'o': case 'x': case 'X': {
            unsigned long long raw = SysVGp(va);
            bool signedConv = (conv == 'd' || conv == 'i');
            bool wide = (len == LEN_L || len == LEN_LL || len == LEN_Z || len == LEN_J || len == LEN_T);
            long long sv = signedConv ? (wide ? (long long)raw : (long long)(int)(unsigned)raw)
                                      : 0;
            unsigned long long uv = !signedConv ? (wide ? raw : (unsigned long long)(unsigned)raw)
                                                : 0;
            int n;
            if (signedConv) {
                if (widthStar && precStar)      n = snprintf(buf, sizeof(buf), s2.c_str(), width, prec, sv);
                else if (widthStar)             n = snprintf(buf, sizeof(buf), s2.c_str(), width, sv);
                else if (precStar)              n = snprintf(buf, sizeof(buf), s2.c_str(), prec, sv);
                else                            n = snprintf(buf, sizeof(buf), s2.c_str(), sv);
            } else {
                if (widthStar && precStar)      n = snprintf(buf, sizeof(buf), s2.c_str(), width, prec, uv);
                else if (widthStar)             n = snprintf(buf, sizeof(buf), s2.c_str(), width, uv);
                else if (precStar)              n = snprintf(buf, sizeof(buf), s2.c_str(), prec, uv);
                else                            n = snprintf(buf, sizeof(buf), s2.c_str(), uv);
            }
            appendFmt(n);
            break;
        }
        case 'c': {
            std::string s2;
            BuildSpec(s2, specStart, convPos, conv);
            int n = snprintf(buf, sizeof(buf), s2.c_str(), (int)(unsigned char)SysVGp(va));
            appendFmt(n);
            break;
        }
        case 's': {
            const char* s = (const char*)SysVGp(va);
            if (!s) s = "(null)";
            std::string s2;
            BuildSpec(s2, specStart, convPos, conv);
            int n;
            if (widthStar && precStar)      n = snprintf(buf, sizeof(buf), s2.c_str(), width, prec, s);
            else if (widthStar)             n = snprintf(buf, sizeof(buf), s2.c_str(), width, s);
            else if (precStar)              n = snprintf(buf, sizeof(buf), s2.c_str(), prec, s);
            else                            n = snprintf(buf, sizeof(buf), s2.c_str(), s);
            appendFmt(n);
            break;
        }
        case 'p': {
            void* pv = (void*)SysVGp(va);
            std::string s2;
            BuildSpec(s2, specStart, convPos, conv);
            int n = snprintf(buf, sizeof(buf), s2.c_str(), pv);
            appendFmt(n);
            break;
        }
        case 'f': case 'F': case 'e': case 'E': case 'g': case 'G': case 'a': case 'A': {
            double d = SysVFp(va);
            std::string s2;
            BuildSpec(s2, specStart, convPos, conv);
            int n;
            if (widthStar && precStar)      n = snprintf(buf, sizeof(buf), s2.c_str(), width, prec, d);
            else if (widthStar)             n = snprintf(buf, sizeof(buf), s2.c_str(), width, d);
            else if (precStar)              n = snprintf(buf, sizeof(buf), s2.c_str(), prec, d);
            else                            n = snprintf(buf, sizeof(buf), s2.c_str(), d);
            appendFmt(n);
            break;
        }
        case 'n':
            // Never hand guest code a write primitive into host memory.
            break;
        default:
            // Unknown conversion - emit it verbatim.
            out.append(specStart, p - specStart);
            break;
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// Log helpers
// ---------------------------------------------------------------------------

LogLevel MceSysV_AndroidLogLevel(int prio) {
    enum AndroidLogPriority {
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
    if (prio <= (int) ANDROID_LOG_VERBOSE)
        return LogLevel::LOG_TRACE;
    if (prio == (int) ANDROID_LOG_DEBUG)
        return LogLevel::LOG_DEBUG;
    if (prio == (int) ANDROID_LOG_INFO)
        return LogLevel::LOG_INFO;
    if (prio == (int) ANDROID_LOG_WARN)
        return LogLevel::LOG_WARN;
    if (prio >= (int) ANDROID_LOG_ERROR)
        return LogLevel::LOG_ERROR;
    return LogLevel::LOG_ERROR;
}

void __attribute__((sysv_abi)) MceSysV_vlog(int level, const char* tag, const char* text, void* args) {
    std::string s = MceSysVFormat(text, args);
    Log::log((LogLevel)level, tag, "%s", s.c_str());
}

void __attribute__((sysv_abi)) MceSysV_log_placeholder(int level, const char* tag, const char* text) {
    (void)level; (void)tag;
    // Replaced by the guest bridge's variadic forwarder once loaded; if a
    // guest still reaches this, it called mcpelauncher_log with arguments
    // that would land here unformatted - log that fact without crashing.
    Log::warn("Bridge", "mcpelauncher_log called before the SysV bridge was loaded: %s", text ? text : "(null)");
}

void __attribute__((sysv_abi)) MceSysV_android_log_vprint(int prio, const char* tag, const char* fmt, void* args) {
    std::string s = MceSysVFormat(fmt, args);
    Log::log(MceSysV_AndroidLogLevel(prio), tag, "%s", s.c_str());
}

void __attribute__((sysv_abi)) MceSysV_android_log_write(int prio, const char* tag, const char* text) {
    Log::log(MceSysV_AndroidLogLevel(prio), tag, "%s", text ? text : "(null)");
}

void __attribute__((sysv_abi)) MceSysV_android_log_assert_v(const char* cond, const char* tag, const char* fmt, void* args) {
    if (fmt) {
        std::string s = MceSysVFormat(fmt, args);
        Log::log(LogLevel::LOG_ERROR, tag, "%s", s.c_str());
    } else {
        Log::log(LogLevel::LOG_ERROR, tag, "Assertion failed: %s", cond ? cond : "(null)");
    }
    abort();
}

// ---------------------------------------------------------------------------
// dl / linker wrappers (guest-callable)
// ---------------------------------------------------------------------------

// T81bd: route through the emulator's own linker (linker::dlopen resolves both
// guest ELF files and virtual symbol libraries; the host has no dlopen on
// Windows, and even on Linux plain dlopen would bypass the guest linker).
void* __attribute__((sysv_abi)) MceSysV_dlopen(const char* filename, int flags) {
    return linker::dlopen(filename, flags);
}

void* __attribute__((sysv_abi)) MceSysV_dlsym(void* handle, const char* symbol) {
    return linker::dlsym(handle, symbol);
}

int __attribute__((sysv_abi)) MceSysV_dlclose(void* handle) {
    return linker::dlclose(handle);
}

int __attribute__((sysv_abi)) MceSysV_unload_library(void* handle) {
    return linker::unload_library(handle);
}

int __attribute__((sysv_abi)) MceSysV_dlclose_unlocked(void* handle) {
    return linker::dlclose_unlocked(handle);
}

// ---------------------------------------------------------------------------
// Guest bridge ELF loader + variadic forwarder injection
// ---------------------------------------------------------------------------

namespace {

std::string ResolveGuestBridgePath(const std::string& path) {
    // Explicit paths are authoritative. A bare bridge name is a runtime
    // resource: prefer the executable directory, even when PathInfo selected
    // the game CWD as overrideDataDir. findDataFile alone skips appDir in that
    // mode, which used to make a correctly deployed bridge invisible.
    if(path.find_first_of("/\\") != std::string::npos)
        return path;
    std::string app_path = PathHelper::getAppDir() + "/" + path;
    if(PathHelper::fileExists(app_path))
        return app_path;
    try {
        return PathHelper::findDataFile(path);
    } catch(const std::exception&) {
        return path; // Final CWD-relative fallback; dlopen reports the error.
    }
}

} // namespace

bool MceSysV_LoadGuestBridge(const std::string& path) {
    std::string bridge_path = ResolveGuestBridgePath(path);
    void* bridge = linker::dlopen(bridge_path.c_str(), RTLD_NOW);
    if (!bridge) {
        Log::error("Bridge", "Failed to load SysV bridge %s: %s", bridge_path.c_str(), linker::dlerror());
        return false;
    }
    void* fwd_print = linker::dlsym(bridge, "__android_log_print");
    void* fwd_assert = linker::dlsym(bridge, "__android_log_assert");
    void* fwd_log = linker::dlsym(bridge, "mcpelauncher_log");
    if (!fwd_print || !fwd_assert || !fwd_log) {
        Log::error("Bridge", "SysV bridge %s missing forwarders", bridge_path.c_str());
        return false;
    }
    // Inject the bridge's exports over the virtual libraries' symbol tables
    // so every later guest (mods, libminecraftpe.so) resolves the variadic
    // entry points to the SysV-correct forwarders.
    void* liblog = linker::dlopen("liblog.so", RTLD_NOLOAD);
    if (liblog)
        linker::relocate(liblog, {{"__android_log_print", fwd_print},
                                  {"__android_log_assert", fwd_assert}});
    else
        Log::error("Bridge", "liblog.so not registered - variadic log symbols unresolved");
    void* libmod = linker::dlopen("libmcpelauncher_mod.so", RTLD_NOLOAD);
    if (libmod)
        linker::relocate(libmod, {{"mcpelauncher_log", fwd_log}});
    else
        Log::error("Bridge", "libmcpelauncher_mod.so not registered - mcpelauncher_log unresolved");
    if(!liblog || !libmod)
        return false;

    // GAMMA's libc variadic forwarders (bridge-libc.so, same pattern as the
    // log bridge): printf/fprintf/sprintf/snprintf/scanf/fscanf/sscanf/
    // swprintf/asprintf go through a guest ELF whose UND imports resolve from
    // the libc.so virtual library, so the guest calls real variadic SysV code
    // instead of the host's Win64 ABI. Optional: stage 4 has no
    // bridge-libc.so and must not depend on it - a failed load skips the
    // injection silently.
    // DT_NEEDED order: bridge-libc.so needs libc.so, and libc.so is
    // registered before this function runs, so the dlopen order below is safe.
    {
        void* libc_bridge = nullptr;
        std::string libc_bridge_path = ResolveGuestBridgePath("bridge-libc.so");
        try {
            libc_bridge = linker::dlopen(libc_bridge_path.c_str(), RTLD_NOW);
        } catch (const std::exception& error) {
            Log::warn("Bridge", "bridge-libc.so load failed: %s", error.what());
        }
        if (libc_bridge) {
            void* libc_lib = linker::dlopen("libc.so", RTLD_NOLOAD);
            if (libc_lib) {
                static const std::pair<const char*, const char*> variadic[] = {
                    {"printf", "printf"}, {"fprintf", "fprintf"}, {"sprintf", "sprintf"},
                    {"snprintf", "snprintf"}, {"scanf", "scanf"}, {"fscanf", "fscanf"},
                    {"sscanf", "sscanf"}, {"swprintf", "swprintf"},
                    {"asprintf", "asprintf"},
                };
                constexpr size_t expectedVariadicCount =
                        sizeof(variadic) / sizeof(variadic[0]);
                std::unordered_map<std::string, void*> entries;
                for (const auto& pair : variadic) {
                    void* forwarder = linker::dlsym(libc_bridge, pair.second);
                    if (forwarder) entries[pair.first] = forwarder;
                }
                if (!entries.empty())
                    linker::relocate(libc_lib, entries);
                if(entries.size() == expectedVariadicCount)
                    Log::info("Bridge", "libc variadic forwarders: %zu of %zu injected",
                              entries.size(), expectedVariadicCount);
                else
                    Log::warn("Bridge", "libc variadic forwarders incomplete: %zu of %zu injected",
                              entries.size(), expectedVariadicCount);
            } else {
                Log::error("Bridge", "libc.so not registered - bridge-libc forwarders skipped");
            }
        } else {
            Log::info("Bridge", "bridge-libc.so not present - libc variadic direct shims stay");
        }
    }
    Log::info("Bridge", "SysV variadic bridge active (liblog + mod API)");
    return true;
}

#else // !_WIN32
// Intentionally empty on non-Windows builds: the original host functions
// stay registered directly.
#endif
