#include <jnivm/method.h>
#include <jnivm/class.h>
#include <jnivm/internal/findclass.h>
#include <functional>

namespace jnivm {

    template<bool isStatic, bool ReturnNull = false, bool AllowNative = false, bool trace = true>
    JNIVM_SYSV jmethodID GetMethodID(JNIEnv *env, jclass cl, const char *str0, const char *str1);

    // ARGENT 2026-12-02: guest-facing GetMethodID. ART resolves a method
    // whether or not a native implementation is registered for it, but jnivm
    // stores RegisterNatives entries as separate Methods with `native` set
    // (matched only when AllowNative=true, which the plain lookup never
    // uses). This wrapper probes the plain method first, then the native
    // entry, so a guest GetMethodID finds both.
    template<bool isStatic, bool ReturnNull = false>
    JNIVM_SYSV jmethodID GetMethodIDGuest(JNIEnv *env, jclass cl, const char *str0, const char *str1);

    template<class T> T defaultVal(ENV* env, std::string signature);
    template<> void defaultVal(ENV* env, std::string signature);
    template<> jobject defaultVal(ENV* env, std::string signature);

    template <class T, class...Y> struct MDispatchBase {
        static JNIVM_SYSV T CallMethod(JNIEnv * env, Y...p, jmethodID id, va_list param);
    };

    template <class T> struct MDispatchBase2 {
        static JNIVM_SYSV T CallMethod(JNIEnv * env, jobject obj, jmethodID id, jvalue * param);
        static JNIVM_SYSV T CallMethod(JNIEnv * env, jobject obj, jclass cl, jmethodID id, jvalue * param);
        static JNIVM_SYSV T CallMethod(JNIEnv * env, jclass cl, jmethodID id, jvalue * param);
    };

    template <class T, class...Y> struct MDispatch : MDispatchBase<T, Y...>, MDispatchBase2<T> {
        using MDispatchBase<T, Y...>::CallMethod;
        using MDispatchBase2<T>::CallMethod;
        // Variadic (...): Windows clang refuses va_start in a sysv_abi function,
        // so this one stays host-Win64. The table initializer casts it into the
        // SysV variadic slot; guest calls through it are NOT correct yet - a
        // true SysV variadic bridge (guest ELF) must replace it before any
        // guest calls these entries.
        static T CallMethod(JNIEnv * env, Y...p, jmethodID id, ...);
    };

    template <class...Y> struct MDispatch<void, Y...> : MDispatchBase<void, Y...>, MDispatchBase2<void> {
        using MDispatchBase<void, Y...>::CallMethod;
        using MDispatchBase2<void>::CallMethod;
        // Same Windows-clang limitation as the non-void variadic overload above.
        static void CallMethod(JNIEnv * env, Y...p, jmethodID id, ...);
    };
}