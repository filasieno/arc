#pragma once

#include "id_none.hpp"
#include "pe/types.hpp"

namespace pe {

struct EcsStats {
    U32 live;
    U32 free;
    U32 used;
    U32 allocs;
    U32 releases;
};

struct EcsArena {
    U8* ptr;
    Size cap;
    Size used;
    I32 fd;
    EcsStats stats;
};

constexpr Size ecs_arena_min() noexcept { return 4096; }

Void ecs_assert(Bool ok) noexcept;
Status ecs_arena_create(EcsArena* arena, Size bytes) noexcept;
Void ecs_arena_destroy(EcsArena* arena) noexcept;
Status ecs_arena_resize(EcsArena* arena, Size bytes) noexcept;
Bool ecs_arena_probe(Size bytes) noexcept;
Bool ecs_arena_commit(Void* ptr, Size off, Size bytes) noexcept;
U32 ecs_arena_alloc(EcsArena* arena, Size bytes, Size align) noexcept;
Void* ecs_arena_at(EcsArena* arena, U32 off) noexcept;
const Void* ecs_arena_at(const EcsArena* arena, U32 off) noexcept;
Size ecs_arena_align(Size value, Size align) noexcept;
Bool ecs_arena_stats_ok(const EcsArena* arena) noexcept;
Bool ecs_stats_ok(EcsStats stats) noexcept;
#if defined(PE_DEBUG)
extern U32 ecs_test_fail_alloc;
extern U32 ecs_test_fail_map;
extern Bool ecs_test_fail_mremap;
extern Bool ecs_test_fail_remap_map;
#endif

} // namespace pe
