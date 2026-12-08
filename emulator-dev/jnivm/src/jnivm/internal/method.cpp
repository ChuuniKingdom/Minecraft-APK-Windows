#include "method.h"
#include "log.h"
#include <jnivm/internal/jValuesfromValist.h>
#include <jnivm/dispatchring.h>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>

using namespace jnivm;

// §826 (issue #40): record the dispatch for the crash-time ring buffer.
// Never throws, never allocates beyond the fixed ring.
static inline void NoteDispatchRing(Class* cl, Method* mid) {
    if(mid && mid->name.data()) {
        diag::NoteDispatch(cl && cl->name.data() ? cl->name.data() : "", mid->name.data());
    }
}

// ARGENT §879 diag (dc §878 proposal): tagged variant of the ring hook -
// renders "M:Class.method" in [crash] jni-recent (see dispatchring.h
// NoteTagged). 'M' marks the Win64 vararg slot body, which only host-direct
// calls reach on Windows.
static inline void NoteDispatchRing(char tag, Class* cl, Method* mid) {
    if(mid && mid->name.data()) {
        diag::NoteTagged(tag, cl && cl->name.data() ? cl->name.data() : "", mid->name.data());
    }
}

template<bool isStatic, bool ReturnNull, bool AllowNative, bool trace>
JNIVM_SYSV jmethodID jnivm::GetMethodID(JNIEnv *env, jclass cl, const char *str0, const char *str1) {
    std::shared_ptr<Method> next;
    std::string sname = str0 ? str0 : "";
    std::string ssig = str1 ? str1 : "";
    auto cur = JNITypes<std::shared_ptr<Class>>::JNICast(ENV::FromJNIEnv(env), cl);
    if(cur) {
        // Rewrite init to Static external function
        if(!isStatic && sname == "<init>") {
            {
                std::lock_guard<std::mutex> lock(cur->mtx);
                auto acbrack = ssig.find(')') + 1;
                ssig.erase(acbrack, std::string::npos);
                ssig.append("L");
                ssig.append(cur->nativeprefix);
                ssig.append(";");
            }
            return GetMethodID<true, ReturnNull, AllowNative, trace>(env, cl, str0, ssig.data());
        }
        else {
            std::lock_guard<std::mutex> lock(cur->mtx);
            std::string &classname = cur->name;
            auto ccl =
                    std::find_if(cur->methods.begin(), cur->methods.end(),
                                            [&sname, &ssig](std::shared_ptr<Method> &namesp) {
                                                return namesp->_static == isStatic && AllowNative == (bool)namesp->native && namesp->name == sname && namesp->signature == ssig;
                                            });
            if (ccl != cur->methods.end()) {
                next = *ccl;
            }
        }
    } else {
#ifdef JNI_DEBUG
        LOG("JNIVM", "Get%sMethodID class is null %s, %s", AllowNative ? "Native" : isStatic ? "Static" : "", str0, str1);
#endif
    }
    if(!next) {
        if(cur && cur->baseclasses) {
            for(auto&& i : cur->baseclasses(ENV::FromJNIEnv(env))) {
                if(i) {
                    auto id = GetMethodID<isStatic, true, AllowNative, false>(env, (jclass)i.get(), str0, str1);
                    if(id) {
                        return id;
                    }
                }
            }
        }
        if(ReturnNull) {
#ifdef JNI_DEBUG
            LOG("JNIVM", "GetMethodID MISS class=`%s` method=`%s` sig=`%s`", cur ? cur->nativeprefix.data() : "?", str0 ? str0 : "?", str1 ? str1 : "?");
#endif
#ifdef JNI_TRACE
            if(trace) {
                LOG("JNIVM", "Unresolved symbol, Class=`%s`, %sMethod=`%s`, Signature=`%s`", cur ? cur->nativeprefix.data() : nullptr, AllowNative ? "Native" : isStatic ? "Static" : "", str0, str1);
            }
#endif
            return nullptr;
        }
        next = std::make_shared<Method>();
        next->name = std::move(sname);
        next->signature = std::move(ssig);
        next->_static = isStatic;
        if(cur) {
            // Class::methods is walked by the lookup above under cur->mtx.
            // Publishing the entry without the mutex lets a concurrent
            // push_back reallocate the vector while another thread is inside
            // find_if, and the reader then copies a destroyed shared_ptr
            // (observed as an AV in the shared_ptr refcount increment).
            // The method is also filled in before it is published, so a
            // reader never sees a half-initialized entry.
            std::lock_guard<std::mutex> lock(cur->mtx);
            cur->methods.push_back(next);
        } else {
            // For Debugging purposes without valid parent class
            JNITypes<std::shared_ptr<Method>>::ToJNIType(ENV::FromJNIEnv(env), next);
        }
#ifdef JNI_DEBUG
        Declare(env, next->signature.data());
#endif
#ifdef JNI_TRACE
        LOG("JNIVM", "Constructed Unresolved symbol, Class=`%s`, %sMethod=`%s`, Signature=`%s`", cur ? cur->nativeprefix.data() : nullptr, AllowNative ? "Native" : isStatic ? "Static" : "", str0, str1);
#endif
    } else {
#ifdef JNI_TRACE
        LOG("JNIVM", "Found symbol, Class=`%s`, %sMethod=`%s`, Signature=`%s`", cur ? cur->nativeprefix.data() : nullptr, AllowNative ? "Native" : isStatic ? "Static" : "", str0, str1);
#endif
    }
    return (jmethodID)next.get();
};

