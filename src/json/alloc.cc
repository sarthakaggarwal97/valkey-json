#include "json/memory.h"
#include "json/alloc.h"
#include "json/stats.h"
#include <cstdio>
#include <cstring>

extern "C" {
#define VALKEYMODULE_EXPERIMENTAL_API
#include <./include/valkeymodule.h>
}

//
// With memory traps off (the normal case) the allocation functions below talk to the engine's
// allocator directly and ask for the block size once, instead of going through memory_alloc and
// memory_allocsize which each look the size up again.
//
void *dom_alloc(size_t size) {
    if (!memory_traps_enabled()) {
        void *ptr = ValkeyModule_Alloc(size);
        size_t real_size = ValkeyModule_MallocSize(ptr);
        totalMemoryUsage += real_size;
        jsonstats_increment_used_mem(real_size);
        return ptr;
    }
    void *ptr = memory_alloc(size);
    // actually allocated size may not be same as the requested size
    size_t real_size = memory_allocsize(ptr);
    jsonstats_increment_used_mem(real_size);
    return ptr;
}

void dom_free(void *ptr) {
    if (!memory_traps_enabled()) {
        if (!ptr) {
            jsonstats_decrement_used_mem(ValkeyModule_MallocSize(ptr));
            return;
        }
        size_t size = ValkeyModule_MallocSize(ptr);
        totalMemoryUsage -= size;
        ValkeyModule_Free(ptr);
        jsonstats_decrement_used_mem(size);
        return;
    }
    size_t size = memory_allocsize(ptr);
    memory_free(ptr);
    jsonstats_decrement_used_mem(size);
}

void *dom_realloc(void *orig_ptr, size_t new_size) {
    // We need to handle the following two edge cases first. Otherwise, the following
    // calculation of the incremented/decremented amount will fail.
    if (new_size == 0 && orig_ptr != nullptr) {
        dom_free(orig_ptr);
        return nullptr;
    }
    if (orig_ptr == nullptr) return dom_alloc(new_size);

    size_t orig_size, real_new_size;
    void *new_ptr;
    if (!memory_traps_enabled()) {
        orig_size = ValkeyModule_MallocSize(orig_ptr);
        new_ptr = ValkeyModule_Realloc(orig_ptr, new_size);
        real_new_size = ValkeyModule_MallocSize(new_ptr);
        totalMemoryUsage += real_new_size - orig_size;
    } else {
        orig_size = memory_allocsize(orig_ptr);
        new_ptr = memory_realloc(orig_ptr, new_size);
        // actually allocated size may not be same as the requested size
        real_new_size = memory_allocsize(new_ptr);
    }
    if (real_new_size > orig_size)
        jsonstats_increment_used_mem(real_new_size - orig_size);
    else if (real_new_size < orig_size)
        jsonstats_decrement_used_mem(orig_size - real_new_size);

    return new_ptr;
}

char *dom_strdup(const char *s) {
    size_t size = strlen(s) + 1;
    char *dup = static_cast<char*>(dom_alloc(size));
    strncpy(dup, s, size);
    return dup;
}

char *dom_strndup(const char *s, const size_t n) {
    char *dup = static_cast<char*>(dom_alloc(n + 1));
    strncpy(dup, s, n);
    dup[n] = '\0';
    return dup;
}
