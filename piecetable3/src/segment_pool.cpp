#include "piecetable3/segment_pool.hpp"
#include "segment_pool_store.hpp"

#include "pe/mem.hpp"

#include <sys/mman.h>

namespace piecetable3 {

static SegmentHeader* seg_header(SegmentPool* pool, U32 index) {
    return (SegmentHeader*)(pool->arena.ptr + (U64)index * kSegmentBytes);
}

static void err_set(char* err, U32 err_cap, const char* msg) {
    if (err == nullptr || err_cap == 0) return;
    U32 i = 0;
    while (msg[i] != 0 && i + 1u < err_cap) {
        err[i] = msg[i];
        i += 1u;
    }
    err[i] = 0;
}

static void seg_write_used(SegmentHeader* h, U32 id) {
    pe::mem_set(h, 0, sizeof(SegmentHeader));
    h->segment = id;
    h->state = 1;
    h->used = kSegmentHeaderBytes;
    h->sweep_off = kSegmentHeaderBytes;
    h->next = 0;
    h->prev = 0;
}

static void seg_write_free(SegmentHeader* h, U32 id, U32 next) {
    pe::mem_set(h, 0, sizeof(SegmentHeader));
    h->segment = id;
    h->state = 0;
    h->next = next;
}

static bool seg_grow(SegmentPool* pool) {
    U32 next_count = pool->seg_count + 1u;
    U64 bytes = (U64)next_count * kSegmentBytes;
    if (pe::ecs_arena_resize(&pool->arena, bytes) != pe::Status::Ok) return false;
    pool->arena.used = pool->arena.cap;
    pool->seg_count = next_count;
    return true;
}

SegmentPool* segment_pool_create() {
    void* raw = mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (raw == MAP_FAILED) return nullptr;
    SegmentPool* pool = (SegmentPool*)raw;
    pe::mem_set(pool, 0, sizeof(SegmentPool));
    if (pe::ecs_arena_create(&pool->arena, kSegmentExtent) != pe::Status::Ok) {
        munmap(raw, 4096);
        return nullptr;
    }
    pool->arena.used = pool->arena.cap;
    pool->seg_count = 1;
    pool->used_count = 1;
    pool->current = 1;
    pool->offset = kSegmentHeaderBytes;
    pool->used_head = 1;
    seg_write_used(seg_header(pool, 0), 1);
    return pool;
}

void segment_pool_destroy(SegmentPool* pool) {
    if (pool == nullptr) return;
    pe::ecs_arena_destroy(&pool->arena);
    munmap(pool, 4096);
}

U32 segment_pool_count(SegmentPool* pool) {
    return pool == nullptr ? 0 : pool->seg_count;
}

U32 segment_pool_free_count(SegmentPool* pool) {
    return pool == nullptr ? 0 : pool->free_count;
}

U32 segment_pool_used_count(SegmentPool* pool) {
    return pool == nullptr ? 0 : pool->used_count;
}

SegmentId segment_pool_current(SegmentPool* pool) {
    SegmentId id{};
    id.v = pool == nullptr ? 0 : pool->current;
    return id;
}

U32 segment_pool_offset(SegmentPool* pool) {
    return pool == nullptr ? 0 : pool->offset;
}

U8* segment_pool_at(SegmentPool* pool, SegmentId seg, U32 off) {
    if (pool == nullptr || seg.v == 0 || seg.v > pool->seg_count) return nullptr;
    if (off >= kSegmentBytes) return nullptr;
    return pool->arena.ptr + (U64)(seg.v - 1u) * kSegmentBytes + off;
}

static bool seg_take_free_or_grow(SegmentPool* pool, U32* id) {
    if (pool->free_head != 0) {
        U32 got = pool->free_head;
        SegmentHeader* h = seg_header(pool, got - 1u);
        pool->free_head = h->next;
        pool->free_count -= 1u;
        seg_write_used(h, got);
        h->next = pool->used_head;
        if (pool->used_head != 0) seg_header(pool, pool->used_head - 1u)->prev = got;
        pool->used_head = got;
        pool->used_count += 1u;
        *id = got;
        return true;
    }
    if (!seg_grow(pool)) return false;
    U32 got = pool->seg_count;
    seg_write_used(seg_header(pool, got - 1u), got);
    SegmentHeader* h = seg_header(pool, got - 1u);
    h->next = pool->used_head;
    if (pool->used_head != 0) seg_header(pool, pool->used_head - 1u)->prev = got;
    pool->used_head = got;
    pool->used_count += 1u;
    *id = got;
    return true;
}

bool segment_pool_alloc_node(SegmentPool* pool, U32 bytes, SegmentId* seg, U32* off) {
    if (pool == nullptr || seg == nullptr || off == nullptr) return false;
    if (bytes < sizeof(U32) || bytes > kSegmentBytes - kSegmentHeaderBytes) return false;
    if (pool->current == 0) return false;
    if (pool->offset + bytes > kSegmentBytes) {
        U32 next = 0;
        if (!seg_take_free_or_grow(pool, &next)) return false;
        pool->current = next;
        pool->offset = kSegmentHeaderBytes;
    }
    if (pool->offset + bytes > kSegmentBytes) return false;
    SegmentHeader* h = seg_header(pool, pool->current - 1u);
    seg->v = pool->current;
    *off = pool->offset;
    pool->offset += bytes;
    h->used = pool->offset;
    h->node_count += 1u;
    return true;
}

bool segment_pool_release(SegmentPool* pool, SegmentId seg) {
    if (pool == nullptr || seg.v == 0 || seg.v > pool->seg_count) return false;
    if (seg.v == pool->current) return false;
    SegmentHeader* h = seg_header(pool, seg.v - 1u);
    if (h->state != 1) return false;
    if (h->prev != 0) seg_header(pool, h->prev - 1u)->next = h->next;
    else pool->used_head = h->next;
    if (h->next != 0) seg_header(pool, h->next - 1u)->prev = h->prev;
    pool->used_count -= 1u;
    seg_write_free(h, seg.v, pool->free_head);
    pool->free_head = seg.v;
    pool->free_count += 1u;
    return true;
}

bool segment_pool_check(SegmentPool* pool, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    if (pool == nullptr || pool->arena.ptr == nullptr) {
        err_set(err, err_cap, "null pool");
        return false;
    }
    if (pool->arena.cap != (U64)pool->seg_count * kSegmentBytes) {
        err_set(err, err_cap, "extent");
        return false;
    }
    if (pool->current == 0 || pool->current > pool->seg_count) {
        err_set(err, err_cap, "current");
        return false;
    }
    if (pool->offset < kSegmentHeaderBytes || pool->offset > kSegmentBytes) {
        err_set(err, err_cap, "offset");
        return false;
    }
    U32 free_seen = 0;
    U32 id = pool->free_head;
    while (id != 0) {
        if (id > pool->seg_count || free_seen > pool->seg_count) {
            err_set(err, err_cap, "free list");
            return false;
        }
        SegmentHeader* h = seg_header(pool, id - 1u);
        if (h->state != 0 || h->segment != id) {
            err_set(err, err_cap, "free header");
            return false;
        }
        free_seen += 1u;
        id = h->next;
    }
    if (free_seen != pool->free_count) {
        err_set(err, err_cap, "free count");
        return false;
    }
    U32 used_seen = 0;
    id = pool->used_head;
    U32 prev = 0;
    while (id != 0) {
        if (id > pool->seg_count || used_seen > pool->seg_count) {
            err_set(err, err_cap, "used list");
            return false;
        }
        SegmentHeader* h = seg_header(pool, id - 1u);
        if (h->state != 1 || h->segment != id || h->prev != prev) {
            err_set(err, err_cap, "used header");
            return false;
        }
        if (h->used < kSegmentHeaderBytes || h->used > kSegmentBytes) {
            err_set(err, err_cap, "used bytes");
            return false;
        }
        used_seen += 1u;
        prev = id;
        id = h->next;
    }
    if (used_seen != pool->used_count) {
        err_set(err, err_cap, "used count");
        return false;
    }
    if (free_seen + used_seen != pool->seg_count) {
        err_set(err, err_cap, "segment count");
        return false;
    }
    SegmentHeader* cur = seg_header(pool, pool->current - 1u);
    if (cur->state != 1 || cur->used != pool->offset) {
        err_set(err, err_cap, "current header");
        return false;
    }
    return true;
}

}