template<bool isStatic, bool ReturnNull>
JNIVM_SYSV jmethodID jnivm::GetMethodIDGuest(JNIEnv *env, jclass cl, const char *str0, const char *str1) {
#ifdef JNI_DEBUG
    if(str0 && (strncmp(str0, "native", 6) == 0 || strncmp(str0, "on", 2) == 0 || strncmp(str0, "Initialize", 10) == 0)) {
        auto cur0 = JNITypes<std::shared_ptr<Class>>::JNICast(ENV::FromJNIEnv(env), cl);
        LOG("JNIVM", "GetMethodIDGuest lookup class=`%s`(%p) method=`%s` sig=`%s` nmethods=%zu nnatives=%zu",
            cur0 ? cur0->nativeprefix.data() : "?", (void*)cur0.get(), str0, str1 ? str1 : "?",
            cur0 ? cur0->methods.size() : (size_t)0, cur0 ? cur0->natives.size() : (size_t)0);
    }
#endif
    if(jmethodID id = GetMethodID<isStatic, true, false, false>(env, cl, str0, str1)) {
        return id;
    }
    if(jmethodID id = GetMethodID<isStatic, true, true, false>(env, cl, str0, str1)) {
#ifdef JNI_DEBUG
        LOG("JNIVM", "GetMethodIDGuest NATIVE HIT method=`%s` sig=`%s`", str0 ? str0 : "?", str1 ? str1 : "?");
#endif
#ifdef JNI_TRACE
        LOG("JNIVM", "Found native symbol, %sMethod=`%s`, Signature=`%s`", isStatic ? "Static" : "", str0 ? str0 : "?", str1 ? str1 : "?");
#endif
        return id;
    }
    return GetMethodID<isStatic, ReturnNull, false, true>(env, cl, str0, str1);
};

template<class T> T jnivm::defaultVal(ENV* env, std::string signature) {
    return {};
}
template<> void jnivm::defaultVal(ENV* env, std::string signature) {
}

