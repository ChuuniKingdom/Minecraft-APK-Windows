#include <jni.h>
#include <vector>
#include <cstdarg>

namespace jnivm {
    std::vector<jvalue> JValuesfromValist(va_list list, const char* signature);
#ifdef _WIN32
    // System V AMD64 va_list walker: consumes a pointer to the guest's
    // __va_list_tag (register save area) instead of a host va_list. Only
    // needed on Windows, where guest ELF code passes SysV va_list structs
    // while the host's own va_list is a plain char* that va_arg consumes.
    std::vector<jvalue> SysVJValuesfromValist(void* tag, const char* signature);
#endif
}
