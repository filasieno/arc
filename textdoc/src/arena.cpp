#include "textdoc/arena.hpp"

#include <sys/mman.h>
#include <string.h>

namespace textdoc {

struct Arena {
    U8* base;
    U64 cap;
    U64 used;
};

static U64 align_up(U64 value, U64 align) {
    return (value + align - 1) & ~(align - 1);
}

Arena* arena_create() {
    void* meta = mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (meta == MAP_FAILED) return nullptr;
    U64 cap = 64ull * 1024ull * 1024ull;
    void* mem = mmap(nullptr, cap, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED) {
        munmap(meta, 4096);
        return nullptr;
    }
    Arena* arena = (Arena*)meta;
    arena->base = (U8*)mem;
    arena->cap = cap;
    arena->used = 0;
    return arena;
}

void arena_destroy(Arena* arena) {
    if (!arena) return;
    munmap(arena->base, arena->cap);
    munmap(arena, 4096);
}

void* arena_alloc(Arena* arena, U64 size, U64 align) {
    U64 start = align_up(arena->used, align);
    U64 end = start + size;
    if (end > arena->cap) {
        U64 new_cap = arena->cap;
        while (end > new_cap) new_cap *= 2;
        void* mem = mmap(nullptr, new_cap, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (mem == MAP_FAILED) return nullptr;
        memcpy(mem, arena->base, arena->used);
        munmap(arena->base, arena->cap);
        arena->base = (U8*)mem;
        arena->cap = new_cap;
    }
    arena->used = end;
    return arena->base + start;
}

void arena_reset(Arena* arena) {
    arena->used = 0;
}

U64 arena_used(Arena* arena) {
    return arena->used;
}

}