template<> jobject jnivm::defaultVal(ENV* env, std::string signature) {
#ifdef JNI_RETURN_NON_ZERO
    if(!signature.empty()) {
        size_t off = signature.find_last_of(")");
        if(signature[off + 1] == '[' ){
#ifdef JNI_TRACE
            LOG("JNIVM", "Construct array=`%s` via New*Array", &signature.data()[off + 1]);
#endif
            switch (signature[off + 2])
            {
            case 'B':
                return env->GetJNIEnv()->NewByteArray(0);
            case 'S':
                return env->GetJNIEnv()->NewShortArray(0);
            case 'C':
                return env->GetJNIEnv()->NewCharArray(0);
            case 'I':
                return env->GetJNIEnv()->NewIntArray(0);
            case 'J':
                return env->GetJNIEnv()->NewLongArray(0);
            case 'F':
                return env->GetJNIEnv()->NewFloatArray(0);
            case 'D':
                return env->GetJNIEnv()->NewDoubleArray(0);
            case 'L':
            case '[':
                return env->GetJNIEnv()->NewObjectArray(0, env->GetJNIEnv()->FindClass(signature[off + 2] == 'L' && signature[signature.size() - 1] == ';' ? signature.substr(off + 3, signature.size() - (off + 4)).data() : &signature.data()[off + 1]), nullptr);
            default:
#ifdef JNI_TRACE
            LOG("JNIVM", "Constructing array=`%s` failed unknown type", &signature.data()[off + 1]);
#endif
                break;
            }
            
        } else if(signature[off + 1] == 'L' && signature[signature.size() - 1] == ';'){
            auto c = env->GetClass(signature.substr(off + 2, signature.size() - (off + 3)).data());
            if(c->Instantiate) {
#ifdef JNI_TRACE
                LOG("JNIVM", "Construct object=`%s` via default constructor", &signature.data()[off + 1]);
#endif
                return JNITypes<std::shared_ptr<Object>>::ToJNIReturnType(env, c->Instantiate(env));
            } else {
                std::lock_guard<std::mutex> guard(env->GetVM()->mtx);
                bool safetocreatedummy = true;
                for(auto&& ty : env->GetVM()->typecheck) {
                    if(ty.second == c) {
                        safetocreatedummy = false;
                        break;
                    }
                }
                if(safetocreatedummy) {
#ifdef JNI_TRACE
                    LOG("JNIVM", "Construct dummy object=`%s`, no native type attached to this Class", &signature.data()[off + 1]);
#endif
                    auto dummy = std::make_shared<Object>();
                    dummy->clazz = c;
                    return JNITypes<std::shared_ptr<Object>>::ToJNIReturnType(env, dummy);
                } else {
#ifdef JNI_TRACE
                    LOG("JNIVM", "You have to create a default constructor for object=`%s` to get a non zero return value", &signature.data()[off + 1]);
#endif
                }
            }
        }
#ifdef JNI_TRACE
        LOG("JNIVM", "Failed to construct return value of signature=`%s`", signature.data());
#endif
    } else {
#ifdef JNI_TRACE
        LOG("JNIVM", "Failed to guess return value of empty signature");
#endif
    }
#endif
    return nullptr;
}

