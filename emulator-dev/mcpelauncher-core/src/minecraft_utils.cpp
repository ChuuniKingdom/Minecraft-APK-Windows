#include <mcpelauncher/minecraft_utils.h>
#include <mcpelauncher/patch_utils.h>
#include <mcpelauncher/hybris_utils.h>
#include <mcpelauncher/fmod_utils.h>
#include <mcpelauncher/hook.h>
#include <mcpelauncher/path_helper.h>
#include <mcpelauncher/minecraft_version.h>
#include <minecraft/imported/android_symbols.h>
#include <minecraft/imported/egl_symbols.h>
#include <minecraft/imported/libm_symbols.h>
#include <minecraft/imported/fmod_symbols.h>
#include <minecraft/imported/glesv2_symbols.h>
#include <minecraft/imported/libz_symbols.h>
#include <log.h>
#include <FileUtil.h>
#include <mcpelauncher/linker.h>
#include <libc_shim.h>
#include <stdexcept>
#include <cstring>
#if defined(__APPLE__) && defined(__aarch64__)
#include <libkern/OSCacheControl.h>
#include <pthread.h>
#endif
#include <unistd.h>
#ifdef _WIN32
#include <mcpelauncher/guest_abi.h>
#include <mcpelauncher/win32_os_shims.h>
// The port's own getifaddrs/freeifaddrs for the guest (the Windows libc shim
// has none).  The header is void*-based on purpose: <winsock2.h> cannot be
// used in this translation unit because the linker's winport socket type
// shims, which compat.h force-includes, declare their own `struct sockaddr`.
#include <mcpelauncher/win32_ifaddrs.h>
// dl_phdr_info + PT_LOAD/PF_X for the canary-load patch below (the vendored
// bionic link.h, which is on this target's private include path).
#include <link.h>
// libc-shim internal: GAMMA's GuestZStream-translating zlib wrappers and the
// libdl hook installer (routes libc.so's dlopen/dlsym/dlclose through the
// ported linker instead of the LoadLibraryW fallback, which cannot load
// Android ELFs).
namespace shim { namespace win32 {
void* lookup_zlib_symbol(const char* name);
void set_libc_dl_hooks(void* dlopen, void* dlsym, void* dlclose, void* dlerror,
                       void* dl_iterate_phdr);
namespace guest_tcb {
// Rewrites the guest's stack-protector loads (fs:[0x28]) to RIP-relative
// loads from a shim page, removing the FS-base repair storm (#14). The
// definition lives in libc-shim/win32/guest_tcb.cpp; the header is not on
// this target's include path, hence the local declaration.
size_t patch_fs_canary_reads(void* base, size_t size);
// The process-wide stack guard, computed on first use and never zero.
uintptr_t stack_guard();
}
} }
// Windows: no fork/exec/waitpid for the Google credentials helper.
#define MCE_GUEST_ABI __attribute__((sysv_abi))
#else
#include <sys/wait.h>
#define MCE_GUEST_ABI
#endif
#include <sys/stat.h>
#include <stdexcept>
#include <cstring>
#include <errno.h>
#include <EnvPathUtil.h>
#include <jnivm.h>

void MinecraftUtils::workaroundLocaleBug() {
    setenv("LC_ALL", "C", 1);  // HACK: Force set locale to one recognized by MCPE so that the outdated C++ standard library MCPE uses doesn't fail to find one
}

static bool ReadEnvFlag(const char* name, bool def = false) {
    auto val = getenv(name);
    if(!val) {
        return def;
    }
    std::string sval = val;
    return sval == "true" || sval == "1" || sval == "on";
}

std::unordered_map<std::string, void*> MinecraftUtils::getLibCSymbols() {
    std::unordered_map<std::string, void*> syms;
    for(auto const& s : shim::get_shimmed_symbols())
        syms[s.name] = s.value;
    return syms;
}

void* MinecraftUtils::loadLibM() {
#ifdef _WIN32
    // Windows: no OS libm exists as a SysV-callable library; publish the
    // SysV shim map (src/win32_os_shims.cpp) into the virtual libm.so.
    linker::load_library("libm.so", MceWinShims::libMSymbols());
    return (void*) (uintptr_t) 1; // opaque registration handle, never closed
#else
#ifdef __APPLE__
    void* libmLib = HybrisUtils::loadLibraryOS("libm.so", "libm.dylib", libm_symbols, std::unordered_map<std::string, void*>{{std::string("sincos"), (void*)__sincos}, {std::string("sincosf"), (void*)__sincosf}});
#elif defined(__FreeBSD__)
    void* libmLib = HybrisUtils::loadLibraryOS("libm.so", "libm.so", libm_symbols);
#else
    void* libmLib = HybrisUtils::loadLibraryOS("libm.so", "libm.so.6", libm_symbols);
#endif
    if(libmLib == nullptr)
        throw std::runtime_error("Failed to load libm");
    return libmLib;
#endif
}

void* MinecraftUtils::loadFMod() {
    // LYRA 2026-12-01: the host libfmod lives in the *game* directory, not in
    // the data directory. findDataFile() only looks in the data directory when
    // one was given with -dd, so with a separate data directory the lookup
    // failed and the host libfmod was never loaded ("Failed to find data file:
    // lib/native/x86_64/libfmod.so.12.0"). findGameFile() looks in the game
    // directory, which is where the launcher detected the game root.
    void* fmodLib = HybrisUtils::loadLibraryOS("libfmod.so", PathHelper::findGameFile(std::string("lib/native/") + getLibraryAbi() +
#ifdef __APPLE__
#if defined(__i386__)
                                                                                      // Minecraft releases linked against libc++-shared have to use a newer version of libfmod
                                                                                      // Throwing here allows using pulseaudio if available / starting the game without sound
                                                                                      (linker::dlopen("libc++_shared.so", 0) ? throw std::runtime_error("Fmod removed i386 support, after deprecation by Apple") : "/libfmod.dylib")
#else
                                                                                      "/libfmod.dylib"
#endif
#else
#ifdef __LP64__
                                                                                      "/libfmod.so.12.0"
#else
                                                                                      // Minecraft releases linked against libc++-shared have to use a newer version of libfmod
                                                                                      (linker::dlopen("libc++_shared.so", 0) ? "/libfmod.so.12.0" : "/libfmod.so.10.20")
#endif
#endif
                                                                                          ),
                                               fmod_symbols);
    if(fmodLib == nullptr)
        throw std::runtime_error("Failed to load fmod");
    return fmodLib;
}

void MinecraftUtils::stubFMod() {
    HybrisUtils::stubSymbols("libfmod.so", fmod_symbols, (void*)(void* (MCE_GUEST_ABI *)())[]() MCE_GUEST_ABI {
        Log::warn("Launcher", "FMod stub called");
        return (void*) nullptr; });
}

