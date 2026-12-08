#include <jnivm.h>
#ifdef _WIN32
#define pthread_self() GetCurrentThreadId()
#endif
#include <jnivm/internal/skipJNIType.h>
#include <jnivm/internal/findclass.h>
#include <jnivm/internal/jValuesfromValist.h>
#include <jnivm/internal/codegen/namespace.h>
#include <locale>
#include <sstream>
#include <climits>
#include "internal/log.h"
#include <jnivm/weak.h>
#include <stdexcept>

using namespace jnivm;

JNIVM_SYSV jint GetVersion(JNIEnv *) {
	return JNI_VERSION_1_6;
};
JNIVM_SYSV jclass DefineClass(JNIEnv *, const char *, jobject, const jbyte *, jsize) {
#ifdef JNI_DEBUG
	LOG("JNIVM", "DefineClass unsupported");
#endif
	return 0;
};

template<bool returnZero=false>
JNIVM_SYSV jclass FindClass(JNIEnv *env, const char *name) {
	auto&& nenv = *ENV::FromJNIEnv(env);
	std::lock_guard<std::mutex> lock(nenv.GetVM()->mtx);
	return InternalFindClass(env, name, returnZero, true);
};
JNIVM_SYSV jmethodID FromReflectedMethod(JNIEnv *env, jobject obj) {
	if(obj && env->functions->IsSameObject(env, env->functions->GetObjectClass(env, obj), FindClass(env, "java/lang/reflect/Method"))) {
		return (jmethodID) obj;
	} else {
		return nullptr;
	}
};
JNIVM_SYSV jfieldID FromReflectedField(JNIEnv *env, jobject obj) {
	if(obj && env->functions->IsSameObject(env, env->functions->GetObjectClass(env, obj), FindClass(env, "java/lang/reflect/Field"))) {
		return (jfieldID) obj;
	} else {
		return nullptr;
	}
};
JNIVM_SYSV jobject ToReflectedMethod(JNIEnv * env, jclass c, jmethodID mid, jboolean isStatic) {
	auto method = (Method*)mid;
	if(c && method && method->_static == (bool)isStatic) {
		return env->NewLocalRef((jobject) method);
	}
	return 0;
};
JNIVM_SYSV jclass GetSuperclass(JNIEnv * env, jclass c) {
	auto&& cl = JNITypes<std::shared_ptr<jnivm::Class>>::JNICast(ENV::FromJNIEnv(env), c);
	return cl->baseclasses ? (jclass)(cl->baseclasses(ENV::FromJNIEnv(env))[0]).get() : nullptr;
};
bool HasBaseClass(JNIEnv *env, Class* cl, Class* c2) {
	if(cl == c2) {
		return true;
	}
	if(cl->baseclasses) {
		for(auto&& i : cl->baseclasses(ENV::FromJNIEnv(env))) {
			if(i && HasBaseClass(env, i.get(), c2)) {
				return true;
			}
		}
	}
	return false;
}
JNIVM_SYSV jboolean IsAssignableFrom(JNIEnv *env, jclass c1, jclass c2) {
	return HasBaseClass(env, JNITypes<std::shared_ptr<jnivm::Class>>::JNICast(ENV::FromJNIEnv(env), c1).get(), JNITypes<std::shared_ptr<jnivm::Class>>::JNICast(ENV::FromJNIEnv(env), c2).get());
};
JNIVM_SYSV jobject ToReflectedField(JNIEnv * env, jclass c, jfieldID fid, jboolean isStatic) {
	auto field = (Field*)fid;
	if(c && field && field->_static == (bool)isStatic) {
		return env->NewLocalRef((jobject) field);
	}
	return 0;
};
JNIVM_SYSV jint Throw(JNIEnv *env, jthrowable ex) {
	auto except = JNITypes<std::shared_ptr<jnivm::Throwable>>::JNICast(ENV::FromJNIEnv(env), ex);
	(ENV::FromJNIEnv(env))->current_exception = except ? except : nullptr;
	return 0;
};
JNIVM_SYSV jint ThrowNew(JNIEnv *env, jclass c, const char * message) {
	try {
		throw std::runtime_error(message);
	} catch(...) {
		auto th = std::make_shared<Throwable>();
		th->except = std::current_exception();
		(ENV::FromJNIEnv(env))->current_exception = th;
	}
	return 0;
};
JNIVM_SYSV jthrowable ExceptionOccurred(JNIEnv * env) {
	return JNITypes<std::shared_ptr<Throwable>>::ToJNIType(ENV::FromJNIEnv(env), (ENV::FromJNIEnv(env))->current_exception) ;
};
JNIVM_SYSV void ExceptionDescribe(JNIEnv *env) {
	if((ENV::FromJNIEnv(env))->current_exception) {
		try {
			std::rethrow_exception((ENV::FromJNIEnv(env))->current_exception->except);
		} catch (const std::exception& ex) {
			LOG("JNIVM", "Exception with Message `%s` was thrown", ex.what());
		} catch (...) {
		}
	} else {
		LOG("JNIVM", "No pending Exception");
	}
};
JNIVM_SYSV void ExceptionClear(JNIEnv *env) {
	(ENV::FromJNIEnv(env))->current_exception = nullptr;
};
JNIVM_SYSV void FatalError(JNIEnv *, const char * err) {
	LOG("JNIVM", "FatalError called: %s", err);
	abort();
};
JNIVM_SYSV jint PushLocalFrame(JNIEnv * env, jint cap) {
#ifdef EnableJNIVMGC
	auto&& nenv = *ENV::FromJNIEnv(env);
	// Add it to the list
	if(nenv.freeframes.empty()) {
		nenv.localframe.emplace_front();
	} else {
		nenv.localframe.splice_after(nenv.localframe.before_begin(), nenv.freeframes, nenv.freeframes.before_begin());
	}
	// Reserve Memory for the new Frame
	if(cap)
		nenv.localframe.front().reserve(cap);
#endif
	return 0;
};
JNIVM_SYSV jobject PopLocalFrame(JNIEnv * env, jobject result) {
#ifdef EnableJNIVMGC
	auto&& nenv = *ENV::FromJNIEnv(env);
	// save reference on stack
	auto res = JNITypes<std::shared_ptr<Object>>::JNICast(&nenv, result);
	// Clear current Frame and move to freelist
	nenv.localframe.front().clear();
	nenv.freeframes.splice_after(nenv.freeframes.before_begin(), nenv.localframe, nenv.localframe.before_begin());
	if(nenv.localframe.empty()) {
		LOG("JNIVM", "Freed top level frame of this ENV, recreate it");
		nenv.localframe.emplace_front();
	}
	// Add result to previous frame
	if(res) {
		return JNITypes<std::shared_ptr<Object>>::ToJNIType(&nenv, res);
	}
#endif
	return result;
};
jobject NewGlobalRef(JNIEnv * env, std::shared_ptr<Object> obj) {
#ifdef EnableJNIVMGC
	if(!obj) return nullptr;
	auto&& nenv = *ENV::FromJNIEnv(env);
	auto&& nvm = *nenv.GetVM();
	std::lock_guard<std::mutex> guard{nvm.mtx};
	nvm.globals.emplace_back(obj);
#endif
	return (jobject)obj.get();
};
JNIVM_SYSV jobject NewGlobalRef(JNIEnv * env, jobject obj) {
	auto strong = JNITypes<std::shared_ptr<Object>>::JNICast(ENV::FromJNIEnv(env), obj);
	if(!strong) {
		return (jobject)nullptr;
	}
	auto global = std::make_shared<Global>();
	global->wrapped = std::move(strong);
	global->clazz = InternalFindClass(ENV::FromJNIEnv(env), "internal/lang/Global");
	return NewGlobalRef(env, global);
};
void DeleteGlobalRef(JNIEnv * env, std::shared_ptr<Object> obj) {
#ifdef EnableJNIVMGC
	if(!obj) return;
	auto&& nenv = *ENV::FromJNIEnv(env);
	auto&& nvm = *nenv.GetVM();
	std::lock_guard<std::mutex> guard{nvm.mtx};
	auto fe = nvm.globals.end();
	auto f = std::find(nvm.globals.begin(), fe, obj);
	if(f != fe) {
		nvm.globals.erase(f);
	} else {
		LOG("JNIVM", "Failed to delete Global Reference");
	}
#endif
};
JNIVM_SYSV void DeleteGlobalRef(JNIEnv * env, jobject obj) {
	DeleteGlobalRef(env, JNITypes<std::shared_ptr<Global>>::JNICast(ENV::FromJNIEnv(env), obj));
};
void DeleteLocalRef(JNIEnv * env, std::shared_ptr<Object> obj) {
#ifdef EnableJNIVMGC
	if(!obj) return;
	auto&& nenv = *ENV::FromJNIEnv(env);
	for(auto && frame : nenv.localframe) {
		auto fe = frame.end();
		auto f = std::find(frame.begin(), fe, obj);
		if(f != fe) {
			frame.erase(f);
			return;
		}
	}
	LOG("JNIVM", "Failed to delete Local Reference");
#endif
};
JNIVM_SYSV void DeleteLocalRef(JNIEnv * env, jobject obj) {
	DeleteLocalRef(env, JNITypes<std::shared_ptr<Object>>::JNICast(ENV::FromJNIEnv(env), obj));
};
JNIVM_SYSV jboolean IsSameObject(JNIEnv *env, jobject lobj, jobject robj) {
	if(lobj == robj) {
		return true;
	}
	auto l = JNITypes<std::shared_ptr<Object>>::JNICast(ENV::FromJNIEnv(env), lobj);
	auto r = JNITypes<std::shared_ptr<Object>>::JNICast(ENV::FromJNIEnv(env), robj);
	return l.get() == r.get();
};
jobject NewLocalRef(JNIEnv * env, std::shared_ptr<Object> obj) {
#ifdef EnableJNIVMGC
	if(!obj) return nullptr;
	auto&& nenv = *ENV::FromJNIEnv(env);
	// Get the current localframe and create a ref
	nenv.localframe.front().emplace_back(obj);
#endif
	return (jobject)obj.get();
};
JNIVM_SYSV jobject NewLocalRef(JNIEnv * env, jobject obj) {
	return NewLocalRef(env, JNITypes<std::shared_ptr<Object>>::JNICast(ENV::FromJNIEnv(env), obj));
}
JNIVM_SYSV jint EnsureLocalCapacity(JNIEnv * env, jint cap) {
#ifdef EnableJNIVMGC
	auto&& nenv = *ENV::FromJNIEnv(env);
	nenv.localframe.front().reserve(cap);
#endif
	return 0;
};
JNIVM_SYSV jobject AllocObject(JNIEnv *env, jclass cl) {
	LOG("JNIVM", "Not Implemented Method AllocObject called");
	return nullptr;
};