// ARGENT 2026-12-02: invoke a RegisterNatives fnPtr from the guest-side
// Call*Method path. Guest GetMethodID can now hand out native Methods
// (`native` set, `nativehandle` null); the jvalue* CallMethod variants
// dispatch those here instead of silently returning the default value.
// All port-registered natives use integer/pointer args only (Z B C S I J L [),
// which SysV AMD64 passes in 8-byte slots, so forwarding each jvalue slot as
// a jlong reproduces the argument exactly. F/D args or returns would need
// XMM registers and are rejected via `supported`.
static jlong callNativeFnPtr(JNIEnv *env, Method *mid, void *thisOrClass, const jvalue *args, bool *supported) {
    // ARGENT §875 (issue #40): belt-and-suspenders - every current call site
    // checks `mid->native` before reaching here, but a call through a null
    // fnPtr is exactly rip=0x0 acc=8; refuse instead of faulting.
    if(!mid || !mid->native) {
        if(supported) *supported = false;
        return 0;
    }
    const std::string &sig = mid->signature;
    auto rp = sig.find('(');
    auto rb = rp == std::string::npos ? std::string::npos : sig.find(')', rp);
    if(rp == std::string::npos || rb == std::string::npos || rb < rp) {
        if(supported) *supported = false;
        return 0;
    }
    char ret = rb + 1 < sig.size() ? sig[rb + 1] : 'V';
    if(ret == 'F' || ret == 'D') {
#ifdef JNI_TRACE
        LOG("JNIVM", "callNativeFnPtr: float/double return unsupported, Method=`%s` Signature=`%s`", mid->name.data(), sig.data());
#endif
        if(supported) *supported = false;
        return 0;
    }
    std::vector<char> pt;
    for(size_t i = rp + 1; i < rb; ++i) {
        char c = sig[i];
        if(c == 'L') {
            auto sc = sig.find(';', i + 1);
            if(sc == std::string::npos || sc >= rb) break;
            pt.push_back('L');
            i = sc;
        } else if(c == '[') {
            pt.push_back('[');
            while(i + 1 < rb && sig[i + 1] == '[') ++i;
            if(i + 1 < rb && sig[i + 1] == 'L') {
                auto sc = sig.find(';', i + 1);
                if(sc == std::string::npos || sc >= rb) break;
                i = sc;
            }
        } else {
            pt.push_back(c);
        }
    }
    if(pt.size() > 12) {
        if(supported) *supported = false;
        return 0;
    }
    jlong a[12] = {};
    for(size_t k = 0; k < pt.size(); ++k) {
        jvalue v = args ? args[k] : jvalue{};
        switch(pt[k]) {
        case 'Z': a[k] = v.z; break;
        case 'B': a[k] = v.b; break;
        case 'C': a[k] = v.c; break;
        case 'S': a[k] = v.s; break;
        case 'I': a[k] = v.i; break;
        case 'J': a[k] = v.j; break;
        case 'L': case '[': a[k] = (jlong)(intptr_t)v.l; break;
        case 'F': case 'D':
#ifdef JNI_TRACE
            LOG("JNIVM", "callNativeFnPtr: float/double arg unsupported, Method=`%s` Signature=`%s`", mid->name.data(), sig.data());
#endif
            if(supported) *supported = false;
            return 0;
        default: a[k] = 0; break;
        }
    }
    using Fn = jlong (JNIVM_SYSV *)(JNIEnv *, void *, jlong, jlong, jlong, jlong, jlong, jlong, jlong, jlong, jlong, jlong, jlong, jlong);
    return ((Fn)mid->native)(env, thisOrClass, a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10], a[11]);
}

template<class T> static T fromNativeRet(jlong r) {
    return static_cast<T>(r);
}
template<> void fromNativeRet<void>(jlong r) {
    (void)r;
}
template<> jobject fromNativeRet<jobject>(jlong r) {
    return reinterpret_cast<jobject>((intptr_t)r);
}

static Method* findNonVirtualOverload(Class*cl, Method*mid) {
    if(!cl) {
        return mid;
    }
    auto res = std::find_if(cl->methods.begin(), cl->methods.end(), [mid](auto&& m) {
        return !m->_static && mid->name == m->name && mid->signature == m->signature && m->nativehandle;
    });
    if(res != cl->methods.end()) {
        return res->get();
    } else {
        return nullptr;
    }
}

static Method* findVirtualOverload(jnivm::ENV *env, Class*cl, Method*mid) {
    auto r = findNonVirtualOverload(cl, mid);
    if(r != nullptr) {
        return r;
    } else {
        // §826 (issue #40): GetBaseClasses can be empty (e.g. a lookup on a
        // synthetic/unregistered class); indexing [0] on the empty vector is
        // UB. No base left to search - report "no overload" (nullptr).
        auto&& bases = mid->GetBaseClasses(env);
        if(bases.empty()) {
            return nullptr;
        }
        return findVirtualOverload(env, bases[0].get(), mid);
    }
}

