#include <fake-jni/jvm.h>
#include <stdexcept>

using namespace FakeJni;

FakeJni::Jvm::Jvm(bool skipInit, bool returnNull) : VM(true, returnNull) {
    functions = GetJavaVM()->functions;
    if(!skipInit) {
        initialize();
    }
}

FakeJni::Jvm::Jvm() : Jvm(false, true) {

    // oldinterface = *GetJavaVM()->functions;
    // JNIInvokeInterface patchinterface = *GetJavaVM()->functions;
    // patchinterface.reserved1 = this;
    // // patchinterface.AttachCurrentThread = [](JavaVM *vm, JNIEnv **env, void *reserved) {
    // //     auto jvm = static_cast<Jvm*>(vm->functions->reserved1);
    // //     auto ret = jvm->oldinterface.AttachCurrentThread(vm, env, reserved);
    // //     return ret;
    // // };
    // OverrideJNIInvokeInterface(patchinterface);
}

std::shared_ptr<jnivm::ENV> FakeJni::Jvm::CreateEnv() {
    // §826 (issue #40): re-attach on a thread that already has an Env now
    // REUSES it instead of throwing. The Env is still alive in all cases:
    // still attached (in the VM map) or detached (parked in the VM's
    // graveyard, kept alive so guest-captured JNIEnv* stay valid). The JNI
    // contract is that a re-attached thread gets the same JNIEnv back; the
    // old throw fired exactly when a worker re-attached after its
    // JniEnvContext detached, which is now a supported flow.
    if(auto locked = FakeJni::JniEnvContext::env.env.lock()) {
        return std::shared_ptr<jnivm::ENV>(locked, jnivm::ENV::FromJNIEnv(locked->GetJNIEnv()));
    }
    auto tmpl = GetNativeInterfaceTemplate();
	for(auto && hook : jnienvhooks) {
        hook(tmpl);
    }
    auto ret = std::make_shared<Env>(*this, static_cast<jnivm::VM*>(this), tmpl);
    FakeJni::JniEnvContext::env.env = ret;
    return std::shared_ptr<jnivm::ENV>(ret, jnivm::ENV::FromJNIEnv(ret.get()));
}

std::vector<std::shared_ptr<jnivm::Class>> FakeJni::Jvm::getClasses() {
    std::vector<std::shared_ptr<jnivm::Class>> ret;
    for(auto&& c : classes) {
        ret.emplace_back(c.second);
    }
    return ret;
}