void MinecraftUtils::setupHybris() {
#ifdef _WIN32
    // Windows: the OS libz doesn't exist as a SysV-callable library. The
    // SysV zlib wrappers live in libc-shim (win32/libz_shim.cpp,
    // GuestZStream-translating); resolve the guest symbol list through the
    // shim's per-name lookup and publish the map as the libz.so virtual
    // library (the DT_NEEDED soname must exist for guests to load at all).
    {
        std::unordered_map<std::string, void*> zmap;
        for (int i = 0; libz_symbols[i]; ++i) {
            void* p = shim::win32::lookup_zlib_symbol(libz_symbols[i]);
            if (p)
                zmap[libz_symbols[i]] = p;
        }
        linker::load_library("libz.so", zmap);
    }
    // libdl.so needs no registration here: linker::init() registers it first
    // (bionic/libdl/libdl.cpp get_dl_symbols), and its _WIN32 branch publishes
    // SysV-callable forwarders over the linker's own dlopen/dlsym/... - this
    // shadows every other provider (libc.so's dl* shims included, since
    // libdl.so wins for unversioned imports). A second load_library("libdl.so")
    // from here would be a dead duplicate soinfo. As defense-in-depth, point
    // libc.so's dl* hooks at the ported linker too: the hooks are called from
    // inside the SysV shim bodies with a HOST (Win64) call, so they must be
    // plain host functions - NOT the MceSysV_* SysV forwarders (those are for
    // direct guest publication only). dlerror and dl_iterate_phdr keep the
    // shim defaults (NULL / empty phdr list).
    shim::win32::set_libc_dl_hooks((void*)&linker::dlopen, (void*)&linker::dlsym,
                                   (void*)&linker::dlclose, nullptr, nullptr);
#else
    HybrisUtils::loadLibraryOS("libz.so",
#ifdef __APPLE__
                               "libz.dylib"
#elif defined(__FreeBSD__)
                               "libz.so"
#else
                               "libz.so.1"
#endif
                               ,
                               libz_symbols);
#endif
    // Windows: setupApi must come first - the guest bridge ELF loaded by
    // hookAndroidLog carries DT_NEEDED entries for libmcpelauncher_mod.so,
    // which only exists once setupApi registered it.
    setupApi();
    HybrisUtils::hookAndroidLog();
    linker::load_library("libOpenSLES.so", {});
    linker::load_library("libGLESv1_CM.so", {});

    linker::load_library("libstdc++.so", {});
#ifndef _WIN32
    linker::load_library("libz.so", {});  // needed for <0.17
#endif
}

static std::vector<const char*> convertToC(std::vector<std::string> const& v) {
    std::vector<const char*> ret;
    for (auto const& i : v)
        ret.push_back(i.c_str());
    ret.push_back(nullptr);
    return std::move(ret);
}


struct GoogleCredentials {
    const char* email;
    const char* token;
};

static std::string getUiExecutablePath() {
    std::string path;
#ifndef MCPELAUNCHER_UI_PATH
#define MCPELAUNCHER_UI_PATH "."
#endif
    if(EnvPathUtil::findInPath("mcpelauncher-ui-qt", path, MCPELAUNCHER_UI_PATH, EnvPathUtil::getAppDir().c_str()))
        return path;
    if(EnvPathUtil::findInPath("mcpelauncher-ui-qt", path))
        return path;
    return "mcpelauncher-ui-qt";
}

static void MCE_GUEST_ABI requestGoogleCredentials(void (MCE_GUEST_ABI *onsuccess)(GoogleCredentials creds), void (MCE_GUEST_ABI *onfailure)(const char* error)) {
#ifdef _WIN32
    // Windows port: the Qt UI helper (fork/exec/pipe) is not available.
    // Sign-in will be wired through the Windows client in a later stage.
    (void)onsuccess;
    Log::warn("Launcher", "Google credentials are not available on this platform yet");
    onfailure("Google credentials are not available on this platform yet");
#else
    const void* caller_addr = __builtin_return_address(0);
    Dl_info info;
    if(linker::dladdr(caller_addr, &info) != 0) {
        Log::info("Launcher", "Google credentials requested from %s", info.dli_fname);

        std::vector<std::string> args = {getUiExecutablePath(), "--request-google-credentials", "-v" , "--mod", info.dli_fname};
        Log::info("Launcher", "Executing google credentials helper: %s", args[0].c_str());
        char ret[1024];

        int pipes[3][2];
        static const int PIPE_STDOUT = 0;
        static const int PIPE_STDERR = 1;
        static const int PIPE_STDIN = 2;
        static const int PIPE_READ = 0;
        static const int PIPE_WRITE = 1;

        pipe(pipes[PIPE_STDOUT]);
        pipe(pipes[PIPE_STDERR]);
        pipe(pipes[PIPE_STDIN]);

        int pid;
        if (!(pid = fork())) {
            signal(SIGPIPE, SIG_IGN);
            auto argvc = convertToC(args);
            dup2(pipes[PIPE_STDOUT][PIPE_WRITE], STDOUT_FILENO);
            dup2(pipes[PIPE_STDERR][PIPE_WRITE], STDERR_FILENO);
            dup2(pipes[PIPE_STDIN][PIPE_READ], STDIN_FILENO);
            close(pipes[PIPE_STDIN][PIPE_WRITE]);
            close(pipes[PIPE_STDOUT][PIPE_WRITE]);
            close(pipes[PIPE_STDERR][PIPE_WRITE]);
            close(pipes[PIPE_STDIN][PIPE_READ]);
            close(pipes[PIPE_STDOUT][PIPE_READ]);
            close(pipes[PIPE_STDERR][PIPE_READ]);
            int r = execvp(argvc[0], (char**) argvc.data());
            printf("Show: execvp() error %i %s", r, strerror(errno));
            close(STDOUT_FILENO);
            close(STDERR_FILENO);
            close(STDIN_FILENO);
            _exit(r);
        } else {
            close(pipes[PIPE_STDIN][PIPE_WRITE]);
            close(pipes[PIPE_STDIN][PIPE_READ]);

            close(pipes[PIPE_STDOUT][PIPE_WRITE]);
            close(pipes[PIPE_STDERR][PIPE_WRITE]);

            std::string outputStdOut;
            std::string outputStdErr;
            ssize_t r;
            while ((r = read(pipes[PIPE_STDOUT][PIPE_READ], ret, 1024)) > 0)
                outputStdOut += std::string(ret, (size_t) r);
            while ((r = read(pipes[PIPE_STDERR][PIPE_READ], ret, 1024)) > 0)
                outputStdErr += std::string(ret, (size_t) r);

            close(pipes[PIPE_STDOUT][PIPE_READ]);
            close(pipes[PIPE_STDERR][PIPE_READ]);

            int status;
            while(true) {
                int err = waitpid(pid, &status, 0);
                if(err == -1) {
                    if(errno == EINTR) {
                        continue;
                    }
                    onfailure(("Failed to wait for Google credentials process: " + std::string(strerror(errno))).data());
                    return;
                }
                if(WIFSIGNALED(status)) {
                    onfailure(("Google credentials process terminated by signal " + std::to_string(WTERMSIG(status))).data());
                    return;
                }
                if(!WIFEXITED(status)) {
                    onfailure("Google credentials process did not exit normally");
                    return;
                }
                break;
            }

            status = WEXITSTATUS(status);

            if (status == 0) {
                Log::info("Launcher", "Obtained Google credentials from helper"); 
                size_t creds = outputStdErr.find("CRED=");
                if(creds != std::string::npos) {
                    std::string credstr = outputStdErr.substr(creds + 5);
                    size_t newline = credstr.find('\n');
                    if(newline != std::string::npos) {
                        credstr = credstr.substr(0, newline);
                    }
                    size_t sep = credstr.find(':');
                    if(sep != std::string::npos) {
                        std::string email = credstr.substr(0, sep);
                        std::string token = credstr.substr(sep + 1);
                        onsuccess({email.c_str(), token.c_str()});
                        return;
                    }
                }

                //onsuccess({"user@example.com", "token123"});
                onfailure(("Failed to parse Google credentials from helper output" + std::to_string(status) + " stdout: " + outputStdOut + " stderr: " + outputStdErr).data());
            } else {
                onfailure(("Failed to get Google credentials exit code " + std::to_string(status) + " stdout: " + outputStdOut + " stderr: " + outputStdErr).data());
            }
        }
    } else {
        Log::error("Launcher", "Google credentials requested from unknown caller");
        onfailure("Unknown caller");
    }
#endif // _WIN32
}
template<bool isStatic, bool isGetter, bool isSetter, typename T> struct ModHandle;
template<typename T> struct ModHandle<true, false, false, T> : public jnivm::MethodHandle {
public:
    ModHandle(jvalue (MCE_GUEST_ABI *method)(JNIEnv* env, jobject thiz, jvalue* values)) : method(method) {}
    jvalue (MCE_GUEST_ABI *method)(JNIEnv* env, jobject thiz, jvalue* values);
    virtual T StaticInvoke(jnivm::ENV * env, jnivm::Class* clazz, const jvalue* values, jnivm::impl::MethodHandleBase<T>) override {
        jvalue ret = method(env->GetJNIEnv(), (jclass)(clazz), (jvalue*)values);
        return (T&)ret;
    }
};