template<class T> JNIVM_SYSV T jnivm::MDispatchBase2<T>::CallMethod(JNIEnv *env, jobject obj, jmethodID id, jvalue *param) {
    auto mid = ((Method *)id);
#ifdef JNI_DEBUG
    if(!obj)
        LOG("JNIVM", "CallMethod object is null (method=`%s` sig=`%s`)", mid ? mid->name.data() : "?", mid ? mid->signature.data() : "?");
    if(!id)
        LOG("JNIVM", "CallMethod field is null");
#endif
    if (mid && mid->native && !mid->nativehandle) {
        // ARGENT 2026-12-02: guest-visible RegisterNatives method - invoke
        // the fnPtr instead of silently returning the default value.
        try {
            bool supported = true;
            jlong r = callNativeFnPtr(env, mid, obj, param, &supported);
            if(!supported) {
                return defaultVal<T>(ENV::FromJNIEnv(env), mid->signature);
            }
#if defined(JNI_TRACE) || defined(JNI_DEBUG)
            LOG("JNIVM", "Call Native Member Function Method=`%s` Signature=`%s`", mid->name.data(), mid->signature.data());
#endif
            return fromNativeRet<T>(r);
        } catch (...) {
            auto cur = std::make_shared<Throwable>();
            cur->except = std::current_exception();
            (ENV::FromJNIEnv(env))->current_exception = cur;
            return defaultVal<T>(ENV::FromJNIEnv(env), mid->signature);
        }
    }
    if (mid && mid->nativehandle) {
        auto cl = JNITypes<std::shared_ptr<Class>>::JNICast(ENV::FromJNIEnv(env), env->GetObjectClass(obj));
        mid = findVirtualOverload(ENV::FromJNIEnv(env), cl.get(), mid);
        // §826 (issue #40): null-`this` guard (covers the wrap.h
        // InstanceInvoke hazard at the single choke point every instance
        // dispatch flows through) plus the findVirtualOverload-miss guard -
        // both previously dereferenced a null/garbage pointer here.
        if(!mid || !obj) {
            return defaultVal<T>(ENV::FromJNIEnv(env), mid ? mid->signature : "");
        }
        NoteDispatchRing(cl.get(), mid);
#ifdef JNI_TRACE
        LOG("JNIVM", "Call Member Function Class=`%s` Method=`%s` Signature=`%s`", cl ? cl->nativeprefix.data() : "???", mid->name.data(), mid->signature.data());
#endif
        try {
            return static_cast<jnivm::impl::MethodHandleBase<T>*>(mid->nativehandle.get())->InstanceInvoke(ENV::FromJNIEnv(env), obj, param, jnivm::impl::MethodHandleBase<T>{});
        } catch (...) {
            auto cur = std::make_shared<Throwable>();
            cur->except = std::current_exception();
            (ENV::FromJNIEnv(env))->current_exception = cur;
#ifdef JNI_TRACE
            env->ExceptionDescribe();
#endif
            return defaultVal<T>(ENV::FromJNIEnv(env), mid ? mid->signature : "");
        }
    } else {
#ifdef JNI_TRACE
        auto cl = JNITypes<std::shared_ptr<Class>>::JNICast(ENV::FromJNIEnv(env), env->GetObjectClass(obj));
        LOG("JNIVM", "Call Unknown Member Function Class=`%s` Method=`%s` Signature=`%s`", cl ? cl->nativeprefix.data() : "???", mid ? mid->name.data() : "???", mid ? mid->signature.data() : "???");
#endif
        return defaultVal<T>(ENV::FromJNIEnv(env), mid ? mid->signature : "");
    }
};

template<class T, class... Y> JNIVM_SYSV T jnivm::MDispatchBase<T, Y...>::CallMethod(JNIEnv *env, Y ...p, jmethodID id, va_list param) {
    if(id) {
#ifdef _WIN32
        // The *MethodV slots are only reached from guest ELF code, whose
        // va_list is a SysV __va_list_tag pointer, not a host va_list. The
        // host-Win64 variadic MDispatch below bypasses this path (it goes
        // straight to the jvalue* variants), so no host va_list can arrive
        // here on Windows.
        return MDispatch<T, Y...>::CallMethod(env, p..., id, SysVJValuesfromValist(param, ((Method *)id)->signature.data()).data());
#else
        return MDispatch<T, Y...>::CallMethod(env, p..., id, JValuesfromValist(param, ((Method *)id)->signature.data()).data());
#endif
    } else {
#ifdef JNI_TRACE
        LOG("JNIVM", "CallMethod Method ID is null");
#endif
        return defaultVal<T>(ENV::FromJNIEnv(env), "");
    }
};