JNIVM_SYSV jclass GetObjectClass(JNIEnv *env, jobject jo) {
	return jo ? JNITypes<std::shared_ptr<jnivm::Class>>::ToJNIType(ENV::FromJNIEnv(env), JNITypes<std::shared_ptr<jnivm::Object>>::JNICast(ENV::FromJNIEnv(env), jo)->getClassInternal(ENV::FromJNIEnv(env))) : env->FindClass("Invalid");
};
JNIVM_SYSV jboolean IsInstanceOf(JNIEnv *env, jobject jo, jclass cl) {
	return jo && IsAssignableFrom(env, GetObjectClass(env, jo), cl);
};

#include "internal/method.h"

#include "internal/field.hpp"

#include "internal/string.hpp"

#include "internal/array.hpp"

JNIVM_SYSV jint RegisterNatives(JNIEnv *env, jclass c, const JNINativeMethod *method, jint i) {
	auto&& clazz = JNITypes<std::shared_ptr<jnivm::Class>>::JNICast(ENV::FromJNIEnv(env), c);
	if(!clazz) {
		LOG("JNIVM", "RegisterNatives failed, class is nullptr");
	} else {
		std::lock_guard<std::mutex> lock(clazz->mtx);
		while(i--) {
			clazz->natives[method->name] = method->fnPtr;
#ifdef JNI_DEBUG
			LOG("JNIVM", "RegisterNatives class=`%s`(%p) name=`%s` sig=`%s` fn=%p", clazz->nativeprefix.data(), (void*)clazz.get(), method->name, method->signature, method->fnPtr);
#endif
#ifdef JNI_TRACE
			std::stringstream ss;
			ss << "Class \"" << clazz->nativeprefix << "\" registred native method: " << method->name << " signature: " << method->signature;
			LOG("JNIVM", "%s", ss.str().data());
#endif
			auto m = std::make_shared<Method>();
			m->name = method->name;
			m->signature = method->signature;
			m->native = method->fnPtr;
			clazz->methods.push_back(m);
			method++;
		}
	}
	return 0;
};
JNIVM_SYSV jint UnregisterNatives(JNIEnv *env, jclass c) {
	auto&& clazz = JNITypes<std::shared_ptr<jnivm::Class>>::JNICast(ENV::FromJNIEnv(env), c);
	if(!clazz) {
		LOG("JNIVM", "UnRegisterNatives failed, class is nullptr");
	} else {
		std::lock_guard<std::mutex> lock(clazz->mtx);
		clazz->natives.clear();
		for(size_t i = 0; i < clazz->methods.size(); ++i) {
			if(clazz->methods[i]->native) {
				clazz->methods.erase(clazz->methods.begin() + i);
				--i;
			}
		}
	}
	return 0;
};

