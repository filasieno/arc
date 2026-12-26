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

Status arena_create(Arena* arena, Size chunk_bytes) noexcept;
Void arena_destroy(Arena* arena) noexcept;
Void* arena_alloc(Arena* arena, Size bytes, Size align) noexcept;
Char* arena_dup(Arena* arena, const Char* src, U32 len) noexcept;

U32 align_up_u32(U32 value, U32 align) noexcept;
Size align_up_size(Size value, Size align) noexcept;
U32 cstr_len(const Char* s) noexcept;
Bool cstr_eq(const Char* a, const Char* b) noexcept;
Bool mem_eq(const Char* a, U32 an, const Char* b, U32 bn) noexcept;
Void mem_copy(Void* dst, const Void* src, Size n) noexcept;
Void mem_set(Void* dst, U8 v, Size n) noexcept;

} // namespace pe