// Variadic: host-Win64 on Windows (clang refuses va_start in sysv_abi
// functions). The table initializer casts it into the SysV variadic slot;
// guest calls through those slots are served by the SysV bridge ELF, which
// the harness injects over them via VM::AddHook. Only direct host calls
// reach this Win64 body, and their va_list is a host va_list - consume it
// with the regular va_arg walker and re-enter the jvalue* variants (never
// the va_list variants, which expect SysV __va_list_tag pointers here).
template<class T, class... Y> T jnivm::MDispatch<T, Y...>::CallMethod(JNIEnv *env, Y ...p, jmethodID id, ...) {
    // §879 diag: host-direct vararg marker (guest M calls never reach this
    // body on Windows - they go through the SysV bridge into the jvalue*
    // path, which the untagged hook already records).
    NoteDispatchRing('M', nullptr, (Method *)id);
    va_list l;
    va_start(l, id);
#ifdef _WIN32
    T ret = id ? MDispatch<T, Y...>::CallMethod(env, p..., id, JValuesfromValist(l, ((Method *)id)->signature.data()).data())
               : defaultVal<T>(ENV::FromJNIEnv(env), "");
#else
    T ret = MDispatch<T, Y...>::CallMethod(env, p..., id, l);
#endif
    va_end(l);
    return ret;
};

// Variadic: host-Win64 on Windows, same host-only path as above.
template<class... Y> void jnivm::MDispatch<void, Y...>::CallMethod(JNIEnv *env, Y ...p, jmethodID id, ...) {
    // §879 diag: host-direct vararg marker (see the MDispatch<T,...> body).
    NoteDispatchRing('M', nullptr, (Method *)id);
    va_list l;
    va_start(l, id);
#ifdef _WIN32
    if(id) {
        MDispatch<void, Y...>::CallMethod(env, p..., id, JValuesfromValist(l, ((Method *)id)->signature.data()).data());
    }
#else
    MDispatch<void, Y...>::CallMethod(env, p..., id, l);
#endif
    va_end(l);
};

template<class T> JNIVM_SYSV T jnivm::MDispatchBase2<T>::CallMethod(JNIEnv *env, jobject obj, jclass cl, jmethodID id, jvalue *param) {
    auto mid = ((Method *)id);
#ifdef JNI_DEBUG
    if(!obj)
        LOG("JNIVM", "CallMethod object is null (method=`%s` sig=`%s`)", mid ? mid->name.data() : "?", mid ? mid->signature.data() : "?");
    if(!cl)
        LOG("JNIVM", "CallMethod class is null");
    if(!id)
        LOG("JNIVM", "CallMethod field is null");
#endif
    if (mid && mid->native && !mid->nativehandle) {
        // ARGENT 2026-12-02: guest-visible RegisterNatives method - invoke
        // the fnPtr instead of silently returning the default value.
        try {
            bool supported = true;
            jlong r = callNativeFnPtr(env, mid, obj, param, &supported);
            if(!supported) {
                return defaultVal<T>(ENV::FromJNIEnv(env), mid->signature);
            }
#if defined(JNI_TRACE) || defined(JNI_DEBUG)
            LOG("JNIVM", "Call Native NonVirtual Member Function Method=`%s` Signature=`%s`", mid->name.data(), mid->signature.data());
#endif
            return fromNativeRet<T>(r);
        } catch (...) {
            auto cur = std::make_shared<Throwable>();
            cur->except = std::current_exception();
            (ENV::FromJNIEnv(env))->current_exception = cur;
            return defaultVal<T>(ENV::FromJNIEnv(env), mid->signature);
        }
    }
    if (mid && mid->nativehandle) {
        auto clz = JNITypes<std::shared_ptr<Class>>::JNICast(ENV::FromJNIEnv(env), cl);
#ifdef JNI_TRACE
        LOG("JNIVM", "Call NonVirtual Member Function Class=`%s` Method=`%s` Signature=`%s`", clz ? clz->nativeprefix.data() : "???", mid->name.data(), mid ? mid->signature.data() : "???");
#endif
        mid = findNonVirtualOverload(clz.get(), mid);
        // §826 (issue #40): findNonVirtualOverload returns nullptr on a miss
        // and NonVirtualInstanceInvoke runs wrap code on `obj` - both null
        // derefs guarded now.
        if(!mid || !obj) {
            return defaultVal<T>(ENV::FromJNIEnv(env), mid ? mid->signature : "");
        }
        NoteDispatchRing(clz.get(), mid);
        try {
            return static_cast<jnivm::impl::MethodHandleBase<T>*>(mid->nativehandle.get())->NonVirtualInstanceInvoke(ENV::FromJNIEnv(env), obj, param, jnivm::impl::MethodHandleBase<T>{});
        } catch (...) {
            auto cur = std::make_shared<Throwable>();
            cur->except = std::current_exception();
            (ENV::FromJNIEnv(env))->current_exception = cur;
#ifdef JNI_TRACE
            env->ExceptionDescribe();
#endif
            return defaultVal<T>(ENV::FromJNIEnv(env), mid ? mid->signature : "");
        }
    } else {
#ifdef JNI_TRACE
        auto clz = JNITypes<std::shared_ptr<Class>>::JNICast(ENV::FromJNIEnv(env), cl);
        LOG("JNIVM", "Call Unknown NonVirtual Member Function Class=`%s` Method=`%s` Signature=`%s`", clz ? clz->nativeprefix.data() : "???", mid ? mid->name.data() : "???", mid ? mid->signature.data() : "???");
#endif
        return defaultVal<T>(ENV::FromJNIEnv(env), mid ? mid->signature : "");
    }
};