JNIVM_SYSV jint MonitorEnter(JNIEnv *env, jobject o) {
	JNITypes<std::shared_ptr<jnivm::Object>>::JNICast(ENV::FromJNIEnv(env), o)->lock.lock.lock();
	return 0;
};
JNIVM_SYSV jint MonitorExit(JNIEnv *env, jobject o) {
	JNITypes<std::shared_ptr<jnivm::Object>>::JNICast(ENV::FromJNIEnv(env), o)->lock.lock.unlock();
	return 0;
}

JNIVM_SYSV jint GetJavaVM(JNIEnv * env, JavaVM ** vm) {
	if(vm) {
		std::lock_guard<std::mutex> lock((ENV::FromJNIEnv(env))->GetVM()->mtx);
		*vm = (ENV::FromJNIEnv(env))->GetVM()->GetJavaVM();
	}
	return 0;
}

JNIVM_SYSV jweak NewWeakGlobalRef(JNIEnv *env, jobject obj) {
	auto strong = JNITypes<std::shared_ptr<Object>>::JNICast(ENV::FromJNIEnv(env),obj);
	if(!strong) {
		return (jweak)nullptr;
	}
	auto weak = std::make_shared<Weak>();
	weak->wrapped = strong;
	weak->clazz = InternalFindClass(ENV::FromJNIEnv(env), "java/lang/ref/WeakReference");

	return (jweak) NewGlobalRef(env, weak);
}
JNIVM_SYSV void DeleteWeakGlobalRef(JNIEnv *env, jweak w) {
	DeleteGlobalRef(env, JNITypes<std::shared_ptr<Weak>>::JNICast(ENV::FromJNIEnv(env), w));
}