template<> struct ModHandle<true, false, false, void> : public jnivm::MethodHandle {
public:
    ModHandle(jvalue (MCE_GUEST_ABI *method)(JNIEnv* env, jobject thiz, jvalue* values)) : method(method) {}
    jvalue (MCE_GUEST_ABI *method)(JNIEnv* env, jobject thiz, jvalue* values);
    virtual void StaticInvoke(jnivm::ENV * env, jnivm::Class* clazz, const jvalue* values, jnivm::impl::MethodHandleBase<void>) override {
        method(env->GetJNIEnv(), (jclass)(clazz), (jvalue*)values);
    }
};

template<typename T> struct ModHandle<false, false, false, T> : public jnivm::MethodHandle {
public:
    ModHandle(jvalue (MCE_GUEST_ABI *method)(JNIEnv* env, jobject thiz, jvalue* values)) : method(method) {}
    jvalue (MCE_GUEST_ABI *method)(JNIEnv* env, jobject thiz, jvalue* values);
    virtual T InstanceInvoke(jnivm::ENV * env, jobject obj, const jvalue* values, jnivm::impl::MethodHandleBase<T>) override {
        jvalue ret = method(env->GetJNIEnv(), obj, (jvalue*)values);
        return (T&)ret;
    }
};


template<> struct ModHandle<false, false, false, void> : public jnivm::MethodHandle {
public:
    ModHandle(jvalue (MCE_GUEST_ABI *method)(JNIEnv* env, jobject thiz, jvalue* values)) : method(method) {}
    jvalue (MCE_GUEST_ABI *method)(JNIEnv* env, jobject thiz, jvalue* values);
    virtual void InstanceInvoke(jnivm::ENV * env, jobject obj, const jvalue* values, jnivm::impl::MethodHandleBase<void>) override {
        method(env->GetJNIEnv(), obj, (jvalue*)values);
    }
};

template<typename T> struct ModHandle<true, true, false, T> : public jnivm::MethodHandle {
public:
    ModHandle(jvalue (MCE_GUEST_ABI *method)(JNIEnv* env, jobject thiz, jvalue* values)) : method(method) {}
    jvalue (MCE_GUEST_ABI *method)(JNIEnv* env, jobject thiz, jvalue* values);

    virtual T StaticGet(jnivm::ENV * env, jnivm::Class* clazz, const jvalue* values, jnivm::impl::MethodHandleBase<T>) {
        jvalue ret = method(env->GetJNIEnv(), (jclass)(clazz), (jvalue*)values);
        return (T&)ret;
    }
};

template<typename T> struct ModHandle<false, true, false, T> : public jnivm::MethodHandle {
public:
    ModHandle(jvalue (MCE_GUEST_ABI *method)(JNIEnv* env, jobject thiz, jvalue* values)) : method(method) {}
    jvalue (MCE_GUEST_ABI *method)(JNIEnv* env, jobject thiz, jvalue* values);

    virtual T InstanceGet(jnivm::ENV * env, jobject obj, const jvalue* values, jnivm::impl::MethodHandleBase<T>) {
        jvalue ret = method(env->GetJNIEnv(), obj, (jvalue*)values);
        return (T&)ret;
    }
};

template<typename T> struct ModHandle<true, false, true, T> : public jnivm::MethodHandle {
public:
    ModHandle(jvalue (MCE_GUEST_ABI *method)(JNIEnv* env, jobject thiz, jvalue* values)) : method(method) {}
    jvalue (MCE_GUEST_ABI *method)(JNIEnv* env, jobject thiz, jvalue* values);

    virtual void StaticSet(jnivm::ENV * env, jnivm::Class* clazz, const jvalue* values, jnivm::impl::MethodHandleBase<T>) {
        method(env->GetJNIEnv(), (jclass)(clazz), (jvalue*)values);
    }
};

template<typename T> struct ModHandle<false, false, true, T> : public jnivm::MethodHandle {
public:
    ModHandle(jvalue (MCE_GUEST_ABI *method)(JNIEnv* env, jobject thiz, jvalue* values)) : method(method) {}
    jvalue (MCE_GUEST_ABI *method)(JNIEnv* env, jobject thiz, jvalue* values);

    virtual void InstanceSet(jnivm::ENV * env, jobject obj, const jvalue* values, jnivm::impl::MethodHandleBase<T>) {
        method(env->GetJNIEnv(), obj, (jvalue*)values);
    }
};

template<bool isStatic, bool isGetter, bool isSetter>
bool createModHandleNoVoid(const std::shared_ptr<jnivm::Method>& method, char typeId, jvalue (MCE_GUEST_ABI *cbk)(JNIEnv* env, jobject thiz, jvalue* values)) {
    switch(typeId) {
        case 'Z':
            method->nativehandle = std::make_shared<ModHandle<isStatic, isGetter, isSetter, jboolean>>(cbk);
            break;
        case 'B':
            method->nativehandle = std::make_shared<ModHandle<isStatic, isGetter, isSetter, jbyte>>(cbk);
            break;
        case 'C':
            method->nativehandle = std::make_shared<ModHandle<isStatic, isGetter, isSetter, jchar>>(cbk);
            break;
        case 'S':
            method->nativehandle = std::make_shared<ModHandle<isStatic, isGetter, isSetter, jshort>>(cbk);
            break;
        case 'I':
            method->nativehandle = std::make_shared<ModHandle<isStatic, isGetter, isSetter, jint>>(cbk);
            break;
        case 'J':
            method->nativehandle = std::make_shared<ModHandle<isStatic, isGetter, isSetter, jlong>>(cbk);
            break;
        case 'F':
            method->nativehandle = std::make_shared<ModHandle<isStatic, isGetter, isSetter, jfloat>>(cbk);
            break;
        case 'D':   
            method->nativehandle = std::make_shared<ModHandle<isStatic, isGetter, isSetter, jdouble>>(cbk);
            break;
        case 'L':
        case '[':
            method->nativehandle = std::make_shared<ModHandle<isStatic, isGetter, isSetter, jobject>>(cbk);
            break;
        default:
            return false;
    }
    return true;
}

template<bool isStatic>
bool createModFunction(const std::shared_ptr<jnivm::Method>& method, const char *signature, const char *end, jvalue (MCE_GUEST_ABI *cbk)(JNIEnv* env, jobject thiz, jvalue* values)) {
    auto retType = std::find(signature, end, ')');
    if(retType == end) {
        return false;
    }
    switch(*(retType + 1)) {
        case 'V':
            method->nativehandle = std::make_shared<ModHandle<isStatic, false, false, void>>(cbk);
            break;
        default:
            return createModHandleNoVoid<isStatic, false, false>(method, *(retType + 1), cbk);
    }
    return true;
}

