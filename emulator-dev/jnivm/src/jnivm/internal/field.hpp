#pragma once
#include <jni.h>

namespace jnivm {

    template<bool isStatic, bool ReturnNull=false, bool trace = true>
    JNIVM_SYSV jfieldID GetFieldID(JNIEnv *env, jclass cl, const char *name, const char *type);

    template <bool RetNull, class T, class O> JNIVM_SYSV T GetField(JNIEnv *env, O obj, jfieldID id);
    template <class T, class O> JNIVM_SYSV void SetField(JNIEnv *env, O obj, jfieldID id, T value);
}