JNIVM_SYSV jboolean ExceptionCheck(JNIEnv *env) {
	return (bool)(ENV::FromJNIEnv(env))->current_exception;
}
#include "internal/bytebuffer.hpp"

JNIVM_SYSV jobjectRefType GetObjectRefType(JNIEnv *env, jobject obj) {
	if(!obj) {
		return jobjectRefType::JNIInvalidRefType;
	}
	auto o = reinterpret_cast<Object*>(obj);
	if(dynamic_cast<Weak*>(o)) {
		return jobjectRefType::JNIWeakGlobalRefType;
	} else if(dynamic_cast<Global*>(o)){
		return jobjectRefType::JNIGlobalRefType;
	}
	return jobjectRefType::JNILocalRefType;
};

// Call*Method table regions cycle M(variadic)/V(va_list)/A(jvalue*) per return
// type. On Windows, clang refuses va_start inside a sysv_abi function, so the
// variadic overloads stay host-Win64 and are cast into their SysV variadic
// slots below. KNOWN LIMITATION: guest calls through the variadic and va_list
// slots are not guest-correct yet - a true SysV variadic bridge (and a manual
// SysV __va_list_tag walker for the V slots) must replace them before any
// guest code exercises these entries.
template<class T, size_t Shape> struct CallSlot;
template<class T> struct CallSlot<T, 0> {
	using F = T (JNIVM_SYSV*)(JNIEnv*, jobject, jmethodID, ...);
	static constexpr F Get() { return (F)(T(*)(JNIEnv*, jobject, jmethodID, ...))MDispatch<T, jobject>::CallMethod; }
};
template<class T> struct CallSlot<T, 1> {
	using F = T (JNIVM_SYSV*)(JNIEnv*, jobject, jmethodID, va_list);
	static constexpr F Get() { return MDispatch<T, jobject>::CallMethod; }
};
template<class T> struct CallSlot<T, 2> {
	using F = T (JNIVM_SYSV*)(JNIEnv*, jobject, jmethodID, jvalue*);
	static constexpr F Get() { return MDispatch<T, jobject>::CallMethod; }
};
template<class T, size_t Shape> struct CallNonvirtualSlot;
template<class T> struct CallNonvirtualSlot<T, 0> {
	using F = T (JNIVM_SYSV*)(JNIEnv*, jobject, jclass, jmethodID, ...);
	static constexpr F Get() { return (F)(T(*)(JNIEnv*, jobject, jclass, jmethodID, ...))MDispatch<T, jobject, jclass>::CallMethod; }
};
template<class T> struct CallNonvirtualSlot<T, 1> {
	using F = T (JNIVM_SYSV*)(JNIEnv*, jobject, jclass, jmethodID, va_list);
	static constexpr F Get() { return MDispatch<T, jobject, jclass>::CallMethod; }
};
template<class T> struct CallNonvirtualSlot<T, 2> {
	using F = T (JNIVM_SYSV*)(JNIEnv*, jobject, jclass, jmethodID, jvalue*);
	static constexpr F Get() { return MDispatch<T, jobject, jclass>::CallMethod; }
};
template<class T, size_t Shape> struct CallStaticSlot;
template<class T> struct CallStaticSlot<T, 0> {
	using F = T (JNIVM_SYSV*)(JNIEnv*, jclass, jmethodID, ...);
	static constexpr F Get() { return (F)(T(*)(JNIEnv*, jclass, jmethodID, ...))MDispatch<T, jclass>::CallMethod; }
};
template<class T> struct CallStaticSlot<T, 1> {
	using F = T (JNIVM_SYSV*)(JNIEnv*, jclass, jmethodID, va_list);
	static constexpr F Get() { return MDispatch<T, jclass>::CallMethod; }
};
template<class T> struct CallStaticSlot<T, 2> {
	using F = T (JNIVM_SYSV*)(JNIEnv*, jclass, jmethodID, jvalue*);
	static constexpr F Get() { return MDispatch<T, jclass>::CallMethod; }
};