template<class T> JNIVM_SYSV T jnivm::MDispatchBase2<T>::CallMethod(JNIEnv *env, jclass _cl, jmethodID id, jvalue *param) {
    auto cl = JNITypes<std::shared_ptr<Class>>::JNICast(ENV::FromJNIEnv(env), _cl);
    auto mid = ((Method *)id);
#ifdef JNI_DEBUG
    if(!cl)
        LOG("JNIVM", "CallMethod class is null");
    if(!id)
        LOG("JNIVM", "CallMethod method is null");
#endif
    if (mid && mid->native && !mid->nativehandle) {
        // ARGENT 2026-12-02: guest-visible RegisterNatives method - invoke
        // the fnPtr instead of silently returning the default value.
        try {
            bool supported = true;
            jlong r = callNativeFnPtr(env, mid, (void *)_cl, param, &supported);
            if(!supported) {
                return defaultVal<T>(ENV::FromJNIEnv(env), mid->signature);
            }
#if defined(JNI_TRACE) || defined(JNI_DEBUG)
            LOG("JNIVM", "Call Native Static Function Method=`%s` Signature=`%s`", mid->name.data(), mid->signature.data());
#endif
            return fromNativeRet<T>(r);
        } catch (...) {
            auto cur = std::make_shared<Throwable>();
            cur->except = std::current_exception();
            (ENV::FromJNIEnv(env))->current_exception = cur;
            return defaultVal<T>(ENV::FromJNIEnv(env), mid->signature);
        }
    }
    if (mid && mid->nativehandle) {
#ifdef JNI_TRACE
        LOG("JNIVM", "Call Static Function Class=`%s` Method=`%s` Signature=`%s`", cl ? cl->nativeprefix.data() : "???", mid->name.data(), mid ? mid->signature.data() : "???");
#endif
        NoteDispatchRing(cl.get(), mid);
        try {
             return static_cast<jnivm::impl::MethodHandleBase<T>*>(mid->nativehandle.get())->StaticInvoke(ENV::FromJNIEnv(env), cl.get(), param, jnivm::impl::MethodHandleBase<T>{});
        } catch (...) {
            auto cur = std::make_shared<Throwable>();
            cur->except = std::current_exception();
            (ENV::FromJNIEnv(env))->current_exception = cur;
#ifdef JNI_TRACE
            env->ExceptionDescribe();
#endif
            return defaultVal<T>(ENV::FromJNIEnv(env), mid ? mid->signature : "");
        }
    } else {
#ifdef JNI_TRACE
        LOG("JNIVM", "Call Unknown Static Function Class=`%s` Method=`%s` Signature=`%s`", cl ? cl->nativeprefix.data() : "???", mid ? mid->name.data() : "???", mid ? mid->signature.data() : "???");
#endif
        return defaultVal<T>(ENV::FromJNIEnv(env), mid ? mid->signature : "");
    }
};

