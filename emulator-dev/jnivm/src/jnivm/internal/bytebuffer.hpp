#pragma once
#include <jni.h>

namespace jnivm {
    JNIVM_SYSV jobject NewDirectByteBuffer(JNIEnv *env, void *buffer, jlong capacity);
    JNIVM_SYSV void *GetDirectBufferAddress(JNIEnv *, jobject bytebuffer);
    JNIVM_SYSV jlong GetDirectBufferCapacity(JNIEnv *, jobject bytebuffer);
}