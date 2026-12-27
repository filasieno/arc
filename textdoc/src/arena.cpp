#include "textdoc/arena.hpp"

#include <sys/mman.h>
#include <string.h>

namespace textdoc {

struct ArenaBlock {
    U8* base;
    U64 cap;
    U64 used;
    ArenaBlock* next;
};

struct Arena {
    ArenaBlock* current;
    ArenaBlock* blocks;
    U64 used;
    U64 block_cap;
};

static U64 align_up(U64 value, U64 align) {
    return (value + align - 1) & ~(align - 1);
}

static ArenaBlock* arena_block_create(U64 cap) {
    void* meta = mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (meta == MAP_FAILED) return nullptr;
    void* mem = mmap(nullptr, cap, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED) {
        munmap(meta, 4096);
        return nullptr;
    }
    ArenaBlock* block = (ArenaBlock*)meta;
    block->base = (U8*)mem;
    block->cap = cap;
    block->used = 0;
    block->next = nullptr;
    return block;
}

static void arena_block_destroy(ArenaBlock* block) {
    if (!block) return;
    munmap(block->base, block->cap);
    munmap(block, 4096);
}

Arena* arena_create_cap(U64 cap) {
    void* meta = mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (meta == MAP_FAILED) return nullptr;
    Arena* arena = (Arena*)meta;
    if (cap < 4096) cap = 4096;
    ArenaBlock* block = arena_block_create(cap);
    if (!block) {
        munmap(meta, 4096);
        return nullptr;
    }
    arena->current = block;
    arena->blocks = block;
    arena->used = 0;
    arena->block_cap = cap;
    return arena;
}

Arena* arena_create() {
    return arena_create_cap(64ull * 1024ull * 1024ull);
}

void arena_prefault(Arena* arena) {
    if (!arena) return;
    for (ArenaBlock* block = arena->blocks; block; block = block->next) {
        volatile U8* page = block->base;
        for (U64 i = 0; i < block->cap; i += 4096) page[i] = page[i];
        if (block->cap) page[block->cap - 1] = page[block->cap - 1];
    }
}

void arena_destroy(Arena* arena) {
    if (!arena) return;
    ArenaBlock* block = arena->blocks;
    while (block) {
        ArenaBlock* next = block->next;
        arena_block_destroy(block);
        block = next;
    }
    munmap(arena, 4096);
}

void* arena_alloc(Arena* arena, U64 size, U64 align) {
    if (!arena || !arena->current) return nullptr;
    ArenaBlock* block = arena->current;
    U64 start = align_up(block->used, align);
    U64 end = start + size;
    if (end > block->cap) {
        U64 new_cap = arena->block_cap ? arena->block_cap : 64ull * 1024ull * 1024ull;
        U64 need = size + align;
        while (need > new_cap) new_cap *= 2;
        ArenaBlock* next = arena_block_create(new_cap);
        if (!next) return nullptr;
        next->next = arena->blocks;
        arena->blocks = next;
        arena->current = next;
        block = next;
        start = align_up(block->used, align);
        end = start + size;
    }
    block->used = end;
    arena->used += size;
    return block->base + start;
}

void arena_reset(Arena* arena) {
    if (!arena) return;
    for (ArenaBlock* block = arena->blocks; block; block = block->next) block->used = 0;
    arena->current = arena->blocks;
    arena->used = 0;
}

U64 arena_used(Arena* arena) {
    return arena ? arena->used : 0;
}

}
