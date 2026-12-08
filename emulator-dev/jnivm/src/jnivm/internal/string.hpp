#include <jnivm/jnitypes.h>
#include <jnivm/string.h>
#include <sstream>

namespace jnivm {

    JNIVM_SYSV jstring NewString(JNIEnv *env, const jchar * str, jsize size);
    JNIVM_SYSV jsize GetStringLength(JNIEnv *env, jstring str);
    JNIVM_SYSV const jchar *GetStringChars(JNIEnv * env, jstring str, jboolean * copy);
    JNIVM_SYSV void ReleaseStringChars(JNIEnv * env, jstring str, const jchar * cstr);
    JNIVM_SYSV jstring NewStringUTF(JNIEnv * env, const char *str);
    JNIVM_SYSV jsize GetStringUTFLength(JNIEnv *, jstring str);
    JNIVM_SYSV const char *GetStringUTFChars(JNIEnv * env, jstring str, jboolean *copy);
    JNIVM_SYSV void ReleaseStringUTFChars(JNIEnv * env, jstring str, const char * cstr);
    JNIVM_SYSV void GetStringRegion(JNIEnv *, jstring str, jsize start, jsize length, jchar * buf);
    JNIVM_SYSV void GetStringUTFRegion(JNIEnv *, jstring str, jsize start, jsize len, char * buf);

}