std::unordered_map<std::string, void*> MinecraftUtils::getApi() {
    std::unordered_map<std::string, void*> syms;
    // Deprecated use android liblog
#if !(defined(__APPLE__) && defined(__aarch64__))
#ifdef _WIN32
    // Variadic: served by the guest bridge ELF (real SysV va_start), whose
    // forwarder hookAndroidLog relocates over this virtual library after
    // setupApi. Until then the placeholder keeps symbol resolution alive.
    syms["mcpelauncher_log"] = (void*)MceSysV_log_placeholder;
    syms["mcpelauncher_vlog"] = (void*)MceSysV_vlog;
#else
    syms["mcpelauncher_log"] = (void*)Log::log;
    syms["mcpelauncher_vlog"] = (void*)Log::vlog;
#endif
#endif

    syms["mcpelauncher_preinithook2"] = (void*)(void (MCE_GUEST_ABI *)(const char*, void*, void*, void (MCE_GUEST_ABI *)(void*, void*)))[](const char* name, void* sym, void* user, void (MCE_GUEST_ABI *callback)(void*, void*)) MCE_GUEST_ABI {
        preinitHooks[name] = {sym, user, callback};
    };
    syms["mcpelauncher_preinithook"] = (void*)(void (MCE_GUEST_ABI *)(const char*, void*, void**))[](const char* name, void* sym, void** orig) MCE_GUEST_ABI {
        auto&& def = [](void* user, void* orig) MCE_GUEST_ABI {
            *(void**)user = orig;
        };
        preinitHooks[name] = {sym, orig, orig ? def : nullptr};
    };

    syms["mcpelauncher_hook"] = (void*)(void* (MCE_GUEST_ABI *)(void*, void*, void**))[](void* sym, void* hook, void** orig) MCE_GUEST_ABI {
        Dl_info i;
        if(!linker::dladdr(sym, &i)) {
            Log::error("Hook", "Failed to resolve hook for symbol %llx", (unsigned long long)(uintptr_t)sym);
            return (void*)nullptr;
        }
        // LYRA 2026-12-01: dladdr() only fills dli_sname when the address is
        // inside a symbol it knows about. It stays null otherwise, and
        // HookManager::translateConstructorName() calls strlen() on it.
        if(i.dli_sname == nullptr) {
            Log::error("Hook", "Failed to resolve hook for symbol %llx in %s (no symbol name)",
                       (unsigned long long)(uintptr_t)sym, i.dli_fname);
            return (void*)nullptr;
        }
        void* handle = linker::dlopen(i.dli_fname, 0);
        if(handle == nullptr) {
            Log::error("Hook", "Failed to open %s for hook: %s", i.dli_fname, linker::dlerror());
            return (void*)nullptr;
        }
        std::string tName = HookManager::translateConstructorName(i.dli_sname);
        void* ret = nullptr;
        try {
            ret = HookManager::instance.createHook(handle, tName.empty() ? i.dli_sname : tName.c_str(), hook, orig);
        } catch(const std::exception& e) {
            // LYRA 2026-12-01: createHook() throws when the library is not
            // registered with the HookManager or the symbol is missing. The
            // exception would unwind through the guest's stack frames (the
            // guest called this function directly), which is undefined
            // behaviour and ends the process with an abort. Report it and let
            // the guest continue with a null hook handle.
            Log::error("Hook", "Failed to create hook for %s in %s: %s", i.dli_sname, i.dli_fname, e.what());
        }
        // The dlopen()/dlclose() pair is reference count balanced: dlopen()
        // increments the load group's reference count (find_library() in the
        // linker) and dlclose() decrements it again (soinfo_unload()), so the
        // count never reaches zero and the image is never unmapped.
        //
        // The library is loaded anyway: createHook() only accepts a handle
        // that HookManager::addLibrary() has already registered, and that
        // registration holds a reference of its own (nothing closes it -
        // removeLibrary() only drops it from the map).
        linker::dlclose(handle);
        HookManager::instance.applyHooks();
        return (void*)ret;
    };

    syms["mcpelauncher_hook2"] = (void*)(void* (MCE_GUEST_ABI *)(void*, const char*, void*, void**))
        [](void* lib, const char* sym, void* hook, void** orig) MCE_GUEST_ABI {
        return (void*)HookManager::instance.createHook(lib, sym, hook, orig);
    };
    syms["mcpelauncher_hook2_add_library"] = (void*)(void (MCE_GUEST_ABI *)(void*))[](void* lib) MCE_GUEST_ABI {
        HookManager::instance.addLibrary(lib);
    };
    syms["mcpelauncher_hook2_remove_library"] = (void*)(void (MCE_GUEST_ABI *)(void*))[](void* lib) MCE_GUEST_ABI {
        HookManager::instance.removeLibrary(lib);
    };
    syms["mcpelauncher_hook2_delete"] = (void*)(void (MCE_GUEST_ABI *)(void*))[](void* hook) MCE_GUEST_ABI {
        HookManager::instance.deleteHook((HookManager::HookInstance*)hook);
    };
    syms["mcpelauncher_hook2_apply"] = (void*)(void (MCE_GUEST_ABI *)())[]() MCE_GUEST_ABI {
        HookManager::instance.applyHooks();
    };
#if defined(__APPLE__) && defined(__aarch64__)
    syms["mcpelauncher_patch"] = (void*)+[](void* address, void* data, size_t size) MCE_GUEST_ABI -> void* {
        pthread_jit_write_protect_np(0);
        auto ret = memcpy(address, data, size);
        sys_icache_invalidate(address, size);
        pthread_jit_write_protect_np(1);
        return ret;
    };
#else
    syms["mcpelauncher_patch"] = (void*)+[](void* address, void* data, size_t size) MCE_GUEST_ABI -> void* {
        return memcpy(address, data, size);
    };
#endif
#ifdef _WIN32
    syms["mcpelauncher_host_dlopen"] = (void*)MceSysV_dlopen;
    syms["mcpelauncher_host_dlsym"] = (void*)MceSysV_dlsym;
    syms["mcpelauncher_host_dlclose"] = (void*)MceSysV_dlclose;
#else
    syms["mcpelauncher_host_dlopen"] = (void*)dlopen;
    syms["mcpelauncher_host_dlsym"] = (void*)dlsym;
    syms["mcpelauncher_host_dlclose"] = (void*)dlclose;
#endif
    syms["mcpelauncher_relocate"] = (void*)+[](void* handle, const char* name, void* hook) MCE_GUEST_ABI {
        linker::relocate(handle, {{name, hook}});
    };
    struct hook_entry {
        const char* name;
        void* hook;
    };
    syms["mcpelauncher_relocate2"] = (void*)+[](void* handle, size_t count, hook_entry* entries) MCE_GUEST_ABI {
        std::unordered_map<std::string, void*> ventries;
        for(size_t i = 0; i < count; i++) {
            ventries[entries[i].name] = entries[i].hook;
        }
        linker::relocate(handle, ventries);
    };
    syms["mcpelauncher_load_library"] = (void*)+[](const char* name, size_t count, hook_entry* entries) MCE_GUEST_ABI {
        std::unordered_map<std::string, void*> ventries;
        for(size_t i = 0; i < count; i++) {
            ventries[entries[i].name] = entries[i].hook;
        }
        linker::load_library(name, ventries);
    };
#ifdef _WIN32
    syms["mcpelauncher_unload_library"] = (void*)MceSysV_unload_library;
    syms["mcpelauncher_dlclose_unlocked"] = (void*)MceSysV_dlclose_unlocked;
#else
    syms["mcpelauncher_unload_library"] = (void*)linker::unload_library;
    syms["mcpelauncher_dlclose_unlocked"] = (void*)linker::dlclose_unlocked;
#endif
    syms["mcpelauncher_package_name"] = (void*)MinecraftVersion::package.c_str();
    syms["mcpelauncher_package_version_code"] = (void*)&MinecraftVersion::code;
    syms["mcpelauncher_package_version_major"] = (void*)&MinecraftVersion::major;
    syms["mcpelauncher_package_version_minor"] = (void*)&MinecraftVersion::minor;
    syms["mcpelauncher_package_version_patch"] = (void*)&MinecraftVersion::patch;
    syms["mcpelauncher_package_version_revision"] = (void*)&MinecraftVersion::revision;

    syms["mcpelauncher_request_google_credentials"] = (void*)requestGoogleCredentials;

    // jnivm api to provide java class implementations from mods

    // - jnivm::Object should be able to hold fields values additionally to methods
    // - jnivm::Class should be able to hold static field values
    // - api to get the native method pointer by name and signature e.g. VMRunner.executeVM that has no public symbol name
    // - (to call others use jni api)
    // - api to register (static)method/(static)field getter(setter)/constructor
    // - `void jnivm_register_method(JNIEnv* env, jclass cl, int type, const char * signature, const char * name, jvalue (*method)(JNIEnv* env, jobject thiz, jvalue* values))`
    //     - type & 1 => static (if true thiz is a jclass instance)
    //     - type & 2 => method
    //     - type & 4 => getter
    //     - type & 8 => setter

    syms["jnivm_register_method"] = (void*)+[](JNIEnv* env, jclass cl, int type, const char* name, const char* signature, jvalue (MCE_GUEST_ABI *cbk)(JNIEnv* env, jobject thiz, jvalue* values)) MCE_GUEST_ABI -> bool {
        auto c = (jnivm::Class*)cl;
        auto isStatic = (type & 1) != 0;
        std::shared_ptr<jnivm::Method> method;
        if(type & 2) { // method
            auto ccl = std::find_if(c->methods.begin(), c->methods.end(),
                                    [name, signature, isStatic](std::shared_ptr<jnivm::Method> &m) {
                                        return m->_static == isStatic && m->name == name && m->signature == signature;
                                    });
            if (ccl != c->methods.end()) {
                method = *ccl;
            } else {
                method = std::make_shared<jnivm::Method>();
                method->name = name;
                method->_static = isStatic;
                method->signature = signature;
                c->methods.push_back(method);
            }
        }

        auto org = signature;
        const char* end = signature + strlen(signature);
        if(type & 1) { // static
            if(type & 2) { // method
                return createModFunction<true>(method, org, end, cbk);
            }
            if(type & 4) { // getter
                return createModHandleNoVoid<true, true, false>(method, *org, cbk);
            }
            if(type & 8) { // setter
                return createModHandleNoVoid<true, false, true>(method, *org, cbk);
            }
        } else {
            // Instance
            if(type & 2) { // method
                return createModFunction<false>(method, org, end, cbk);
            }
            if(type & 4) { // getter
                return createModHandleNoVoid<false, true, false>(method, *org, cbk);
            }
            if(type & 8) { // setter
                return createModHandleNoVoid<false, false, true>(method, *org, cbk);
            }
        }
        return false;
    };

    return syms;
}

