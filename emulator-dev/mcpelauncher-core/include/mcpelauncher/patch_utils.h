#pragma once

#include <cstdlib>

class PatchUtils {

private:
    static const char* TAG;

public:
    class VtableReplaceHelper {

    private:
        void* lib;
        void** vtable;
        void** referenceVtable;

    public:
        VtableReplaceHelper(void* lib, void** vtable, void** referenceVtable) : lib(lib), vtable(vtable),
                                                                                referenceVtable(referenceVtable) {}

        void replace(void* sym, void* replacement);

        void replace(const char* name, void* replacement);

        template <typename T>
        void replace(void* sym, T replacement) {
            replace(sym, memberFuncCast(replacement));
        }

        template <typename T>
        void replace(const char* name, T replacement) {
            replace(name, memberFuncCast(replacement));
        }

    };

    static void *patternSearch(void *handle, const char *pattern);

    static void patchCallInstruction(void* patchOff, void* func, bool jump);

    // LYRA 2026-12-01: replace a function's entry with an immediate "return 0".
    //
    // patchCallInstruction() can only redirect a call to a host function when
    // the host function is within +-2 GiB of the call site. The guest
    // libraries are mapped far away from the host executable, so a stub that
    // lives in the host cannot be reached with a 32-bit relative jump. This
    // patch needs no host address at all: it replaces the entry of the guest
    // function with the two instructions that set the return value to zero
    // and return.
    static void patchReturnZero(void* funcEntry);

    static size_t getVtableSize(void** vtable);

    template <typename T>
    static void* memberFuncCast(T func) {
        union {
            T func;
            void* ptr;
        } u;
        u.func = func;
        return u.ptr;
    }

};