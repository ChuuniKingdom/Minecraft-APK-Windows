#ifndef JNIVM_VM_H_1
#define JNIVM_VM_H_1
#include <memory>
#include <mutex>
#include <vector>
#include <unordered_map>
#include <typeindex>
#include <functional>
#include <jni.h>
#ifdef JNI_DEBUG
#include <jnivm/internal/codegen/namespace.h>
#endif
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <Processthreadsapi.h>
#else
#include <pthread.h>
#endif

namespace jnivm {

#ifdef _WIN32
    using pthread_t = DWORD;
#endif

}

namespace jnivm {
    class ENV;
    class Object;
    class Class;
    class VM {
        // Invocation Table
        JNIInvokeInterface iinterface;
        // Holder of the invocation table
        JavaVM javaVM;
        // Native Interface base Invocation Table
        JNINativeInterface ninterface;
        // Map of all jni threads and local stuff by thread id
        std::unordered_map<pthread_t, std::shared_ptr<ENV>> jnienvs;
        // §826 (issue #40): ENVs parked by DetachCurrentThread. Kept alive
        // forever (ART never frees a JNIEnv's functions table, and guest
        // natives may hold the raw JNIEnv* past the detach), but out of
        // jnienvs so a recycled Windows thread id never reuses a dead
        // thread's per-thread state. Unbounded only for pathological
        // attach/detach churn; the client's per-request worker threads park
        // one ENV each (a few KB) per thread lifetime.
        std::vector<std::shared_ptr<ENV>> detachedEnvs;
    protected:
        void OverrideJNIInvokeInterface(const JNIInvokeInterface& iinterface);
        // If you override this, you have to use the contructor with skipInit=true and call VM::initialize in your derived Class
        virtual std::shared_ptr<ENV> CreateEnv();
        const JNINativeInterface& GetNativeInterfaceTemplate();
        std::vector<std::function<void(JNINativeInterface&)>> jnienvhooks;
    public:
        template<bool ReturnNull>
        static JNINativeInterface GetNativeInterfaceTemplate();

        void AddHook(std::function<void(JNINativeInterface&)>&& hook) {
            jnienvhooks.emplace_back(std::move(hook));
        }
#ifdef JNI_DEBUG
        // For Generating Stub header files out of captured jni usage
        Namespace np;
#endif
        // Map of all classes hooked or implicitly declared
        std::unordered_map<std::string, std::shared_ptr<Class>> classes;

        std::mutex mtx;
        // Stores all global references
        std::vector<std::shared_ptr<Object>> globals;
        // Stores all classes by c++ typeid
        std::unordered_map<std::type_index, std::shared_ptr<Class>> typecheck;
        VM(const VM&) = delete;
        VM(VM&&) = delete;
        // Initialize the native VM instance
        VM();
        // Skip initialize if requested
        VM(bool skipInit, bool ReturnNull = false);
        void initialize();
        // Returns the jni JavaVM
        JavaVM * GetJavaVM();
        // Returns the jni JNIEnv of the current thread
        JNIEnv * GetJNIEnv();
        // Returns the Env of the current thread, or null if this thread never
        // attached. §826 (issue #40): by value on purpose - the map can be
        // mutated concurrently, and a caller that keeps the shared_ptr alive
        // must not race a DetachCurrentThread erase.
        std::shared_ptr<ENV> GetEnv();
        // Shared_ptr to this thread's ENV if attached (empty otherwise). The
        // shared_ptr keeps the ENV alive even if the thread detaches while the
        // caller holds it - this is the ART-compatible lifetime contract the
        // guest's captured JNIEnv* relies on.
        std::shared_ptr<ENV> GetEnvForCurrentThread();

        static VM* FromJavaVM(JavaVM * env);

        // JavaVM invocation table entries. Guest code invokes these through its
        // own compiled JNIInvokeInterface, so they must be System V AMD64.
        // Static members so they can touch jnienvs/CreateEnv like the original
        // constructor-scope lambdas did.
        static JNIVM_SYSV jint jni_DestroyJavaVM(JavaVM *);
        static JNIVM_SYSV jint jni_AttachCurrentThread(JavaVM *, JNIEnv **, void *);
        static JNIVM_SYSV jint jni_DetachCurrentThread(JavaVM *);
        static JNIVM_SYSV jint jni_GetEnv(JavaVM *, void **, jint);
        static JNIVM_SYSV jint jni_AttachCurrentThreadAsDaemon(JavaVM *, JNIEnv **, void *);

#ifdef JNI_DEBUG
        // Dump all classes incl. function referenced or called from the (foreign) code
        // Namespace / Header Pre Declaration (no class body)
        std::string GeneratePreDeclaration();
        // Normal Header with class contents and member declarations
        std::string GenerateHeader();
        // Default Stub implementation of all declared members
        std::string GenerateStubs();
        // Register the previous class types to the java native interface
        std::string GenerateJNIPreDeclaration();
        // Register the previous classes to the java native interface
        std::string GenerateJNIBinding();
        // Dumps all previous functions at once, into a single file
        void GenerateClassDump(const char * path);
#endif
    };
}
#endif