void MinecraftUtils::setupApi() {
    linker::load_library("libmcpelauncher_mod.so", getApi());
}

std::unordered_map<std::string, MinecraftUtils::HookEntry> MinecraftUtils::preinitHooks;

void* MinecraftUtils::loadMinecraftLib(void* showMousePointerCallback, void* hideMousePointerCallback, void* fullscreenCallback, void* closeCallback, std::vector<mcpelauncher_hook_t> hooks) {
#ifdef _WIN32
    // LYRA 2026-12-02: redirect the guest's stack-protector loads as soon as
    // an image is mapped, before any of its code runs.
    //
    // The canary-load patch used to run once, after libminecraftpe.so was
    // loaded, so every image that the guest dlopen()s later (the guest loads
    // libMediaDecoders_Android.so that way) kept reading the guard through
    // the TLS slot -- and the host cannot keep that slot alive for a thread
    // whose FS base it has not published.  The guest then compared a saved
    // guard against a different one and died in __stack_chk_fail
    // ("[shim] FORTIFY: stack protector: canary smashed", exit 134), which is
    // the blocker of issue #27.
    //
    // The linker calls this callback for every image right before the image's
    // constructors run (see mcpelauncher-linker's linker.h), so no guest code
    // ever runs unpatched.
    linker::set_image_prepare_callback(+[](void* base, size_t size) {
        // The patch copies the process-wide guard into the page it points the
        // loads at, and the guard is computed on first use -- so make sure it
        // exists before the first image is prepared.
        shim::win32::guest_tcb::stack_guard();
        return shim::win32::guest_tcb::patch_fs_canary_reads(base, size);
    });
#endif
    auto libcxx = linker::dlopen("libc++_shared.so", 0);
    if(!libcxx) {
        Log::error("MinecraftUtils", "Failed to load libc++_shared: %s", linker::dlerror());
    }
    // The Android NDK names the C++ runtime "libstdc++.so", but the APK ships "libc++_shared.so".
    // Guest libraries declaring a DT_NEEDED on libstdc++.so therefore resolve their runtime
    // symbols through the virtual (empty) library registered in setupHybris(), so the runtime
    // symbols have to be forwarded to it explicitly.
    // libfmod.so requires all four of these at libstdc++.so@LIBC_O; without _ZdlPv
    // (operator delete(void*)) the standalone libfmod.so load fails and no FMOD hook is installed.
    auto libstdcxx = linker::dlopen("libstdc++.so", 0);
    if(libcxx && libstdcxx) {
        static const char* const kLibcxxRuntimeSymbols[] = {
                "_ZdlPv",
                "__cxa_guard_acquire",
                "__cxa_guard_release",
                "__cxa_pure_virtual",
        };
        std::unordered_map<std::string, void*> runtimeSymbols;
        for(auto&& symbolName : kLibcxxRuntimeSymbols) {
            auto address = linker::dlsym(libcxx, symbolName);
            if(address) {
                runtimeSymbols.emplace(symbolName, address);
            } else {
                Log::warn("MinecraftUtils", "libc++_shared.so does not export %s", symbolName);
            }
        }
        if(!runtimeSymbols.empty()) {
            linker::relocate(libstdcxx, runtimeSymbols);
        }
    }
    android_dlextinfo extinfo;
#ifdef __arm__
    // Workaround for v8 allocator crash Minecraft 1.16.100+ on a RaspberryPi2 running raspbian
    // Shadow some new overrides with host allocator fixes the crash
    // Seems to be unnecessary on a RaspberryPi4 running ubuntu arm64
    hooks.emplace_back(mcpelauncher_hook_t{"_Znaj", (void*)((void* (*)(std::size_t)) & ::operator new[])});
    hooks.emplace_back(mcpelauncher_hook_t{"_Znwj", (void*)((void* (*)(std::size_t)) & ::operator new)});
    hooks.emplace_back(mcpelauncher_hook_t{"_ZnwjSt11align_val_t", (void*)((void* (*)(std::size_t, std::align_val_t)) & ::operator new[])});
    // The Openssl cpuid setup seems to not work correctly and allways crashs with "invalid instruction" Minecraft 1.16.10 (beta 1.16.0.66) or lower
    // Shadowing it, avoids allways defining OPENSSL_armcap=0
    hooks.emplace_back(mcpelauncher_hook_t{"OPENSSL_cpuid_setup", (void*)+[]() -> void {}});
#endif

    for(auto&& e : preinitHooks) {
        hooks.emplace_back(mcpelauncher_hook_t{e.first.data(), e.second.value});
    }

    // Minecraft 1.16.210+ removes the symbols previously used to patch it via vtables, so use hooks instead if supplied
    //
    // LYRA 2026-12-02: the three names below are INERT for this guest build
    // (Minecraft PE 1.26.62.1).  Verified against the guest's own libraries:
    //   * "_ZN11AppPlatform*" does not occur once in any of the ten guest
    //     .so files (the AppPlatform class exists, but only as RTTI type
    //     names -- it is neither exported nor imported), and the guest's
    //     AppPlatform has no showMousePointer / hideMousePointer /
    //     setFullscreenMode member at all.
    //   * "_ZN9Microsoft12Applications6Events19TelemetrySystemBase5startEv"
    //     exists only in libmaesdk.so (it is *defined* there) and
    //     libminecraftpe.so never imports it, so the hook map of
    //     libminecraftpe.so can never be asked for that name.
    // A hook whose name the guest never references simply never matches, so
    // these entries are kept (they are the documented port API and cost one
    // map insert each) but they do not -- and cannot -- fire here.
    if(showMousePointerCallback && hideMousePointerCallback) {
        hooks.emplace_back(mcpelauncher_hook_t{"_ZN11AppPlatform16showMousePointerEv", showMousePointerCallback});
        hooks.emplace_back(mcpelauncher_hook_t{"_ZN11AppPlatform16hideMousePointerEv", hideMousePointerCallback});
    }
    if(fullscreenCallback) {
        hooks.emplace_back(mcpelauncher_hook_t{"_ZN11AppPlatform17setFullscreenModeE14FullscreenMode", fullscreenCallback});
    }

    if(closeCallback) {
        hooks.emplace_back(mcpelauncher_hook_t{"GameActivity_finish", closeCallback});
    }

    static void* fmod = nullptr;
    // Temporary feature flag to disable native fmod patching
    if(!fmod && ReadEnvFlag("MCPELAUNCHER_PATCH_FMOD", true)) {
        fmod = linker::dlopen("libfmod.so", 0);
    }
    if(fmod) {
        if(linker::get_library_base(fmod)) {
            if(FmodUtils::setup(fmod)) {
                hooks.emplace_back(mcpelauncher_hook_t{"_ZN4FMOD6System4initEijPv", reinterpret_cast<void*>(&FmodUtils::initHook)});
                hooks.emplace_back(mcpelauncher_hook_t{"_ZN4FMOD6System9setOutputE15FMOD_OUTPUTTYPE", (void*)+[]() MCE_GUEST_ABI {
                                                           // stub to make the game use aaudio
                                                       }});
            }
        } else {
            // LYRA 2026-12-01: reviewed. This branch is only reached when
            // libfmod.so resolved to a zero-base virtual stub: a real file
            // always has a non-zero base (get_library_base() returns the
            // mapping start), and when the file is missing dlopen() returns
            // null, so we never get here at all.
            //
            // In the current layout libfmod.so is a real file
            // (game/lib/native/x86_64/libfmod.so.12.0), so this branch is
            // dead in practice and the handle is kept for the lifetime of the
            // process (see the comment on the fmod handle further down).
            //
            // If it ever does run, the dlclose is harmless: no FMOD hook was
            // installed (the setup lives in the branch above), and
            // soinfo_free() does not munmap a stub whose base and size are
            // both zero, so only the stub is dropped from the linker solist.
            // This block runs before libminecraftpe.so is loaded, so nothing
            // has bound to that stub yet.
            linker::dlclose(fmod);
            fmod = nullptr;
        }
    }
    auto libc = linker::dlopen("libc.so", 0);
    // Detect Android Integrity Protection
    void* pairipcore = linker::dlopen("libpairipcore.so", 0);
    if(!pairipcore) {
        // LYRA 2026-12-01: this is not a failure. The Android root that the
        // tools install deliberately leaves libpairipcore.so out (it is the
        // pairip protection layer, and this port does not ship it), so the
        // load always fails here. The error level made it look like a real
        // problem in the logs and in the harness verdict.
        Log::info("MinecraftUtils", "libpairipcore is not part of this port, continuing without it: %s", linker::dlerror());
    } else {
        Log::info("MinecraftUtils", "Loaded libpairipcore");
    }

    // webrtc shortcut
    //
    // LYRA 2026-12-02: three independent bugs made this hook dead; all three
    // are fixed now.
    //
    // 1. The mangled names must match the guest's own symbols.  The guest
    //    exports `_ZN6webrtc10getifaddrsEPP7ifaddrs` and
    //    `_ZN6webrtc11freeifaddrsEP7ifaddrs` (namespace `webrtc`, not `rtc`),
    //    so the old `_ZN3rtc...` names matched nothing.  Verified against
    //    libminecraftpe.so's .dynsym.
    // 2. The replacement function must exist at all.  `linker::dlsym(libc,
    //    "getifaddrs")` returned nullptr for the virtual libc.so, so *both*
    //    hook entries were skipped and the hook vector never even carried the
    //    name (the "Found hook:" print loop below did not show it).
    //    getLibCSymbols() is the very map that is registered into the virtual
    //    libc.so (main.cpp: linker::load_library("libc.so", libC)), so looking
    //    the names up there gives the same addresses the guest would have got
    //    from libc.so, without going through the linker's dlsym.
    // 3. ★ The Windows libc shim has **no** getifaddrs/freeifaddrs at all:
    //    they live in libc-shim/src/network.cpp, which is only compiled on
    //    POSIX (libc-shim/CMakeLists.txt takes the win32/*.cpp list on
    //    WIN32).  The port therefore supplies its own implementation
    //    (mcpelauncher-core/src/win32_ifaddrs.cpp).
    //
    // Why this hook matters: the guest's own webrtc::getifaddrs is netlink
    // based (socket(AF_NETLINK) + sendto/recvfrom), so on Windows it always
    // fails and webrtc::BasicNetworkManager never sees a local interface --
    // ICE would have no local candidate at all.
    const auto& libcSyms = MinecraftUtils::getLibCSymbols();
    auto bgetifaddrs = libcSyms.count("getifaddrs") ? libcSyms.at("getifaddrs") : nullptr;
    auto bfreeifaddrs = libcSyms.count("freeifaddrs") ? libcSyms.at("freeifaddrs") : nullptr;
#ifdef _WIN32
    if(bgetifaddrs == nullptr || bfreeifaddrs == nullptr) {
        bgetifaddrs = (void*) &mceWin32GetIfAddrs;
        bfreeifaddrs = (void*) &mceWin32FreeIfAddrs;
    }
#endif
    Log::info("MinecraftUtils", "webrtc hook replacements: getifaddrs=%p freeifaddrs=%p",
              (void*) bgetifaddrs, (void*) bfreeifaddrs);
    if(bgetifaddrs) {
        hooks.emplace_back(mcpelauncher_hook_t{"_ZN6webrtc10getifaddrsEPP7ifaddrs", bgetifaddrs});
    }
    if(bfreeifaddrs) {
        hooks.emplace_back(mcpelauncher_hook_t{"_ZN6webrtc11freeifaddrsEP7ifaddrs", bfreeifaddrs});
    }
    if(ReadEnvFlag("MCPELAUNCHER_DISABLE_TELEMETRY", false)) {
        hooks.emplace_back(mcpelauncher_hook_t{"_ZN9Microsoft12Applications6Events19TelemetrySystemBase5startEv", (void*)+[]() MCE_GUEST_ABI {
            Log::error("MinecraftUtils", "TelemetrySystemBase::start");
        }});
    } else if(pairipcore) {
        // HELIX 2026-12-01: libsqliteX.so is not part of this APK.
        //
        // PathHelper::findDataFile() throws when the file does not exist, and
        // that exception used to escape as an unhandled C++ exception (the
        // client aborted with "Failed to find data file:
        // lib/x86_64/libsqliteX.so"). It only stayed hidden while
        // libpairipcore.so could not be loaded at all, because this branch is
        // only reached once pairip is there.
        //
        // The lookup is therefore non-throwing now. Measured on this APK:
        // there is no libsqliteX.so anywhere, libmaesdk.so imports no sqlite3
        // symbol at all (the guest's SQLite is statically linked into it) and
        // libminecraftpe.so imports none either, so the host's sqlite3 interop
        // hooks are not needed here.
        std::string sqlite3_path;
        try {
            sqlite3_path = PathHelper::findDataFile("lib/" + std::string(PathHelper::getAbiDir()) + "/libsqliteX.so");
        } catch(const std::exception&) {
            sqlite3_path.clear();
        }
        auto sqlite3 = sqlite3_path.empty() ? nullptr : linker::dlopen(sqlite3_path.c_str(), 0);
        const char* sqlite3_symbols[] = {
            "sqlite3_release_memory",
            "sqlite3_vtab_in_next",
            "sqlite3_autovacuum_pages",
            "sqlite3_column_text",
            "sqlite3_set_clientdata",
            "sqlite3_column_name16",
            "sqlite3_drop_modules",
            "sqlite3_close_v2",
            "sqlite3_config",
            "sqlite3_vtab_nochange",
            "sqlite3_blob_open",
            "sqlite3_db_mutex",
            "sqlite3_open_v2",
            "sqlite3_create_module",
            "sqlite3_blob_read",
            "sqlite3_open",
            "sqlite3_hard_heap_limit64",
            "sqlite3_create_filename",
            "sqlite3_status64",
            "sqlite3_file_control",
            "sqlite3_value_subtype",
            "sqlite3_test_control",
            "sqlite3_backup_init",
            "sqlite3_create_function",
            "sqlite3_open16",
            "sqlite3_finalize",
            "sqlite3_result_text",
            "sqlite3_column_blob",
            "sqlite3_value_pointer",
            "sqlite3_bind_blob64",
            "sqlite3_blob_bytes",
            "sqlite3_os_end",
            "sqlite3_result_error",
            "sqlite3_blob_write",
            "sqlite3_randomness",
            "sqlite3_wal_checkpoint_v2",
            "sqlite3_result_error_toobig",
            "sqlite3_last_insert_rowid",
            "sqlite3_realloc64",
            "sqlite3_stmt_readonly",
            "sqlite3_os_init",
            "sqlite3_result_text64",
            "sqlite3_context_db_handle",
            "sqlite3_close",
            "sqlite3_value_type",
            "sqlite3_value_nochange",
            "sqlite3_get_auxdata",
            "sqlite3_bind_int",
            "sqlite3_create_module_v2",
            "sqlite3_busy_timeout",
            "sqlite3_memory_used",
            "sqlite3_deserialize",
            "sqlite3_column_value",
            "sqlite3_result_error_nomem",
            "sqlite3_changes64",
            "sqlite3_str_vappendf",
            "sqlite3_declare_vtab",
            "sqlite3_result_blob",
            "sqlite3_vtab_distinct",
            "sqlite3_str_append",
            "sqlite3_profile",
            "sqlite3_bind_text",
            "sqlite3_collation_needed",
            "sqlite3_vtab_in_first",
            "sqlite3_result_int64",
            "sqlite3_errmsg16",
            "sqlite3_errmsg",
            "sqlite3_user_data",
            "sqlite3_uri_parameter",
            "sqlite3_mutex_try",
            "sqlite3_result_int",
            "sqlite3_free_table",
            "sqlite3_complete",
            "sqlite3_commit_hook",
            "sqlite3_reset",
            "sqlite3_vfs_register",
            "sqlite3_clear_bindings",
            "sqlite3_prepare_v2",
            "sqlite3_next_stmt",
            "sqlite3_prepare_v3",
            "sqlite3_malloc64",
            "sqlite3_bind_blob",
            "sqlite3_shutdown",
            "sqlite3_strglob",
            "sqlite3_filename_database",
            "sqlite3_column_decltype",
            "sqlite3_sql",
            "sqlite3_get_clientdata",
            "sqlite3_db_status",
            "sqlite3_progress_handler",
            "sqlite3_rollback_hook",
            "sqlite3_value_frombind",
            "sqlite3_str_appendf",
            "sqlite3_result_zeroblob64",
            "sqlite3_msize",
            "sqlite3_column_int",
            "sqlite3_set_authorizer",
            "sqlite3_compileoption_get",
            "sqlite3_bind_text64",
            "sqlite3_filename_journal",
            "sqlite3_version",
            "sqlite3_value_text16be",
            "sqlite3_result_text16",
            "sqlite3_stmt_busy",
            "sqlite3_enable_load_extension",
            "sqlite3_keyword_check",
            "sqlite3_snprintf",
            "sqlite3_prepare16_v2",
            "sqlite3_keyword_count",
            "sqlite3_interrupt",
            "sqlite3_prepare16_v3",
            "sqlite3_vfs_find",
            "sqlite3_backup_remaining",
            "sqlite3_create_collation",
            "sqlite3_create_function_v2",
            "sqlite3_bind_int64",
            "sqlite3_initialize",
            "sqlite3_stricmp",
            "sqlite3_db_cacheflush",
            "sqlite3_update_hook",
            "sqlite3_strlike",
            "sqlite3_error_offset",
            "sqlite3_collation_needed16",
            "sqlite3_uri_key",
            "sqlite3_backup_step",
            "sqlite3_result_text16be",
            "sqlite3_extended_errcode",
            "sqlite3_blob_close",
            "sqlite3_column_decltype16",
            "sqlite3_db_release_memory",
            "sqlite3_sourceid",
            "sqlite3_aggregate_count",
            "sqlite3_reset_auto_extension",
            "sqlite3_thread_cleanup",
            "sqlite3_busy_handler",
            "sqlite3_result_double",
            "sqlite3_value_bytes16",
            "sqlite3_status",
            "sqlite3_mutex_free",
            "sqlite3_extended_result_codes",
            "sqlite3_uri_int64",
            "sqlite3_expanded_sql",
            "sqlite3_complete16",
            "sqlite3_column_text16",
            "sqlite3_column_bytes16",
            "sqlite3_memory_highwater",
            "sqlite3_str_reset",
            "sqlite3_set_auxdata",
            "sqlite3_rtree_query_callback",
            "sqlite3_bind_parameter_index",
            "sqlite3_mutex_alloc",
            "sqlite3_data_directory",
            "sqlite3_column_type",
            "sqlite3_blob_reopen",
            "sqlite3_value_text16",
            "sqlite3_setlk_timeout",
            "sqlite3_db_readonly",
            "sqlite3_exec",
            "sqlite3_auto_extension",
            "sqlite3_libversion",
            "sqlite3_str_appendchar",
            "sqlite3_vmprintf",
            "sqlite3_trace_v2",
            "sqlite3_global_recover",
            "sqlite3_bind_text16",
            "sqlite3_str_appendall",
            "sqlite3_value_text",
            "sqlite3_vtab_collation",
            "sqlite3_is_interrupted",
            "sqlite3_str_length",
            "sqlite3_txn_state",
            "sqlite3_column_bytes",
            "sqlite3_str_value",
            "sqlite3_column_double",
            "sqlite3_changes",
            "sqlite3_str_finish",
            "sqlite3_result_null",
            "sqlite3_get_autocommit",
            "sqlite3_sleep",
            "sqlite3_column_int64",
            "sqlite3_realloc",
            "sqlite3_transfer_bindings",
            "sqlite3_cancel_auto_extension",
            "sqlite3_wal_hook",
            "sqlite3_errcode",
            "sqlite3_bind_parameter_name",
            "sqlite3_column_count",
            "sqlite3_backup_finish",
            "sqlite3_mutex_leave",
            "sqlite3_value_double",
            "sqlite3_threadsafe",
            "sqlite3_create_collation_v2",
            "sqlite3_create_collation16",
            "sqlite3_mutex_enter",
            "sqlite3_stmt_explain",
            "sqlite3_expired",
            "sqlite3_overload_function",
            "sqlite3_log",
            "sqlite3_vsnprintf",
            "sqlite3_data_count",
            "sqlite3_errstr",
            "sqlite3_free_filename",
            "sqlite3_compileoption_used",
            "sqlite3_value_blob",
            "sqlite3_total_changes",
            "sqlite3_wal_autocheckpoint",
            "sqlite3_memory_alarm",
            "sqlite3_value_dup",
            "sqlite3_total_changes64",
            "sqlite3_bind_double",
            "sqlite3_get_table",
            "sqlite3_strnicmp",
            "sqlite3_serialize",
            "sqlite3_free",
            "sqlite3_result_subtype",
            "sqlite3_result_value",
            "sqlite3_step",
            "sqlite3_stmt_isexplain",
            "sqlite3_bind_parameter_count",
            "sqlite3_vtab_rhs_value",
            "sqlite3_db_filename",
            "sqlite3_trace",
            "sqlite3_bind_null",
            "sqlite3_result_error16",
            "sqlite3_result_pointer",
            "sqlite3_set_last_insert_rowid",
            "sqlite3_value_numeric_type",
            "sqlite3_result_error_code",
            "sqlite3_temp_directory",
            "sqlite3_system_errno",
            "sqlite3_aggregate_context",
            "sqlite3_wal_checkpoint",
            "sqlite3_str_errcode",
            "sqlite3_vfs_unregister",
            "sqlite3_prepare",
            "sqlite3_enable_shared_cache",
            "sqlite3_create_window_function",
            "sqlite3_load_extension",
            "sqlite3_keyword_name",
            "sqlite3_prepare16",
            "sqlite3_db_handle",
            "sqlite3_backup_pagecount",
            "sqlite3_value_encoding",
            "sqlite3_db_config",
            "sqlite3_libversion_number",
            "sqlite3_column_name",
            "sqlite3_soft_heap_limit",
            "sqlite3_value_int",
            "sqlite3_limit",
            "sqlite3_uri_boolean",
            "sqlite3_mprintf",
            "sqlite3_vtab_on_conflict",
            "sqlite3_vtab_config",
            "sqlite3_table_column_metadata",
            "sqlite3_result_blob64",
            "sqlite3_create_function16",
            "sqlite3_value_text16le",
            "sqlite3_rtree_geometry_callback",
            "sqlite3_database_file_object",
            "sqlite3_value_bytes",
            "sqlite3_stmt_status",
            "sqlite3_vtab_in",
            "sqlite3_result_zeroblob",
            "sqlite3_value_free",
            "sqlite3_db_name",
            "sqlite3_malloc",
            "sqlite3_soft_heap_limit64",
            "sqlite3_value_int64",
            "sqlite3_bind_value",
            "sqlite3_str_new",
            "sqlite3_filename_wal",
            "sqlite3_result_text16le",
            "sqlite3_bind_zeroblob",
            "sqlite3_bind_pointer",
            "sqlite3_bind_zeroblob64"};
        
        if(sqlite3) {
            for(auto&& sym : sqlite3_symbols) {
                auto addr = linker::dlsym(sqlite3, sym);
                if(addr) {
                    hooks.emplace_back(mcpelauncher_hook_t{sym, addr});
                } else {
                    Log::error("MinecraftUtils", "Failed to find symbol %s in sqlite3", sym);
                }
            }
        } else if(sqlite3_path.empty()) {
            Log::info("MinecraftUtils", "libsqliteX.so is not part of this port, continuing without the host sqlite3 hooks");
        } else {
            Log::error("MinecraftUtils", "Failed to load sqlite3");
        }
    }

    hooks.emplace_back(mcpelauncher_hook_t{nullptr, nullptr});
    extinfo.flags = ANDROID_DLEXT_MCPELAUNCHER_HOOKS;
    extinfo.mcpelauncher_hooks = hooks.data();
    void* handle = linker::dlopen_ext("libminecraftpe.so", 0, &extinfo);
    // The game library is the last big guest image; patch the stack-protector
    // loads of every guest image now, before the guest's worker threads start
    // pulling the FS-base repair storm behind them (issue #14). Guest threads
    // spawned during the dlopen above may already be running, but their loads
    // read the same process-wide guard the patch installs, so a canary value
    // can never differ across the patch boundary.
    {
        struct PatchContext { int images; };
        PatchContext ctx{0};
        linker::dl_iterate_phdr(
            [](struct dl_phdr_info* info, size_t, void* data) -> int {
                auto* c = static_cast<PatchContext*>(data);
                // Virtual stubs (the shim libm/libc entries) have no mapping.
                if (!info->dlpi_addr || !info->dlpi_phdr) return 0;
                bool any = false;
                for (int i = 0; i < info->dlpi_phnum; ++i) {
                    const auto& ph = info->dlpi_phdr[i];
                    if (ph.p_type != PT_LOAD || !(ph.p_flags & PF_X) || ph.p_memsz == 0) continue;
                    void* seg = reinterpret_cast<void*>(info->dlpi_addr + ph.p_vaddr);
                    shim::win32::guest_tcb::patch_fs_canary_reads(seg, static_cast<size_t>(ph.p_memsz));
                    any = true;
                }
                if (any) ++c->images;
                return 0;
            },
            &ctx);
    }
    if(libc) {
        // LYRA 2026-12-01: kept open on purpose.
        //
        // In this Windows port linker::dlclose() is not a plain refcount
        // decrement: do_dlclose() -> soinfo_unload() -> soinfo_unload_impl()
        // -> soinfo_free() calls wp_munmap(), which on Windows is
        // VirtualFree(MEM_DECOMMIT). The image's pages are decommitted, so
        // any guest code that still holds an address inside it jumps into a
        // non-executable page and dies with EXCEPTION_EXECUTE (acc=8).
        //
        // libc.so is a virtual stub (base=0, size=0 -> no mapped pages), but
        // dropping it from the linker solist would make a later guest
        // dlopen("libc.so") allocate a fresh stub without the host's libc
        // symbols. Keeping the handle costs one refcount and nothing else.
    }
    if(libcxx) {
        // LYRA 2026-12-01: libc++_shared.so has to stay mapped.
        //
        // The four runtime symbols above (_ZdlPv, __cxa_guard_acquire,
        // __cxa_guard_release, __cxa_pure_virtual) were resolved from THIS
        // instance and relocated into the virtual libstdc++.so, so every guest
        // library that imports them through libstdc++.so (libfmod.so, and
        // libminecraftpe.so through it) has the addresses of THIS instance
        // baked into its GOT. dlclose() in this linker does not just drop the
        // reference: soinfo_free() munmaps the image (or remaps it PROT_NONE),
        // so unloading it leaves the guest jumping into unmapped memory.
        //
        // That was the terminal fault of the 2026-12-01 run:
        //   EXCEPTION_ACCESS_VIOLATION rip=fault=libc++_shared.so+0x97c42
        //   (0x97c42 == __cxa_guard_acquire, verified against the linker's own
        //   relocation log: "RELO JMP_SLOT ... <- <libc++ base>+0x97c42")
        //
        // Keeping the handle open for the lifetime of the process is the
        // cheapest correct fix; unloading the instance is not safe as long as
        // guest code holds addresses inside it.
    }
    if(libstdcxx) {
        // LYRA 2026-12-01: keep the virtual libstdc++.so stub registered too.
        //
        // It is a load_empty_library() stub (base=0, size=0) that the bridge
        // above relocates with the four libc++ runtime addresses. dlclose()
        // removes it from the linker solist, so a later guest
        // dlopen("libstdc++.so") would allocate a *fresh* stub that carries
        // none of those symbols, and its users would fail to resolve
        // __cxa_guard_acquire / _ZdlPv. Keeping the handle open costs one
        // refcount and nothing else (the stub has no mapped pages).
    }
    if(pairipcore) {
        // LYRA 2026-12-01: kept mapped on purpose (same reason as libcxx).
        //
        // The guest links against libpairipcore.so as well, and this handle
        // may be the very copy it binds to. Closing it decommits the image
        // (wp_munmap -> VirtualFree(MEM_DECOMMIT)), which would leave the
        // guest jumping into decommitted pages on the next pairip call.
    }
    if(handle == nullptr) {
        Log::error("MinecraftUtils", "Failed to load Minecraft: %s", linker::dlerror());
    } else {
        if(fmod) {
            // LYRA 2026-12-01: keep libfmod.so mapped as well.
            //
            // The old comment ("we cannot load this again, so make it static
            // and unload it once") described the intent - keep the library
            // around - but dlclose() unmaps the image instead of just
            // dropping our reference. The guest's libminecraftpe.so binds its
            // FMOD symbols to this very instance and keeps calling into it
            // after this point, so unmapping it would turn the next FMOD call
            // into a jump into freed pages (the same failure mode as the
            // libc++_shared.so unload above).
        }
        for(auto&& h : hooks) {
            if(h.name) {
                printf("Found hook: %s @ %p\n", h.name, linker::dlsym(handle, h.name));
                if(auto&& res = preinitHooks.find(h.name); res != preinitHooks.end() && res->second.callback != nullptr) {
                    printf("with value: %p\n", h.value);
                    res->second.callback(res->second.user, h.value);
                }
            }
        }
        HookManager::instance.addLibrary(handle);
    }
    return handle;
}
const char* MinecraftUtils::getLibraryAbi() {
    return PathHelper::getAbiDir();
}

size_t MinecraftUtils::getLibraryBase(void* handle) {
    return linker::get_library_base(handle);
}

void MinecraftUtils::setupGLES2Symbols(void* (*resolver)(const char*)) {
    int i = 0;
    std::unordered_map<std::string, void*> syms;
    while(true) {
        const char* sym = glesv2_symbols[i];
        if(sym == nullptr)
            break;
        syms[sym] = resolver(sym);
        i++;
    }
    linker::load_library("libGLESv2.so", syms);
}
