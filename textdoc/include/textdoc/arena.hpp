#pragma once

#include "textdoc/types.hpp"

namespace textdoc {

struct Arena;

Arena* arena_create();
void arena_destroy(Arena* arena);
void* arena_alloc(Arena* arena, U64 size, U64 align);
void arena_reset(Arena* arena);
U64 arena_used(Arena* arena);

}