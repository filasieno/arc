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

} // namespace pe