template<class ...jnitypes> struct JNINativeInterfaceCompose;
template<class X, class ...jnitypes> struct JNINativeInterfaceCompose<X, jnitypes...> {
	using Type = decltype(std::tuple_cat(std::declval<std::tuple<X, X, X>>(), std::declval<typename JNINativeInterfaceCompose<jnitypes...>::Type>()));
};
template<> struct JNINativeInterfaceCompose<> {
	using Type = std::tuple<>;
	template<class Y> using index = std::integral_constant<size_t, 0>;	
};

template<bool ReturnNull, class ...jnitypes> struct InterfaceFactory {
	using SeqM2 = std::make_index_sequence<sizeof...(jnitypes) - 2>;
	using SeqM1 = std::make_index_sequence<sizeof...(jnitypes) - 1>;
	using Seq = std::make_index_sequence<sizeof...(jnitypes) * 3>;
	using compose = JNINativeInterfaceCompose<jnitypes...>;
	using composeType = typename compose::Type;
	template<class seq> struct Impl;
	template<size_t...I> struct Impl<std::integer_sequence<size_t, I...>> {
		template<class seq> struct Impl2;
		template<size_t...IM2> struct Impl2<std::integer_sequence<size_t, IM2...>> {
			template<class seq> struct Impl3;
			template<size_t...IM1> struct Impl3<std::integer_sequence<size_t, IM1...>> {
				static constexpr JNINativeInterface Get() {
					return {
						NULL,
						NULL,
						NULL,
						NULL,
						GetVersion,
						DefineClass,
						FindClass<ReturnNull>,
						FromReflectedMethod,
						FromReflectedField,
						ToReflectedMethod,
						GetSuperclass,
						IsAssignableFrom,
						ToReflectedField,
						Throw,
						ThrowNew,
						ExceptionOccurred,
						ExceptionDescribe,
						ExceptionClear,
						FatalError,
						PushLocalFrame,
						PopLocalFrame,
						NewGlobalRef,
						DeleteGlobalRef,
						DeleteLocalRef,
						IsSameObject,
						NewLocalRef,
						EnsureLocalCapacity,
						AllocObject,
						/* NewObject: variadic slot; the Win64 variadic
						 * definition is cast in. Guest calls here are not
						 * correct until the true SysV variadic bridge lands. */
						/* double cast: first pin the exact Win64 variadic
						 * overload, then reinterpret into the SysV slot */
						(jobject(JNIVM_SYSV*)(JNIEnv*, jclass, jmethodID, ...))(jobject(*)(JNIEnv*, jclass, jmethodID, ...))MDispatch<jobject, jclass>::CallMethod,
						/* NewObjectV (va_list), NewObjectA (jvalue*) */
						MDispatch<jobject, jclass>::CallMethod,
						MDispatch<jobject, jclass>::CallMethod,
						GetObjectClass,
						IsInstanceOf,
						GetMethodIDGuest<false, ReturnNull>,
						/* Call*Method M/V/A slots, shape cycled by I % 3 */
						CallSlot<std::tuple_element_t<I, composeType>, I % 3>::Get() ...,
						CallNonvirtualSlot<std::tuple_element_t<I, composeType>, I % 3>::Get() ...,
						GetFieldID<false, ReturnNull>,
						GetField<ReturnNull, std::tuple_element_t<IM1, std::tuple<jnitypes...>>, jobject>...,
						SetField<std::tuple_element_t<IM1, std::tuple<jnitypes...>>, jobject>...,
						GetMethodIDGuest<true, ReturnNull>,
						/* CallStatic*Method M/V/A slots, shape cycled by I % 3 */
						CallStaticSlot<std::tuple_element_t<I, composeType>, I % 3>::Get() ...,
						GetFieldID<true, ReturnNull>,
						GetField<ReturnNull, std::tuple_element_t<IM1, std::tuple<jnitypes...>>, jclass>...,
						SetField<std::tuple_element_t<IM1, std::tuple<jnitypes...>>, jclass>...,
						NewString,
						GetStringLength,
						GetStringChars,
						ReleaseStringChars,
						NewStringUTF,
						GetStringUTFLength,
						GetStringUTFChars,
						ReleaseStringUTFChars,
						GetArrayLength,
						NewObjectArray,
						GetObjectArrayElement,
						SetObjectArrayElement,
						NewArray<std::tuple_element_t<IM2 + 1, std::tuple<jnitypes...>>>...,
						GetArrayElements<std::tuple_element_t<IM2 + 1, std::tuple<jnitypes...>>>...,
						ReleaseArrayElements<std::tuple_element_t<IM2 + 1, std::tuple<jnitypes...>>>...,
						GetArrayRegion<std::tuple_element_t<IM2 + 1, std::tuple<jnitypes...>>>...,
						SetArrayRegion<std::tuple_element_t<IM2 + 1, std::tuple<jnitypes...>>>...,
						RegisterNatives,
						UnregisterNatives,
						MonitorEnter,
						MonitorExit,
						::GetJavaVM,
						GetStringRegion,
						GetStringUTFRegion,
						GetArrayElements<void>,
						ReleaseArrayElements<void>,
						GetStringChars,
						ReleaseStringChars,
						NewWeakGlobalRef,
						DeleteWeakGlobalRef,
						ExceptionCheck,
						NewDirectByteBuffer,
						GetDirectBufferAddress,
						GetDirectBufferCapacity,
						GetObjectRefType,
					};
				}
			};
		};
	};
	using Type = typename Impl<Seq>::template Impl2<SeqM2>::template Impl3<SeqM1>;
};

