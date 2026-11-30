// Stage 3A: a real Android ELF exercising the jnivm JNI bridge:
// JavaVM GetEnv, JNIEnv table calls, RegisterNatives, thread attach,
// and a host-side invoke of a guest-registered native.
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#endif
#include <mcpelauncher/linker.h>
#include <libc_shim.h>
#include <jni.h>
#include <jnivm.h>
#include <jnivm/method.h>

#include <cstdio>
#include <string>
#include <unordered_map>
#include <windows.h>
#include <shellapi.h>

#if defined(__x86_64__)
#define SYSV_ABI __attribute__((sysv_abi))
#else
#define SYSV_ABI
#endif

static std::string utf8_from_wide(const wchar_t* text) {
    int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 0) return {};
    std::string result(static_cast<size_t>(size - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), size, nullptr, nullptr);
    return result;
}

static const char* linker_error() {
    const char* error = linker::dlerror();
    return error ? error : "(none)";
}

// Stage 3B host-side MethodHandles: the targets the guest reaches through
// the Call*Method table paths. MDispatchBase2 dispatches them via
// nativehandle, feeding a jvalue array built either by the host SysV
// va_list walker (V slots) or by the guest bridge ELF (variadic slots).
class SumHandle : public jnivm::MethodHandle {
public:
    jint StaticInvoke(jnivm::ENV* env, jnivm::Class* clazz, const jvalue* values,
                      jnivm::impl::MethodHandleBase<jint>) override {
        (void)env; (void)clazz;
        return values[0].i + values[1].i;
    }
};
class FMulHandle : public jnivm::MethodHandle {
public:
    jfloat StaticInvoke(jnivm::ENV* env, jnivm::Class* clazz, const jvalue* values,
                        jnivm::impl::MethodHandleBase<jfloat>) override {
        (void)env; (void)clazz;
        return values[0].f * values[1].f;
    }
};
class MixHandle : public jnivm::MethodHandle {
public:
    jlong StaticInvoke(jnivm::ENV* env, jnivm::Class* clazz, const jvalue* values,
                       jnivm::impl::MethodHandleBase<jlong>) override {
        (void)env; (void)clazz;
        return (jlong)values[0].i * 1000 + (jlong)(values[1].f * 100.0f) + values[2].j;
    }
};
class EchoHandle : public jnivm::MethodHandle {
public:
    jobject StaticInvoke(jnivm::ENV* env, jnivm::Class* clazz, const jvalue* values,
                         jnivm::impl::MethodHandleBase<jobject>) override {
        (void)clazz;
        JNIEnv* jenv = env->GetJNIEnv();
        const char* in = jenv->GetStringUTFChars((jstring)values[0].l, nullptr);
        std::string text = in ? in : "";
        if (in) jenv->ReleaseStringUTFChars((jstring)values[0].l, in);
        text += "-echo";
        return jenv->NewStringUTF(text.c_str());
    }
};

// Installs the guest-ELF SysV variadic forwarders over the variadic
// Call*Method slots of one env table. Applied to VM::jnienvhooks (envs
// created later) and directly to the pre-existing main-thread env table.
static void InstallVariadicBridges(JNINativeInterface& n,
                                   void* callStaticInt, void* callStaticFloat,
                                   void* callStaticLong, void* callStaticObject) {
    n.CallStaticIntMethod = (decltype(n.CallStaticIntMethod))callStaticInt;
    n.CallStaticFloatMethod = (decltype(n.CallStaticFloatMethod))callStaticFloat;
    n.CallStaticLongMethod = (decltype(n.CallStaticLongMethod))callStaticLong;
    n.CallStaticObjectMethod = (decltype(n.CallStaticObjectMethod))callStaticObject;
}

