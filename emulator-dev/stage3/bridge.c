// SysV variadic bridge (Stage 3B). Windows clang refuses va_start inside
// __attribute__((sysv_abi)) functions, so the variadic Call*Method table
// slots cannot be implemented in host code. This ELF is cross-compiled
// with a Linux target, where real SysV va_start works. The harness dlsym's
// these forwarders and installs them over the variadic slots via
// VM::AddHook. Each forwarder captures the raw varargs into a genuine
// SysV va_list (register save area) and re-enters the corresponding
// *MethodV slot, whose va_list the host consumes with the SysV-aware
// SysVJValuesfromValist walker.
#include "jni.h"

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