template<bool ReturnNull> JNINativeInterface jnivm::VM::GetNativeInterfaceTemplate() {
	return InterfaceFactory<ReturnNull, jobject, jboolean, jbyte, jchar, jshort, jint, jlong, jfloat, jdouble, void>::Type::Get();
}

// JavaVM table entries: the guest invokes these through its own compiled
// JNIInvokeInterface, so they must use the System V AMD64 ABI. Defined as
// static members of VM so they can access jnienvs/CreateEnv (the upstream
// constructor-scope lambdas had that access implicitly).
JNIVM_SYSV jint jnivm::VM::jni_DestroyJavaVM(JavaVM *) {
	return JNI_OK;
}
JNIVM_SYSV jint jnivm::VM::jni_AttachCurrentThread(JavaVM *vm, JNIEnv **penv, void * args) {
	auto&& nvm = *VM::FromJavaVM(vm);
	std::lock_guard<std::mutex> lock(nvm.mtx);
	auto&& nenv = nvm.jnienvs[pthread_self()];
	if(!nenv) {
		nenv = nvm.CreateEnv();
	}
	if(penv) {
		*penv = nenv->GetJNIEnv();
	}
	return JNI_OK;
}
JNIVM_SYSV jint jnivm::VM::jni_DetachCurrentThread(JavaVM *vm) {
	auto&& nvm = *VM::FromJavaVM(vm);
	std::lock_guard<std::mutex> lock(nvm.mtx);
	auto fe = nvm.jnienvs.end();
	auto f = nvm.jnienvs.find(pthread_self());
	if(f != fe) {
		// §826 (issue #40): park the ENV instead of destroying it. ART never
		// frees a thread's JNIEnv on detach - the functions table stays valid
		// for the process lifetime, so late/stray calls on a pointer the
		// guest captured are benign. jnivm used to destroy the ENV (and its
		// JNINativeInterface) here while the guest's natives had already
		// captured the raw JNIEnv*; the next use jumped through freed memory
		// (the 0xe1 execute fault in issue #40). The ENV leaves the map so a
		// recycled Windows thread id cannot pick up a dead thread's
		// per-thread state, and re-attaching creates a fresh ENV.
		nvm.detachedEnvs.push_back(std::move(f->second));
		nvm.jnienvs.erase(f);
	}
	return JNI_OK;
}
JNIVM_SYSV jint jnivm::VM::jni_GetEnv(JavaVM *vm, void **penv, jint) {
	if(penv) {
		return vm->AttachCurrentThread((JNIEnv**)penv, nullptr);
	}
	return JNI_OK;
}
JNIVM_SYSV jint jnivm::VM::jni_AttachCurrentThreadAsDaemon(JavaVM * vm, JNIEnv ** penv, void * args) {
	return vm->AttachCurrentThread(penv, args);
}