int main() {
    // Crash-proof diagnostics: a faulting guest call must not swallow the
    // step log.
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    int count = 0;
    wchar_t** arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!arguments || count != 2) {
        std::fprintf(stderr, "usage: stage3.exe test.so\n");
        return 2;
    }
    std::string library_path = utf8_from_wide(arguments[1]);
    LocalFree(arguments);
    for (char& c : library_path) if (c == '\\') c = '/';

    linker::init();
    std::unordered_map<std::string, void*> symbols;
    for (const auto& symbol : shim::get_shimmed_symbols()) symbols[symbol.name] = symbol.value;
    std::printf("[stage3] publishing %zu SysV-bridged libc symbols\n", symbols.size());
    if (!linker::load_library("libc.so", symbols)) {
        std::fprintf(stderr, "[stage3] could not register virtual libc.so\n");
        return 3;
    }

    void* library = linker::dlopen(library_path.c_str(), RTLD_NOW);
    if (!library) {
        std::fprintf(stderr, "[stage3] dlopen failed: %s\n", linker_error());
        return 4;
    }
    std::printf("[stage3] loaded Android ELF at 0x%zx\n", linker::get_library_base(library));

    // Stage 3B: load the SysV variadic bridge ELF, then install its
    // forwarders over the variadic Call*Method slots. AddHook applies in
    // VM::CreateEnv, so every JNIEnv created below carries the bridges.
    std::string bridge_path = library_path;
    {
        auto slash = bridge_path.find_last_of('/');
        bridge_path = (slash == std::string::npos)
            ? std::string("bridge.so")
            : bridge_path.substr(0, slash + 1) + "bridge.so";
    }
    void* bridge = linker::dlopen(bridge_path.c_str(), RTLD_NOW);
    if (!bridge) {
        std::fprintf(stderr, "[stage3] bridge dlopen failed: %s\n", linker_error());
        return 5;
    }
    std::printf("[stage3] loaded SysV variadic bridge at 0x%zx\n", linker::get_library_base(bridge));
    void* bridge_int = linker::dlsym(bridge, "mce_CallStaticIntMethod");
    void* bridge_float = linker::dlsym(bridge, "mce_CallStaticFloatMethod");
    void* bridge_long = linker::dlsym(bridge, "mce_CallStaticLongMethod");
    void* bridge_obj = linker::dlsym(bridge, "mce_CallStaticObjectMethod");
    if (!bridge_int || !bridge_float || !bridge_long || !bridge_obj) {
        std::fprintf(stderr, "[stage3] missing bridge export: %s\n", linker_error());
        return 5;
    }

    // Bring up the JNI VM before the guest runs JNI_OnLoad.
    jnivm::VM vm;
    JavaVM* javavm = vm.GetJavaVM();
    vm.AddHook([bridge_int, bridge_float, bridge_long, bridge_obj](JNINativeInterface& n) {
        InstallVariadicBridges(n, bridge_int, bridge_float, bridge_long, bridge_obj);
    });
    JNIEnv* env = vm.GetJNIEnv();
    if (!javavm || !env) {
        std::fprintf(stderr, "[stage3] could not create JNI VM/env\n");
        return 5;
    }
    // jnivm::VM's constructor runs initialize(), which creates the main
    // thread's env BEFORE AddHook was registered - that env's table copy
    // predates the bridges, and GetJNIEnv()/GetEnv() keep returning it.
    // Patch its live table directly; AddHook still covers envs created
    // later (e.g. the attached worker thread).
    InstallVariadicBridges(*const_cast<JNINativeInterface*>(env->functions),
                           bridge_int, bridge_float, bridge_long, bridge_obj);

    // Register the host MethodHandles the guest will call through the
    // Call*Method slots (both the V paths and the bridged variadic paths).
    {
        jclass clazz = env->FindClass("com/mojang/minecraftpe/stage3");
        auto nclass = jnivm::JNITypes<std::shared_ptr<jnivm::Class>>::JNICast(
            jnivm::ENV::FromJNIEnv(env), clazz);
        if (!clazz || !nclass) {
            std::fprintf(stderr, "[stage3] probe class not available\n");
            return 7;
        }
        auto addMethod = [&](const char* name, const char* sig,
                             const std::shared_ptr<jnivm::MethodHandle>& handle) {
            auto m = std::make_shared<jnivm::Method>();
            m->name = name;
            m->signature = sig;
            m->_static = true;
            m->nativehandle = handle;
            nclass->methods.push_back(std::move(m));
        };
        addMethod("sum2", "(II)I", std::make_shared<SumHandle>());
        addMethod("fmul", "(FF)F", std::make_shared<FMulHandle>());
        addMethod("mix", "(IFJ)J", std::make_shared<MixHandle>());
        addMethod("echo", "(Ljava/lang/String;)Ljava/lang/String;", std::make_shared<EchoHandle>());
    }

    auto on_load = reinterpret_cast<jint (SYSV_ABI*)(JavaVM*, void*)>(linker::dlsym(library, "JNI_OnLoad"));
    auto thread_probe = reinterpret_cast<int (SYSV_ABI*)()>(linker::dlsym(library, "jni_thread_probe"));
    if (!on_load || !thread_probe) {
        std::fprintf(stderr, "[stage3] missing probe export: %s\n", linker_error());
        return 6;
    }

    jint load_result = on_load(javavm, nullptr);
    std::printf("[stage3] JNI_OnLoad=%d (expected %d)\n", load_result, JNI_VERSION_1_6);

    int thread_result = thread_probe();
    std::printf("[stage3] attach-thread=%d (expected 0)\n", thread_result);

    // Host -> guest: invoke the native the guest registered during JNI_OnLoad.
    int invoke_result = -1000;
    if (load_result == JNI_VERSION_1_6) {
        jclass clazz = env->FindClass("com/mojang/minecraftpe/stage3");
        if (clazz) {
            auto nclass = jnivm::JNITypes<std::shared_ptr<jnivm::Class>>::JNICast(
                jnivm::ENV::FromJNIEnv(env), clazz);
            std::shared_ptr<jnivm::Method> probe;
            if (nclass) {
                for (const auto& method : nclass->methods) {
                    if (method && method->name == "guestProbe") probe = method;
                }
            }
            if (probe) {
                jvalue r = probe->invoke(*env, nclass.get(), (jint)21);
                invoke_result = r.i;
            } else {
                std::fprintf(stderr, "[stage3] guestProbe not found on class\n");
            }
        } else {
            std::fprintf(stderr, "[stage3] host FindClass returned null\n");
        }
    }
    std::printf("[stage3] guest-native(21)=%d (expected 42)\n", invoke_result);

    // Stage 3B probes: V slots through the SysV va_list walker, then the
    // variadic slots through the guest bridge ELF's forwarders.
    auto valist_probe = reinterpret_cast<int (SYSV_ABI*)()>(linker::dlsym(library, "jni_valist_probe"));
    auto variadic_probe = reinterpret_cast<int (SYSV_ABI*)()>(linker::dlsym(library, "jni_variadic_probe"));
    int valist_result = valist_probe ? valist_probe() : -1001;
    int variadic_result = variadic_probe ? variadic_probe() : -1002;
    std::printf("[stage3] valist-walker probe=%d (expected 0)\n", valist_result);
    std::printf("[stage3] variadic-bridge probe=%d (expected 0)\n", variadic_result);

    bool ok3a = load_result == JNI_VERSION_1_6 && thread_result == 0 && invoke_result == 42;
    bool ok3b = valist_result == 0 && variadic_result == 0;
    std::printf("%s\n", ok3a ? "STAGE3A_SONAR_OK" : "STAGE3A_SONAR_WRONG");
    std::printf("%s\n", ok3b ? "STAGE3B_SONAR_OK" : "STAGE3B_SONAR_WRONG");
    return (ok3a && ok3b) ? 0 : 1;
}
