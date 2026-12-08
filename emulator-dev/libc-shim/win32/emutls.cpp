#include <libc_shim.h>
#include "abi.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <pthread.h>

namespace shim::win32 {
namespace {

// Bionic's emulated-TLS control block. The layout is fixed by the ABI that
// libminecraftpe.so was compiled against:
//
//   size_t size;                 // +0x00
//   size_t align;                // +0x08
//   union { uintptr_t index; void* address; } object;  // +0x10
//   void* value;                 // +0x18
//
// `object.index` is the per-variable slot number and `value` is the initial
// contents of the variable (null means zero-initialised).
struct emutls_control {
    size_t size;
    size_t align;
    union {
        uintptr_t index;
        void* address;
    } object;
    void* value;
};
static_assert(sizeof(emutls_control) == 32, "emutls control ABI changed");

// Per-thread table of emulated TLS variables:
//
//   size_t generation;  // +0x00, always 1
//   size_t count;       // +0x08, number of allocated slots
//   void* entries[];    // +0x10
struct emutls_table {
    size_t generation;
    size_t count;
};

void** emutls_entries(emutls_table* table) {
    return reinterpret_cast<void**>(reinterpret_cast<char*>(table) +
                                     sizeof(emutls_table));
}

// Indices are handed out lazily, under a lock, the first time a control block
// is used. Zero means "not assigned yet", so the first index is 1.
std::mutex g_index_mutex;
uintptr_t g_next_index = 0;

// The per-thread table hangs off a pthread key, exactly like bionic's.
pthread_key_t table_key() {
    static const pthread_key_t key = [] {
        pthread_key_t created = 0;
        pthread_key_create(&created, nullptr);
        return created;
    }();
    return key;
}

uintptr_t assign_index(emutls_control* control) {
    uintptr_t index = control->object.index;
    if (index != 0) return index;
    std::lock_guard<std::mutex> lock(g_index_mutex);
    index = control->object.index;
    if (index == 0) {
        index = ++g_next_index;
        control->object.index = index;
    }
    return index;
}

emutls_table* create_table(uintptr_t index) {
    const size_t count = index + 1;
    const size_t bytes = sizeof(emutls_table) + count * sizeof(void*);
    void* block = std::calloc(1, bytes);
    if (!block) return nullptr;
    auto* table = static_cast<emutls_table*>(block);
    table->generation = 1;
    table->count = count;
    return table;
}

emutls_table* grow_table(emutls_table* table, uintptr_t index) {
    size_t count = table->count * 2;
    if (count <= index) count = index + 1;
    const size_t bytes = sizeof(emutls_table) + count * sizeof(void*);
    void* block = std::realloc(table, bytes);
    if (!block) return table;
    auto* grown = static_cast<emutls_table*>(block);
    std::memset(emutls_entries(grown) + grown->count, 0,
                (count - grown->count) * sizeof(void*));
    grown->count = count;
    return grown;
}

emutls_table* table_for_thread(uintptr_t index) {
    auto* table = static_cast<emutls_table*>(pthread_getspecific(table_key()));
    if (!table) {
        table = create_table(index);
        if (!table) return nullptr;
        pthread_setspecific(table_key(), table);
        return table;
    }
    if (table->count <= index) {
        emutls_table* grown = grow_table(table, index);
        if (grown != table) {
            table = grown;
            pthread_setspecific(table_key(), table);
        }
    }
    return table;
}

// Allocates the storage for one emulated TLS variable. The alignment and the
// "keep the raw pointer just below the aligned block" trick mirror bionic, so
// the storage can be released again later.
void* allocate_variable(emutls_control* control) {
    size_t alignment = control->align;
    if (alignment <= 9) alignment = 8;
    if (alignment & (alignment - 1)) return nullptr;  // not a power of two
    const size_t size = control->size;
    void* raw = std::malloc(size + alignment + 7);
    if (!raw) return nullptr;
    const uintptr_t aligned =
        (reinterpret_cast<uintptr_t>(raw) + alignment + 7) &
        ~(static_cast<uintptr_t>(alignment) - 1);
    *reinterpret_cast<void**>(aligned - 8) = raw;
    if (control->value) {
        std::memcpy(reinterpret_cast<void*>(aligned), control->value, size);
    } else {
        std::memset(reinterpret_cast<void*>(aligned), 0, size);
    }
    return reinterpret_cast<void*>(aligned);
}

SHIM_SYSV void* api_emutls_get_address(emutls_control* control) {
    if (!control) return nullptr;
    const uintptr_t index = assign_index(control);
    emutls_table* table = table_for_thread(index);
    if (!table) return nullptr;
    void** entries = emutls_entries(table);
    void* address = entries[index];
    if (!address) {
        address = allocate_variable(control);
        if (!address) return nullptr;
        entries[index] = address;
    }
    return address;
}

}  // namespace

void add_emutls_symbols(std::vector<shimmed_symbol>& list) {
    // libc++_shared.so already carries a weak definition of this symbol, so
    // the guest normally resolves it there. Publishing an equivalent
    // implementation keeps the loader from ever failing on it.
    list.insert(list.end(), {
        {"__emutls_get_address", (void*)api_emutls_get_address},
    });
}

}  // namespace shim::win32
