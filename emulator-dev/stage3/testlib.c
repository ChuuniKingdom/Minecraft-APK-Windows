// Real x86_64 Android-ABI ELF exercising the jnivm JNI bridge from the guest
// side: JavaVM GetEnv, JNIEnv table calls, RegisterNatives, and thread attach.
// Every function pointer below is executed with the System V AMD64 ABI.
#include "jni.h"

typedef unsigned long uintptr_t;
typedef unsigned long pthread_t;
extern int strcmp(const char*, const char*);
extern int pthread_create(pthread_t*, const void*, void* (*)(void*), void*);
extern int pthread_join(pthread_t, void**);

static const char* probe_class = "com/mojang/minecraftpe/stage3";

static JavaVM* guest_vm;

static jint guest_native_add(JNIEnv *env, jclass clazz, jint a) {
    (void)env;
    (void)clazz;
    return a + 21;
}

static void* attach_worker(void* arg) {
    JavaVM* vm = (JavaVM*)arg;
    JNIEnv* env = 0;
    if ((*vm)->AttachCurrentThread(vm, &env, 0) != JNI_OK) return (void*)1;
    if ((*env)->GetVersion(env) != JNI_VERSION_1_6) return (void*)2;
    jstring s = (*env)->NewStringUTF(env, "thread");
    if (!s) return (void*)3;
    const char* c = (*env)->GetStringUTFChars(env, s, 0);
    if (!c) return (void*)4;
    int ok = strcmp(c, "thread") == 0;
    (*env)->ReleaseStringUTFChars(env, s, c);
    if (!ok) return (void*)5;
    if ((*vm)->DetachCurrentThread(vm) != JNI_OK) return (void*)6;
    return (void*)7; /* success marker */
}

int jni_thread_probe(void) {
    pthread_t thread = 0;
    if (!guest_vm) return 19;
    if (pthread_create(&thread, 0, attach_worker, guest_vm) != 0) return 20;
    void* result = 0;
    if (pthread_join(thread, &result) != 0) return 21;
    if ((uintptr_t)result != 7) return 30 + (int)(uintptr_t)result;
    return 0;
}

/* ---- Stage 3B: SysV va_list walker (V slots) + variadic bridge (M slots) ---- */

static JNIEnv* probe_env(void) {
    JNIEnv* env = 0;
    if (!guest_vm) return 0;
    if ((*guest_vm)->GetEnv(guest_vm, (void**)&env, JNI_VERSION_1_6) != JNI_OK) return 0;
    return env;
}

/* Guest-side helpers forwarding raw varargs through a genuine SysV va_list
 * into the *MethodV slots (exercises the host SysV __va_list_tag walker). */
static jint call_sumV(JNIEnv* env, jclass cl, jmethodID mid, ...) {
    va_list l;
    va_start(l, mid);
    jint r = (*env)->CallStaticIntMethodV(env, cl, mid, l);
    va_end(l);
    return r;
}
static jfloat call_fmulV(JNIEnv* env, jclass cl, jmethodID mid, ...) {
    va_list l;
    va_start(l, mid);
    jfloat r = (*env)->CallStaticFloatMethodV(env, cl, mid, l);
    va_end(l);
    return r;
}
static jlong call_mixV(JNIEnv* env, jclass cl, jmethodID mid, ...) {
    va_list l;
    va_start(l, mid);
    jlong r = (*env)->CallStaticLongMethodV(env, cl, mid, l);
    va_end(l);
    return r;
}
static jstring call_echoV(JNIEnv* env, jclass cl, jmethodID mid, ...) {
    va_list l;
    va_start(l, mid);
    jstring r = (*env)->CallStaticObjectMethodV(env, cl, mid, l);
    va_end(l);
    return r;
}

/* V slots: int, float, interleaved I/F/J, and an object argument decoded
 * by the host-side SysV __va_list_tag walker. Returns 0 on success. */
