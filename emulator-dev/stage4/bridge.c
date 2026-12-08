// Stage 4: SysV variadic bridge (guest ELF, Linux target).
//
// Windows clang refuses va_start inside __attribute__((sysv_abi)) host
// functions, so every VARIADIC guest entry point is compiled here, in a
// real guest ELF: va_start captures the raw varargs into the SysV register
// save area, and the call re-enters a non-variadic host shim whose slot
// resolves from the DT_NEEDED virtual libraries (liblog.so,
// libmcpelauncher_mod.so). The Stage 3B JNI Call*Method forwarders are
// kept unchanged - the harness dlsym's them over the variadic slots via
// VM::AddHook exactly as before.
#include "jni.h"

// --- Host shims, resolved from the virtual libraries at load time --------
extern void __android_log_vprint(int prio, const char* tag, const char* fmt, void* args);
extern void __android_log_assert_v(const char* cond, const char* tag, const char* fmt, void* args);
extern void mcpelauncher_vlog(int level, const char* tag, const char* fmt, void* args);

// --- Variadic Android log forwarders -------------------------------------

void __android_log_print(int prio, const char* tag, const char* fmt, ...) {
    va_list l;
    va_start(l, fmt);
    __android_log_vprint(prio, tag, fmt, l);
    va_end(l);
}

void __android_log_assert(const char* cond, const char* tag, const char* fmt, ...) {
    va_list l;
    va_start(l, fmt);
    __android_log_assert_v(cond, tag, fmt, l);
    va_end(l);
}

// --- Variadic mcpelauncher mod-API forwarder -----------------------------

void mcpelauncher_log(int level, const char* tag, const char* fmt, ...) {
    va_list l;
    va_start(l, fmt);
    mcpelauncher_vlog(level, tag, fmt, l);
    va_end(l);
}

// --- Stage 3B JNI variadic forwarders (unchanged) ------------------------

jint mce_CallStaticIntMethod(JNIEnv *env, jclass cl, jmethodID mid, ...) {
    va_list l;
    va_start(l, mid);
    jint r = (*env)->CallStaticIntMethodV(env, cl, mid, l);
    va_end(l);
    return r;
}

jfloat mce_CallStaticFloatMethod(JNIEnv *env, jclass cl, jmethodID mid, ...) {
    va_list l;
    va_start(l, mid);
    jfloat r = (*env)->CallStaticFloatMethodV(env, cl, mid, l);
    va_end(l);
    return r;
}

jlong mce_CallStaticLongMethod(JNIEnv *env, jclass cl, jmethodID mid, ...) {
    va_list l;
    va_start(l, mid);
    jlong r = (*env)->CallStaticLongMethodV(env, cl, mid, l);
    va_end(l);
    return r;
}

jobject mce_CallStaticObjectMethod(JNIEnv *env, jclass cl, jmethodID mid, ...) {
    va_list l;
    va_start(l, mid);
    jobject r = (*env)->CallStaticObjectMethodV(env, cl, mid, l);
    va_end(l);
    return r;
}