template jmethodID jnivm::GetMethodID<true>(JNIEnv *env, jclass cl, const char *str0, const char *str1);
template jmethodID jnivm::GetMethodID<false>(JNIEnv *env, jclass cl, const char *str0, const char *str1);
template jmethodID jnivm::GetMethodID<false, true, true>(JNIEnv *env, jclass cl, const char *str0, const char *str1);
template jmethodID jnivm::GetMethodID<false, true, false, false>(JNIEnv *env, jclass cl, const char *str0, const char *str1);
template jmethodID jnivm::GetMethodID<true, true, false, true>(JNIEnv *env, jclass cl, const char *str0, const char *str1);
template jmethodID jnivm::GetMethodID<false, true, false, true>(JNIEnv *env, jclass cl, const char *str0, const char *str1);
template jmethodID jnivm::GetMethodIDGuest<false, false>(JNIEnv *env, jclass cl, const char *str0, const char *str1);
template jmethodID jnivm::GetMethodIDGuest<false, true>(JNIEnv *env, jclass cl, const char *str0, const char *str1);
template jmethodID jnivm::GetMethodIDGuest<true, false>(JNIEnv *env, jclass cl, const char *str0, const char *str1);
template jmethodID jnivm::GetMethodIDGuest<true, true>(JNIEnv *env, jclass cl, const char *str0, const char *str1);

#define DeclareTemplate(T) template T jnivm::MDispatchBase2<T>::CallMethod(JNIEnv *env, jobject obj, jmethodID id, jvalue *param);\
                           template T jnivm::MDispatchBase<T, jobject>::CallMethod(JNIEnv *env, jobject obj, jmethodID id, va_list param);\
                           template T jnivm::MDispatch<T, jobject>::CallMethod(JNIEnv *env, jobject obj, jmethodID id, ...);\
                           template T jnivm::MDispatchBase2<T>::CallMethod(JNIEnv *env, jclass obj, jmethodID id, jvalue *param);\
                           template T jnivm::MDispatchBase<T, jclass>::CallMethod(JNIEnv *env, jclass obj, jmethodID id, va_list param);\
                           template T jnivm::MDispatch<T, jclass>::CallMethod(JNIEnv *env, jclass obj, jmethodID id, ...);\
                           template T jnivm::MDispatchBase2<T>::CallMethod(JNIEnv *env, jobject obj, jclass c, jmethodID id, jvalue *param);\
                           template T jnivm::MDispatchBase<T, jobject, jclass>::CallMethod(JNIEnv *env, jobject obj, jclass c, jmethodID id, va_list param);\
                           template T jnivm::MDispatch<T, jobject, jclass>::CallMethod(JNIEnv *env, jobject obj, jclass c, jmethodID id, ...)
DeclareTemplate(jboolean);
DeclareTemplate(jbyte);
DeclareTemplate(jshort);
DeclareTemplate(jint);
DeclareTemplate(jlong);
DeclareTemplate(jfloat);
DeclareTemplate(jdouble);
DeclareTemplate(jchar);
DeclareTemplate(jobject);
DeclareTemplate(void);
#undef DeclareTemplate

#define DeclareTemplate(T) template T jnivm::defaultVal(ENV* env, std::string signature)
DeclareTemplate(jboolean);
DeclareTemplate(jbyte);
DeclareTemplate(jshort);
DeclareTemplate(jint);
DeclareTemplate(jlong);
DeclareTemplate(jfloat);
DeclareTemplate(jdouble);
DeclareTemplate(jchar);
#undef DeclareTemplate