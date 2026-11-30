#include <jnivm/class.h>
#include "string.hpp"
#include "stringUtil.h"
#include <stdexcept>

using namespace jnivm;

JNIVM_SYSV jstring jnivm::NewString(JNIEnv *env, const jchar * str, jsize size) {
    std::stringstream ss;
    char out[3];
    for (jsize i = 0; i < size; i++) {
        ss.write(out, JCharToUTF(str[i], out, sizeof(out)));
    }
    return JNITypes<std::shared_ptr<String>>::ToJNIType(ENV::FromJNIEnv(env), std::make_shared<String>(ss.str()));
};
JNIVM_SYSV jsize jnivm::GetStringLength(JNIEnv *env, jstring str) {
    if(str) {
        std::shared_ptr<std::string> cstr = JNITypes<std::shared_ptr<String>>::JNICast(ENV::FromJNIEnv(env), str);
        size_t count = 0;
        jsize length = 0;
        auto cur = cstr->data(), end = cur + cstr->length();
        
        while(cur != end && length >= 0) {
            cur += UTFToJCharLength(cur);
            length++;
        }
        if(length < 0) {
            throw std::runtime_error("String to long, to fit in jsize");
        }
        return length;
    } else {
        return 0;
    }
};
JNIVM_SYSV const jchar *jnivm::GetStringChars(JNIEnv * env, jstring str, jboolean * copy) {
    if(str) {
        if(copy) {
            *copy = true;
        }
        jsize length = GetStringLength(env, str);
        // Allocate explicitly allocates string region
        jchar * jstr = new jchar[length];
        env->GetStringRegion(str, 0, length, jstr);
        return jstr;
    } else {
        return new jchar[1] { (jchar)'\0' };
    }
};
JNIVM_SYSV void jnivm::ReleaseStringChars(JNIEnv * env, jstring str, const jchar * cstr) {
    // Free explicitly allocates string region
    delete[] cstr;
};
JNIVM_SYSV jstring jnivm::NewStringUTF(JNIEnv * env, const char *str) {
    return JNITypes<std::shared_ptr<String>>::ToJNIType(ENV::FromJNIEnv(env), std::make_shared<String>(str ? str : ""));
};
JNIVM_SYSV jsize jnivm::GetStringUTFLength(JNIEnv *env, jstring str) {
    if(str) {
        auto length = JNITypes<std::shared_ptr<String>>::JNICast(ENV::FromJNIEnv(env), str)->length();
        if(length > static_cast<size_t>(std::numeric_limits<jsize>::max())) {
            throw std::runtime_error("String to long, to fit in jsize");
        } else {
            return static_cast<jsize>(length);
        }
    }
    return 0;
};
JNIVM_SYSV const char *jnivm::GetStringUTFChars(JNIEnv * env, jstring str, jboolean *copy) {
    if (copy)
        *copy = false;
    return str ? JNITypes<std::shared_ptr<String>>::JNICast(ENV::FromJNIEnv(env), str)->data() : "";
};
JNIVM_SYSV void jnivm::ReleaseStringUTFChars(JNIEnv * env, jstring str, const char * cstr) {
    // Never copied, never free
};

JNIVM_SYSV void jnivm::GetStringRegion(JNIEnv *env, jstring str, jsize start, jsize length, jchar * buf) {
    std::shared_ptr<std::string> cstr = JNITypes<std::shared_ptr<String>>::JNICast(ENV::FromJNIEnv(env), str);
    jchar* bend = buf + length;
    auto cur = cstr->data(), end = cur + cstr->length();
    while(start) {
        cur += UTFToJCharLength(cur);
        start--;
    }
    while(buf != bend) {
        int size;
        *buf = UTFToJChar(cur, size);
        cur += size;
        buf++;
    }
};

JNIVM_SYSV void jnivm::GetStringUTFRegion(JNIEnv *env, jstring str, jsize start, jsize len, char * buf) {
    std::shared_ptr<std::string> cstr = JNITypes<std::shared_ptr<String>>::JNICast(ENV::FromJNIEnv(env), str);
    char * bend = buf + len;
    auto cur = cstr->data(), end = cur + cstr->length();
    while(start) {
        cur += UTFToJCharLength(cur);
        start--;
    }
    while(len) {
        int size = UTFToJCharLength(cur);
        memcpy(buf, cur, size);
        cur += size;
        buf += size;
        len--;
    }
    *buf = '\0';
};