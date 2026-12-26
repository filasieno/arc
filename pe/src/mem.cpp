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

Arena* arena_open(Size chunk_bytes) noexcept {
    Size page = page_bytes();
    Size cap = align_up_size(sizeof(Arena), page);
    void* p = mmap(nullptr, cap, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) return nullptr;
    Arena* arena = static_cast<Arena*>(p);
    mem_set(arena, 0, sizeof(Arena));
    if (arena_create(arena, chunk_bytes) != Status::Ok) {
        munmap(p, cap);
        return nullptr;
    }
    return arena;
}

Void arena_close(Arena* arena) noexcept {
    if (arena == nullptr) return;
    arena_destroy(arena);
    Size page = page_bytes();
    Size cap = align_up_size(sizeof(Arena), page);
    munmap(arena, cap);
}

Status arena_create(Arena* arena, Size chunk_bytes) noexcept {
    if (arena == nullptr) return Status::BadArg;
    if (chunk_bytes < 4096) chunk_bytes = 4096;
    Chunk* chunk = chunk_create(chunk_bytes);
    if (chunk == nullptr) return Status::Full;
    arena->head = chunk;
    arena->current = chunk;
    return Status::Ok;
}

Void arena_destroy(Arena* arena) noexcept {
    if (arena == nullptr) return;
    Chunk* chunk = arena->head;
    while (chunk != nullptr) {
        Chunk* next = chunk->next;
        munmap(chunk->ptr, chunk->cap);
        chunk = next;
    }
    arena->head = nullptr;
    arena->current = nullptr;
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

Table* table_alloc(Arena* arena) noexcept {
    if (arena == nullptr) return nullptr;
    Table* table = static_cast<Table*>(arena_alloc(arena, sizeof(Table), alignof(Table)));
    if (table == nullptr) return nullptr;
    mem_set(table, 0, sizeof(Table));
    return table;
}

Status table_init(Table* table, Arena* arena, U32 elem_size, U32 page_elems) noexcept {
    if (table == nullptr || arena == nullptr || elem_size == 0 || page_elems == 0) return Status::BadArg;
    table->arena = arena;
    table->pages = nullptr;
    table->page_count = 0;
    table->page_cap = 0;
    table->elem_size = elem_size;
    table->page_elems = page_elems;
    table->count = 0;
    return Status::Ok;
}

static Status table_grow_pages(Table* table) noexcept {
    U32 new_cap = table->page_cap == 0 ? 4u : table->page_cap * 2u;
    U8** pages = static_cast<U8**>(arena_alloc(table->arena, sizeof(U8*) * new_cap, alignof(U8*)));
    if (pages == nullptr) return Status::Full;
    for (U32 i = 0; i < table->page_count; ++i) pages[i] = table->pages[i];
    table->pages = pages;
    table->page_cap = new_cap;
    return Status::Ok;
}

static Status table_add_page(Table* table) noexcept {
    if (table->page_count == table->page_cap) {
        Status st = table_grow_pages(table);
        if (st != Status::Ok) return st;
    }
    Size bytes = static_cast<Size>(table->elem_size) * table->page_elems;
    U8* page = static_cast<U8*>(arena_alloc(table->arena, bytes, 16));
    if (page == nullptr) return Status::Full;
    mem_set(page, 0, bytes);
    table->pages[table->page_count++] = page;
    return Status::Ok;
}

static Void* table_slot(Table* table, U32 index) noexcept {
    U32 page = index / table->page_elems;
    U32 slot = index % table->page_elems;
    return table->pages[page] + static_cast<Size>(slot) * table->elem_size;
}

Void* table_at(Table* table, U32 index) noexcept {
    if (table == nullptr || index >= table->count) return nullptr;
    return table_slot(table, index);
}

Status table_push(Table* table, const Void* elem) noexcept {
    U32 page = table->count / table->page_elems;
    if (page == table->page_count) {
        Status st = table_add_page(table);
        if (st != Status::Ok) return st;
    }
    Void* dst = table_slot(table, table->count);
    if (elem != nullptr) mem_copy(dst, elem, table->elem_size);
    else mem_set(dst, 0, table->elem_size);
    table->count += 1;
    return Status::Ok;
}

Status table_resize(Table* table, U32 count) noexcept {
    while (table->count < count) {
        Status st = table_push(table, nullptr);
        if (st != Status::Ok) return st;
    }
    table->count = count;
    return Status::Ok;
}

} // namespace pe
