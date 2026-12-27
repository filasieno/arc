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
U32 ecs_test_fail_map = 0;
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
    I32 fd = static_cast<I32>(syscall(SYS_memfd_create, "pe-ecs", MFD_CLOEXEC));
    return fd;
#else
    return -1;
#endif
}

static Void* ecs_arena_map(I32 fd, Size bytes) noexcept {
    if (fd < 0) return MAP_FAILED;
    if (ftruncate(fd, static_cast<off_t>(bytes)) != 0) return MAP_FAILED;
    return mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
}

Bool ecs_arena_commit(Void* ptr, Size off, Size bytes) noexcept {
    if (bytes == 0) return true;
    if (ptr == nullptr) return false;
    return madvise(static_cast<U8*>(ptr) + off, bytes, MADV_POPULATE_WRITE) == 0;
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
    if (fd < 0) return Status::Full;
    Void* ptr = MAP_FAILED;
#if defined(PE_DEBUG)
    Bool skip_map = false;
    if (ecs_test_fail_map != 0) {
        ecs_test_fail_map -= 1;
        skip_map = ecs_test_fail_map == 0;
    }
    if (!skip_map) ptr = ecs_arena_map(fd, bytes);
#else
    ptr = ecs_arena_map(fd, bytes);
#endif
    if (ptr == MAP_FAILED || !ecs_arena_commit(ptr, 0, bytes)) {
        if (ptr != MAP_FAILED) munmap(ptr, bytes);
        close(fd);
        return Status::Full;
    }
    arena->ptr = static_cast<U8*>(ptr);
    arena->cap = bytes;
    arena->used = 0;
    arena->fd = fd;
    arena->stats = EcsStats{};
    return Status::Ok;
}

Bool ecs_arena_probe(Size bytes) noexcept {
    EcsArena arena{};
    if (ecs_arena_create(&arena, bytes) != Status::Ok) return false;
    ecs_arena_destroy(&arena);
    return true;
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
    if (arena->fd < 0) return Status::Full;
    Size old = arena->cap;
    if (ftruncate(arena->fd, static_cast<off_t>(bytes)) != 0) return Status::Full;
    Void* next = ecs_arena_mremap(arena->ptr, old, bytes);
    if (next == MAP_FAILED) {
        next = ecs_arena_remap_map(arena->fd, bytes);
        if (next != MAP_FAILED) {
            munmap(arena->ptr, old);
        } else {
            (void)ftruncate(arena->fd, static_cast<off_t>(old));
            return Status::Full;
        }
    }
    if (bytes > old && !ecs_arena_commit(next, old, bytes - old)) {
        Void* back = ecs_arena_mremap(next, bytes, old);
        if (back == MAP_FAILED) {
            back = ecs_arena_remap_map(arena->fd, old);
            if (back != MAP_FAILED) munmap(next, bytes);
        }
        (void)ftruncate(arena->fd, static_cast<off_t>(old));
        if (back != MAP_FAILED) {
            arena->ptr = static_cast<U8*>(back);
            arena->cap = old;
        } else {
            arena->ptr = static_cast<U8*>(next);
            arena->cap = bytes;
        }
        return Status::Full;
    }
    arena->ptr = static_cast<U8*>(next);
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
