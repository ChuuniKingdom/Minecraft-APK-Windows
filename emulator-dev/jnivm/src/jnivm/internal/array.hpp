#pragma once
#include <jnivm/array.h>
#include <jnivm/jnitypes.h>

namespace jnivm {

    JNIVM_SYSV jsize GetArrayLength(JNIEnv *, jarray a);
    JNIVM_SYSV jobjectArray NewObjectArray(JNIEnv * env, jsize length, jclass c, jobject init);
    JNIVM_SYSV jobject GetObjectArrayElement(JNIEnv *env, jobjectArray a, jsize i );
    JNIVM_SYSV void SetObjectArrayElement(JNIEnv *, jobjectArray a, jsize i, jobject v);
    template <class T> JNIVM_SYSV typename JNITypes<T>::Array NewArray(JNIEnv * env, jsize length);
    template <class T>
    JNIVM_SYSV T *GetArrayElements(JNIEnv *, typename JNITypes<T>::Array a, jboolean *iscopy);
    template <class T>
    JNIVM_SYSV void ReleaseArrayElements(JNIEnv *, typename JNITypes<T>::Array a, T *carr, jint);
    template <class T>
    JNIVM_SYSV void GetArrayRegion(JNIEnv *, typename JNITypes<T>::Array a, jsize start, jsize len, T * buf);
    template <class T>
    JNIVM_SYSV void SetArrayRegion(JNIEnv *, typename JNITypes<T>::Array a, jsize start, jsize len, const T * buf);
}