jnivm::VM::VM(bool skipInit, bool ReturnNull) : ninterface(ReturnNull ? GetNativeInterfaceTemplate<true>() : GetNativeInterfaceTemplate<false>()), iinterface({
			this,
			NULL,
			NULL,
			jni_DestroyJavaVM,
			jni_AttachCurrentThread,
			jni_DetachCurrentThread,
			jni_GetEnv,
			jni_AttachCurrentThreadAsDaemon,
	}) {

#ifdef JNI_DEBUG
	np.name = "jnivm";
#endif
	javaVM.functions = &iinterface;
	if(skipInit == false)
		initialize();
}

jnivm::VM::VM() : VM(false) {};

namespace {
	// Android's JNI_OnLoad obtains the application class loader with
	//
	//     MainActivity.class.getClassLoader()
	//
	// i.e. it calls the *instance* method getClassLoader() on a
	// java.lang.Class instance. jnivm's builtin java/lang/Class has no
	// methods at all, so the guest's GetMethodID() fell through to an
	// unresolved symbol, the call returned null and the class loader
	// stayed NULL - the guest aborted with
	// "Failed to initialize JavaClassLoader".
	//
	// The class loader itself is an instance of the application's
	// registered java/lang/ClassLoader class (the port registers it in
	// mcpelauncher-client/src/jni/jni_support.cpp). It is looked up at
	// call time, because the application classes are registered after the
	// VM has been created.
	class ClassLoaderMethodHandle : public jnivm::MethodHandle {
	public:
		jobject InstanceInvoke(jnivm::ENV* env, jobject obj, const jvalue* values,
							   jnivm::impl::MethodHandleBase<jobject>) override {
			auto clazz = jnivm::InternalFindClass(env, "java/lang/ClassLoader", false, true);
			if(!clazz || !clazz->Instantiate) {
				LOG("JNIVM", "java/lang/Class.getClassLoader(): no java/lang/ClassLoader registered");
				return nullptr;
			}
			return JNITypes<std::shared_ptr<Object>>::ToJNIReturnType(env, clazz->Instantiate(env));
		}
	};
}

