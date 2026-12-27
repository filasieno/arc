#include "pe/mem.hpp"
#include "mem_store.hpp"

#include <sys/mman.h>
#include <unistd.h>

namespace pe {

static Size page_bytes() noexcept {
    long n = sysconf(_SC_PAGESIZE);
    if (n <= 0) return 4096;
    return static_cast<Size>(n);
}

U32 align_up_u32(U32 value, U32 align) noexcept {
    U32 mask = align - 1u;
    return (value + mask) & ~mask;
}

Size align_up_size(Size value, Size align) noexcept {
    Size mask = align - 1u;
    return (value + mask) & ~mask;
}

U32 cstr_len(const Char* s) noexcept {
    U32 n = 0;
    if (s == nullptr) return 0;
    while (s[n] != 0) ++n;
    return n;
}

Bool cstr_eq(const Char* a, const Char* b) noexcept {
    if (a == b) return true;
    if (a == nullptr || b == nullptr) return false;
    U32 i = 0;
    while (a[i] != 0 && b[i] != 0) {
        if (a[i] != b[i]) return false;
        ++i;
    }
    return a[i] == b[i];
}

Bool mem_eq(const Char* a, U32 an, const Char* b, U32 bn) noexcept {
    if (an != bn) return false;
    for (U32 i = 0; i < an; ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

Void mem_copy(Void* dst, const Void* src, Size n) noexcept {
    U8* d = static_cast<U8*>(dst);
    const U8* s = static_cast<const U8*>(src);
    for (Size i = 0; i < n; ++i) d[i] = s[i];
}

Void mem_set(Void* dst, U8 v, Size n) noexcept {
    U8* d = static_cast<U8*>(dst);
    for (Size i = 0; i < n; ++i) d[i] = v;
}

static Chunk* chunk_create(Size bytes) noexcept {
    Size page = page_bytes();
    Size cap = align_up_size(bytes + sizeof(Chunk), page);
    void* p = mmap(nullptr, cap, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) return nullptr;
    Chunk* chunk = static_cast<Chunk*>(p);
    chunk->ptr = static_cast<U8*>(p);
    chunk->cap = cap;
    chunk->used = align_up_size(sizeof(Chunk), 16);
    chunk->next = nullptr;
    return chunk;
}

Arena* arena_create(Size chunk_bytes) noexcept {
    if (chunk_bytes < 4096) chunk_bytes = 4096;
    Chunk* chunk = chunk_create(chunk_bytes);
    if (chunk == nullptr) return nullptr;
    Size start = align_up_size(chunk->used, alignof(Arena));
    if (start + sizeof(Arena) > chunk->cap) {
        munmap(chunk->ptr, chunk->cap);
        return nullptr;
    }
    chunk->used = start + sizeof(Arena);
    Arena* arena = reinterpret_cast<Arena*>(chunk->ptr + start);
    arena->head = chunk;
    arena->current = chunk;
    return arena;
}

Void arena_destroy(Arena* arena) noexcept {
    if (arena == nullptr) return;
    Chunk* chunk = arena->head;
    while (chunk != nullptr) {
        Chunk* next = chunk->next;
        munmap(chunk->ptr, chunk->cap);
        chunk = next;
    }
}

Void* arena_alloc(Arena* arena, Size bytes, Size align) noexcept {
    if (arena == nullptr || arena->current == nullptr || bytes == 0) return nullptr;
    if (align < 1) align = 1;
    Chunk* chunk = arena->current;
    Size start = align_up_size(chunk->used, align);
    if (start + bytes <= chunk->cap) {
        chunk->used = start + bytes;
        mem_set(chunk->ptr + start, 0, bytes);
        return chunk->ptr + start;
    }
    Size need = bytes + align + sizeof(Chunk) + 64;
    Size grow = chunk->cap * 2;
    if (grow < need) grow = need;
    Chunk* fresh = chunk_create(grow);
    if (fresh == nullptr) return nullptr;
    chunk->next = fresh;
    arena->current = fresh;
    start = align_up_size(fresh->used, align);
    if (start + bytes > fresh->cap) return nullptr;
    fresh->used = start + bytes;
    mem_set(fresh->ptr + start, 0, bytes);
    return fresh->ptr + start;
}

Char* arena_dup(Arena* arena, const Char* src, U32 len) noexcept {
    Char* out = static_cast<Char*>(arena_alloc(arena, static_cast<Size>(len) + 1u, 1));
    if (out == nullptr) return nullptr;
    for (U32 i = 0; i < len; ++i) out[i] = src[i];
    out[len] = 0;
    return out;
}

} // namespace pe
