#pragma once

#include "pe/types.hpp"

namespace pe {

struct EcsArena {
    U8* ptr;
    Size cap;
    Size used;
    I32 fd;
};

constexpr Size ecs_arena_min() noexcept { return 4096; }

Void ecs_assert(Bool ok) noexcept;
Status ecs_arena_create(EcsArena* arena, Size bytes) noexcept;
Void ecs_arena_destroy(EcsArena* arena) noexcept;
Status ecs_arena_resize(EcsArena* arena, Size bytes) noexcept;
U32 ecs_arena_alloc(EcsArena* arena, Size bytes, Size align) noexcept;
Void* ecs_arena_at(EcsArena* arena, U32 off) noexcept;
const Void* ecs_arena_at(const EcsArena* arena, U32 off) noexcept;
Size ecs_arena_align(Size value, Size align) noexcept;

} // namespace pe