int jni_valist_probe(void) {
    JNIEnv* env = probe_env();
    if (!env) return 40;
    jclass cl = (*env)->FindClass(env, probe_class);
    if (!cl) return 41;
    jmethodID sum = (*env)->GetStaticMethodID(env, cl, "sum2", "(II)I");
    if (!sum) return 42;
    if (call_sumV(env, cl, sum, 20, 22) != 42) return 43;
    jmethodID fmul = (*env)->GetStaticMethodID(env, cl, "fmul", "(FF)F");
    if (!fmul) return 44;
    if (call_fmulV(env, cl, fmul, 6.0f, 7.0f) != 42.0f) return 45;
    jmethodID mix = (*env)->GetStaticMethodID(env, cl, "mix", "(IFJ)J");
    if (!mix) return 46;
    /* Host handler computes 5*1000 + (2.5*100) + 40 = 5290. */
    if (call_mixV(env, cl, mix, 5, 2.5f, 40L) != 5290) return 47;
    jmethodID echo = (*env)->GetStaticMethodID(env, cl, "echo", "(Ljava/lang/String;)Ljava/lang/String;");
    if (!echo) return 48;
    jstring in = (*env)->NewStringUTF(env, "va");
    if (!in) return 49;
    jstring out = call_echoV(env, cl, echo, in);
    if (!out) return 50;
    const char* c = (*env)->GetStringUTFChars(env, out, 0);
    if (!c) return 51;
    int ok = strcmp(c, "va-echo") == 0;
    (*env)->ReleaseStringUTFChars(env, out, c);
    return ok ? 0 : 52;
}

/* Variadic (M) slots: the guest calls the slots directly. The harness has
 * replaced them with the SysV bridge ELF's forwarders, which capture the
 * varargs into a real register save area and re-enter the V slots. */
int jni_variadic_probe(void) {
    JNIEnv* env = probe_env();
    if (!env) return 60;
    jclass cl = (*env)->FindClass(env, probe_class);
    if (!cl) return 61;
    jmethodID sum = (*env)->GetStaticMethodID(env, cl, "sum2", "(II)I");
    if (!sum) return 62;
    if ((*env)->CallStaticIntMethod(env, cl, sum, 20, 22) != 42) return 63;
    jmethodID fmul = (*env)->GetStaticMethodID(env, cl, "fmul", "(FF)F");
    if (!fmul) return 64;
    if ((*env)->CallStaticFloatMethod(env, cl, fmul, 6.0f, 7.0f) != 42.0f) return 65;
    jmethodID mix = (*env)->GetStaticMethodID(env, cl, "mix", "(IFJ)J");
    if (!mix) return 66;
    if ((*env)->CallStaticLongMethod(env, cl, mix, 5, 2.5f, 40L) != 5290) return 67;
    jmethodID echo = (*env)->GetStaticMethodID(env, cl, "echo", "(Ljava/lang/String;)Ljava/lang/String;");
    if (!echo) return 68;
    jstring in = (*env)->NewStringUTF(env, "br");
    if (!in) return 69;
    jstring out = (*env)->CallStaticObjectMethod(env, cl, echo, in);
    if (!out) return 70;
    const char* c = (*env)->GetStringUTFChars(env, out, 0);
    if (!c) return 71;
    int ok = strcmp(c, "br-echo") == 0;
    (*env)->ReleaseStringUTFChars(env, out, c);
    return ok ? 0 : 72;
}

jint JNI_OnLoad(JavaVM* vm, void* reserved) {
    (void)reserved;
    guest_vm = vm;
    JNIEnv* env = 0;
    if ((*vm)->GetEnv(vm, (void**)&env, JNI_VERSION_1_6) != JNI_OK) return -1;
    if (!env) return -2;
    if ((*env)->GetVersion(env) != JNI_VERSION_1_6) return -3;
    jclass clazz = (*env)->FindClass(env, probe_class);
    if (!clazz) return -4;
    jstring s = (*env)->NewStringUTF(env, "MCEngine-stage3");
    if (!s) return -5;
    const char* c = (*env)->GetStringUTFChars(env, s, 0);
    if (!c) return -6;
    int ok = strcmp(c, "MCEngine-stage3") == 0;
    (*env)->ReleaseStringUTFChars(env, s, c);
    if (!ok) return -7;
    JavaVM* vm2 = 0;
    if ((*env)->GetJavaVM(env, &vm2) != JNI_OK || vm2 != vm) return -8;
    JNINativeMethod methods[1];
    methods[0].name = "guestProbe";
    methods[0].signature = "(I)I";
    methods[0].fnPtr = (void*)guest_native_add;
    if ((*env)->RegisterNatives(env, clazz, methods, 1) != 0) return -9;
    return JNI_VERSION_1_6;
}
