#include "ecs/arena.hpp"
#include "pe/mem.hpp"

#include <sys/mman.h>
#include <unistd.h>

#if defined(__linux__)
#include <linux/memfd.h>
#include <sys/syscall.h>
#endif

namespace pe {

#if defined(PE_DEBUG)
U32 ecs_test_fail_alloc = id_none();
Bool ecs_test_force_anon = false;
Bool ecs_test_fail_map = false;
Bool ecs_test_fail_mremap = false;
Bool ecs_test_fail_remap_map = false;
#endif

static Bool ecs_test_should_fail() noexcept {
#if defined(PE_DEBUG)
    if (ecs_test_fail_alloc == id_none()) return false;
    if (ecs_test_fail_alloc == 0) return true;
    ecs_test_fail_alloc -= 1;
    return false;
#else
    return false;
#endif
}

Void ecs_assert(Bool ok) noexcept {
#if defined(PE_DEBUG)
    if (!ok) __builtin_trap();
#else
    (void)ok;
#endif
}

Size ecs_arena_align(Size value, Size align) noexcept {
    if (align < 1) align = 1;
    Size mask = align - 1u;
    return (value + mask) & ~mask;
}

static Size ecs_arena_round(Size bytes) noexcept {
    Size min = ecs_arena_min();
    if (bytes < min) bytes = min;
    return ecs_arena_align(bytes, min);
}

static I32 ecs_arena_memfd() noexcept {
#if defined(__linux__)
    I32 fd = static_cast<I32>(syscall(SYS_memfd_create, "pe-ecs", 0));
    return fd;
#else
    return -1;
#endif
}

static Void* ecs_arena_map(I32 fd, Size bytes) noexcept {
    if (fd >= 0) {
        if (ftruncate(fd, static_cast<off_t>(bytes)) != 0) return MAP_FAILED;
        return mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    }
    return mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
}

static Void* ecs_arena_mremap(Void* ptr, Size old_bytes, Size bytes) noexcept {
#if defined(PE_DEBUG)
    if (ecs_test_fail_mremap) return MAP_FAILED;
#endif
    return mremap(ptr, old_bytes, bytes, MREMAP_MAYMOVE);
}

static Void* ecs_arena_remap_map(I32 fd, Size bytes) noexcept {
#if defined(PE_DEBUG)
    if (ecs_test_fail_remap_map) return MAP_FAILED;
#endif
    return ecs_arena_map(fd, bytes);
}

Status ecs_arena_create(EcsArena* arena, Size bytes) noexcept {
    if (arena == nullptr) return Status::BadArg;
    bytes = ecs_arena_round(bytes);
    I32 fd = ecs_arena_memfd();
#if defined(PE_DEBUG)
    if (ecs_test_force_anon) {
        if (fd >= 0) close(fd);
        fd = -1;
    }
#endif
    Void* ptr = MAP_FAILED;
#if defined(PE_DEBUG)
    if (!ecs_test_fail_map) ptr = ecs_arena_map(fd, bytes);
#else
    ptr = ecs_arena_map(fd, bytes);
#endif
    if (ptr == MAP_FAILED) {
        if (fd >= 0) close(fd);
        fd = -1;
#if defined(PE_DEBUG)
        if (!ecs_test_fail_map) ptr = ecs_arena_map(fd, bytes);
#else
        ptr = ecs_arena_map(fd, bytes);
#endif
    }
    if (ptr == MAP_FAILED) return Status::Full;
    arena->ptr = static_cast<U8*>(ptr);
    arena->cap = bytes;
    arena->used = 0;
    arena->fd = fd;
    arena->stats = EcsStats{};
    mem_set(arena->ptr, 0, bytes);
    return Status::Ok;
}

Void ecs_arena_destroy(EcsArena* arena) noexcept {
    if (arena == nullptr) return;
    if (arena->ptr != nullptr && arena->cap != 0) munmap(arena->ptr, arena->cap);
    if (arena->fd >= 0) close(arena->fd);
    arena->ptr = nullptr;
    arena->cap = 0;
    arena->used = 0;
    arena->fd = -1;
}

Status ecs_arena_resize(EcsArena* arena, Size bytes) noexcept {
    if (arena == nullptr || arena->ptr == nullptr) return Status::BadArg;
    bytes = ecs_arena_round(bytes);
    if (bytes == arena->cap) return Status::Ok;
    if (bytes < arena->used) return Status::BadArg;
    if (ecs_test_should_fail()) return Status::Full;
    Void* next = MAP_FAILED;
    if (arena->fd >= 0) {
        if (ftruncate(arena->fd, static_cast<off_t>(bytes)) != 0) return Status::Full;
        next = ecs_arena_mremap(arena->ptr, arena->cap, bytes);
        if (next == MAP_FAILED) {
            next = ecs_arena_remap_map(arena->fd, bytes);
            if (next != MAP_FAILED) {
                munmap(arena->ptr, arena->cap);
            } else if (bytes < arena->cap) {
                (void)ftruncate(arena->fd, static_cast<off_t>(arena->cap));
            }
        }
    } else {
        next = ecs_arena_mremap(arena->ptr, arena->cap, bytes);
        if (next == MAP_FAILED) {
            next = ecs_arena_remap_map(-1, bytes);
            if (next != MAP_FAILED) {
                Size keep = arena->used < bytes ? arena->used : bytes;
                mem_copy(next, arena->ptr, keep);
                munmap(arena->ptr, arena->cap);
            }
        }
    }
    if (next == MAP_FAILED) return Status::Full;
    arena->ptr = static_cast<U8*>(next);
    if (bytes > arena->cap) mem_set(arena->ptr + arena->cap, 0, bytes - arena->cap);
    arena->cap = bytes;
    return Status::Ok;
}

U32 ecs_arena_alloc(EcsArena* arena, Size bytes, Size align) noexcept {
    if (arena == nullptr || arena->ptr == nullptr || bytes == 0) return id_none();
    if (ecs_test_should_fail()) return id_none();
    Size start = ecs_arena_align(arena->used, align < 1 ? 1 : align);
    Size need = start + bytes;
    if (need > arena->cap) {
        Size grow = arena->cap * 2u;
        if (grow < need) grow = need;
        if (ecs_arena_resize(arena, grow) != Status::Ok) return id_none();
        start = ecs_arena_align(arena->used, align < 1 ? 1 : align);
        need = start + bytes;
        if (need > arena->cap) return id_none();
    }
    if (start > 0xffffffffu) return id_none();
    arena->used = need;
    arena->stats.allocs += 1;
    arena->stats.live += 1;
    arena->stats.used = arena->stats.live;
    mem_set(arena->ptr + start, 0, bytes);
    return static_cast<U32>(start);
}

Void* ecs_arena_at(EcsArena* arena, U32 off) noexcept {
    if (arena == nullptr || arena->ptr == nullptr || off == id_none() || off >= arena->used) return nullptr;
    return arena->ptr + off;
}

const Void* ecs_arena_at(const EcsArena* arena, U32 off) noexcept {
    if (arena == nullptr || arena->ptr == nullptr || off == id_none() || off >= arena->used) return nullptr;
    return arena->ptr + off;
}

Bool ecs_stats_ok(EcsStats stats) noexcept {
    if (stats.live + stats.free != stats.used) return false;
    if (stats.allocs < stats.live) return false;
    if (stats.releases > stats.allocs) return false;
    return true;
}

Bool ecs_arena_stats_ok(const EcsArena* arena) noexcept {
    if (arena == nullptr) return false;
    if (!ecs_stats_ok(arena->stats)) return false;
    if (arena->stats.free != 0) return false;
    if (arena->stats.releases != 0) return false;
    if (arena->ptr != nullptr && arena->stats.live != arena->stats.allocs) return false;
    return true;
}

} // namespace pe
