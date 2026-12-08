#include <jnivm/env.h>
#include <jnivm/object.h>
#include <jnivm/internal/findclass.h>
#include <jnivm/class.h>
#include <cstdio>
#include <stdexcept>

using namespace jnivm;

jnivm::ENV::ENV(jnivm::VM *vm, const JNINativeInterface &defaultinterface) : magic(kEnvMagic), vm(vm), ninterface(defaultinterface), env{&ninterface}
#ifdef EnableJNIVMGC
, localframe({{}})
#endif
{
    ninterface.reserved0 = this;
}

jnivm::ENV::~ENV() {
    // Poison before anything else tears down: FromJNIEnv() reads only `magic`
    // (first member) through env->functions->reserved0, so mark the ENV dead
    // while the functions table this->env points at is still intact.
    magic = kEnvMagicDead;
    ninterface.reserved0 = nullptr;
}

std::shared_ptr<Class> ENV::GetClass(const char * name) {
	return InternalFindClass(this, name);
}

void jnivm::ENV::OverrideJNINativeInterface(const JNINativeInterface &ninterface) {
	if(ninterface.reserved0 != nullptr && ninterface.reserved0 != this->ninterface.reserved0) {
		throw std::runtime_error("Updating `ninterface.reserved0` to a different value is forbidden");
	}
	auto reserved0 = this->ninterface.reserved0;
	this->ninterface = ninterface;
	this->ninterface.reserved0 = reserved0;
}

jnivm::VM *jnivm::ENV::GetVM() {
    return vm;
}

JNIEnv *jnivm::ENV::GetJNIEnv() {
    return &env;
}

jnivm::ENV *jnivm::ENV::FromJNIEnv(JNIEnv * env) {
	if(env == nullptr || env->functions == nullptr || env->functions->reserved0 == nullptr) throw std::runtime_error("Failed to get reference to jnivm::ENV");
    auto self = static_cast<ENV*>(env->functions->reserved0);
    // §826 (issue #40): a guest native can hold a JNIEnv* past its thread's
    // detach. After destruction the magic flips to kEnvMagicDead; anything
    // else means the memory was reused. Either way the caller is about to
    // dereference a dead ENV - abort with a diagnosed message instead of
    // letting it jump through a garbage functions table (the 0xe1 execute
    // fault signature).
    if(self->magic != kEnvMagic) {
        fprintf(stderr, "[jnivm-fatal] JNIEnv from a destroyed or corrupted ENV (magic=%llx) - guest kept a JNIEnv* past DetachCurrentThread (issue #40)\n",
                (unsigned long long)self->magic);
        abort();
    }
    return self;
}