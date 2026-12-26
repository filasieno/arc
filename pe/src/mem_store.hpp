#pragma once
#include "pe/mem.hpp"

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

} // namespace pe
