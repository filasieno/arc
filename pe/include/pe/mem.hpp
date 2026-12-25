#pragma once

#include "pe/types.hpp"

namespace pe {

struct Chunk {
    U8* ptr;
    Size cap;
    Size used;
    Chunk* next;
};

struct Arena {
    Chunk* head;
    Chunk* current;
};

struct Table {
    Arena* arena;
    U8** pages;
    U32 page_count;
    U32 page_cap;
    U32 elem_size;
    U32 page_elems;
    U32 count;
};

Status arena_create(Arena* arena, Size chunk_bytes) noexcept;
Void arena_destroy(Arena* arena) noexcept;
Void* arena_alloc(Arena* arena, Size bytes, Size align) noexcept;
Char* arena_dup(Arena* arena, const Char* src, U32 len) noexcept;

Status table_init(Table* table, Arena* arena, U32 elem_size, U32 page_elems) noexcept;
Void* table_at(Table* table, U32 index) noexcept;
Status table_push(Table* table, const Void* elem) noexcept;
Status table_resize(Table* table, U32 count) noexcept;

U32 align_up_u32(U32 value, U32 align) noexcept;
Size align_up_size(Size value, Size align) noexcept;
U32 cstr_len(const Char* s) noexcept;
Bool cstr_eq(const Char* a, const Char* b) noexcept;
Bool mem_eq(const Char* a, U32 an, const Char* b, U32 bn) noexcept;
Void mem_copy(Void* dst, const Void* src, Size n) noexcept;
Void mem_set(Void* dst, U8 v, Size n) noexcept;

} // namespace pe