void VM::initialize() {
	auto env = jnienvs[pthread_self()] = CreateEnv();
	env->GetClass<Object>("java/lang/Object");
	auto jclass = env->GetClass<Class>("java/lang/Class");
	// java.lang.Class.getClassLoader() - the guest needs the application
	// class loader during JNI_OnLoad to find its own Java classes.
	{
		std::lock_guard<std::mutex> lock(jclass->mtx);
		auto existing = std::find_if(jclass->methods.begin(), jclass->methods.end(),
									 [](const std::shared_ptr<Method>& m) {
										 return !m->_static && m->name == "getClassLoader"
											 && m->signature == "()Ljava/lang/ClassLoader;";
									 });
		if(existing == jclass->methods.end()) {
			auto m = std::make_shared<Method>();
			m->name = "getClassLoader";
			m->signature = "()Ljava/lang/ClassLoader;";
			m->_static = false;
			m->nativehandle = std::make_shared<ClassLoaderMethodHandle>();
			jclass->methods.push_back(m);
		}
	}
	env->GetClass<String>("java/lang/String");
	env->GetClass<ByteBuffer>("java/nio/ByteBuffer");
	env->GetClass<Throwable>("java/lang/Throwable");
	env->GetClass<Method>("java/lang/reflect/Method");
	env->GetClass<Field>("java/lang/reflect/Field");
	env->GetClass<Weak>("java/lang/ref/WeakReference");
	env->GetClass<Global>("internal/lang/Global");
}

JavaVM *VM::GetJavaVM() {
	return &javaVM;
}

JNIEnv *VM::GetJNIEnv() {
	auto env = GetEnvForCurrentThread();
	return env ? env->GetJNIEnv() : nullptr;
}

std::shared_ptr<ENV> VM::GetEnv() {
#ifdef EnableJNIVMGC
	std::lock_guard<std::mutex> lock(mtx);
	auto f = jnienvs.find(pthread_self());
	return f != jnienvs.end() ? f->second : nullptr;
#else
	std::lock_guard<std::mutex> lock(mtx);
	return jnienvs.empty() ? nullptr : jnienvs.begin()->second;
#endif
}

std::shared_ptr<ENV> VM::GetEnvForCurrentThread() {
	std::lock_guard<std::mutex> lock(mtx);
	auto f = jnienvs.find(pthread_self());
	return f != jnienvs.end() ? f->second : nullptr;
}

void jnivm::VM::OverrideJNIInvokeInterface(const JNIInvokeInterface &iinterface) {
	if(iinterface.reserved0 != nullptr && iinterface.reserved0 != this->iinterface.reserved0) {
		throw std::runtime_error("Updating `iinterface.reserved0` to a different value is forbidden");
	}
	auto reserved0 = this->iinterface.reserved0;
	this->iinterface = iinterface;
	this->iinterface.reserved0 = reserved0;
}

std::shared_ptr<jnivm::ENV> jnivm::VM::CreateEnv() {
	auto tmpl = GetNativeInterfaceTemplate();
	for(auto && hook : jnienvhooks) {
        hook(tmpl);
    }
	return std::make_shared<ENV>(this, tmpl);
}

const JNINativeInterface &jnivm::VM::GetNativeInterfaceTemplate() {
	return ninterface;
}

jnivm::VM *jnivm::VM::FromJavaVM(JavaVM *vm) {
	if(vm == nullptr || vm->functions->reserved0 == nullptr) throw std::runtime_error("Failed to get reference to jnivm::VM");
    return static_cast<jnivm::VM*>(vm->functions->reserved0);
}

template JNINativeInterface jnivm::VM::GetNativeInterfaceTemplate<true>();
template JNINativeInterface jnivm::VM::GetNativeInterfaceTemplate<false>();