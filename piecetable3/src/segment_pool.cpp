#include "segment_pool.hpp"
#include "segment_pool_store.hpp"
#include "segment_record.hpp"
#include "segment_record_store.hpp"
#include "text_rec_store.hpp"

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

static U32 read_word(const U8* p) {
    return (U32)p[0] | ((U32)p[1] << 8) | ((U32)p[2] << 16) | ((U32)p[3] << 24);
}

static void write_word(U8* p, U8 kind, U32 payload) {
    U32 w = (U32)kind | ((payload & kSelfIdMask) << 8);
    p[0] = (U8)w;
    p[1] = (U8)(w >> 8);
    p[2] = (U8)(w >> 16);
    p[3] = (U8)(w >> 24);
}

static U32 free_payload(U32 rec_bytes, bool wild) {
    U32 payload = rec_bytes & kFreeSizeMask;
    if (wild) payload |= (kRecordWildBit >> 8);
    return payload;
}

static U32 rec_bytes_at(const U8* rec) {
    return segment_header_bytes(rec);
}

static void write_sized(U8* rec, U8 kind, U32 rec_bytes) {
    U32 payload = kind == SegmentRecordFree ? free_payload(rec_bytes, false) : rec_bytes;
    write_word(rec, kind, payload);
    write_word(rec + rec_bytes - kRecordFooterBytes, kind, payload);
}

static void write_wild_at(SegmentHeader* h, U8* seg, U32 rec_off, U32 rec_bytes) {
    write_word(seg + rec_off, SegmentRecordFree, free_payload(rec_bytes, true));
    h->wild_body = rec_off + kRecordHeaderBytes;
    h->used = kSegmentBytes;
}

static void seg_write_used(SegmentHeader* h, U8* seg, U32 id) {
    pe::mem_set(h, 0, sizeof(SegmentHeader));
    h->segment = id;
    h->state = 1;
    h->used = kSegmentBytes;
    h->sweep_off = kSegmentHeaderBytes;
    write_wild_at(h, seg, kSegmentHeaderBytes, kSegmentPayloadBytes);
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

static SegmentPool* pool_of(TextDocumentSystem* sys) {
    if (sys == nullptr) return nullptr;
    return sys->segs;
}

static U8* seg_bytes(SegmentPool* pool, U32 id) {
    if (pool == nullptr || id == 0 || id > pool->seg_count) return nullptr;
    return pool->arena.ptr + (U64)(id - 1u) * kSegmentBytes;
}

bool segment_store_init(TextDocumentSystem* sys) {
    if (sys == nullptr || sys->segs != nullptr) return false;
    void* raw = mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (raw == MAP_FAILED) return false;
    SegmentPool* pool = (SegmentPool*)raw;
    pe::mem_set(pool, 0, sizeof(SegmentPool));
    if (pe::ecs_arena_create(&pool->arena, kSegmentExtent) != pe::Status::Ok) {
        munmap(raw, 4096);
        return false;
    }
    pool->arena.used = pool->arena.cap;
    pool->seg_count = 1;
    pool->used_count = 1;
    pool->current = 1;
    pool->used_head = 1;
    U8* seg = pool->arena.ptr;
    seg_write_used(seg_header(pool, 0), seg, 1);
    sys->segs = pool;
    return true;
}

void segment_store_fini(TextDocumentSystem* sys) {
    if (sys == nullptr || sys->segs == nullptr) return;
    SegmentPool* pool = sys->segs;
    pe::ecs_arena_destroy(&pool->arena);
    munmap(pool, 4096);
    sys->segs = nullptr;
}

U32 segment_count(TextDocumentSystem* sys) {
    SegmentPool* pool = pool_of(sys);
    return pool == nullptr ? 0 : pool->seg_count;
}

U32 segment_free_count(TextDocumentSystem* sys) {
    SegmentPool* pool = pool_of(sys);
    return pool == nullptr ? 0 : pool->free_count;
}

U32 segment_used_count(TextDocumentSystem* sys) {
    SegmentPool* pool = pool_of(sys);
    return pool == nullptr ? 0 : pool->used_count;
}

SegmentId segment_current(TextDocumentSystem* sys) {
    SegmentId id{};
    SegmentPool* pool = pool_of(sys);
    id.v = pool == nullptr ? 0 : pool->current;
    return id;
}

U8* segment_at(TextDocumentSystem* sys, SegmentId seg, U32 off) {
    SegmentPool* pool = pool_of(sys);
    if (pool == nullptr || seg.v == 0 || seg.v > pool->seg_count) return nullptr;
    if (off >= kSegmentBytes) return nullptr;
    return pool->arena.ptr + (U64)(seg.v - 1u) * kSegmentBytes + off;
}

SegmentId segment_first(TextDocumentSystem* sys) {
    SegmentId id{};
    SegmentPool* pool = pool_of(sys);
    if (pool == nullptr) return id;
    id.v = pool->used_head;
    return id;
}

SegmentId segment_next(TextDocumentSystem* sys, SegmentId seg) {
    SegmentId none{};
    SegmentPool* pool = pool_of(sys);
    if (pool == nullptr || seg.v == 0 || seg.v > pool->seg_count) return none;
    SegmentHeader* h = seg_header(pool, seg.v - 1u);
    if (h->state != 1) return none;
    none.v = h->next;
    return none;
}

U8* segment_record_first(TextDocumentSystem* sys, SegmentId seg) {
    U8* raw = segment_at(sys, seg, kSegmentHeaderBytes);
    if (raw == nullptr) return nullptr;
    return raw + kRecordHeaderBytes;
}

U32 segment_record_end(TextDocumentSystem* sys, SegmentId seg, U32 rec_off) {
    U8* raw = segment_at(sys, seg, 0);
    if (raw == nullptr || rec_off < kSegmentHeaderBytes) return kSegmentBytes;
    U32 off = kSegmentHeaderBytes;
    while (off + kMinWildBytes <= kSegmentBytes) {
        U32 bytes = rec_bytes_at(raw + off);
        U32 min_bytes = segment_header_is_wild(raw + off) ? kMinWildBytes : kMinRecordBytes;
        if (bytes < min_bytes || off + bytes > kSegmentBytes) return kSegmentBytes;
        if (rec_off < off + bytes) return off + bytes;
        if (segment_header_is_wild(raw + off)) return kSegmentBytes;
        off += bytes;
    }
    return kSegmentBytes;
}

U8* segment_record_next(TextDocumentSystem* sys, SegmentId seg, U8* body) {
    if (body == nullptr) return nullptr;
    U8* rec = body - kRecordHeaderBytes;
    U32 bytes = rec_bytes_at(rec);
    U32 min_bytes = segment_header_is_wild(rec) ? kMinWildBytes : kMinRecordBytes;
    if (bytes < min_bytes) return nullptr;
    U8* next = rec + bytes;
    U8* base = segment_at(sys, seg, 0);
    if (base == nullptr) return nullptr;
    if (next < base + kSegmentHeaderBytes || next + kRecordHeaderBytes > base + kSegmentBytes) return nullptr;
    if (segment_header_is_wild(rec)) return nullptr;
    return next + kRecordHeaderBytes;
}

static bool take_free_or_grow(SegmentPool* pool, U32* id) {
    if (pool->free_head != 0) {
        U32 got = pool->free_head;
        SegmentHeader* h = seg_header(pool, got - 1u);
        pool->free_head = h->next;
        pool->free_count -= 1u;
        U8* seg = seg_bytes(pool, got);
        seg_write_used(h, seg, got);
        h->next = pool->used_head;
        if (pool->used_head != 0) seg_header(pool, pool->used_head - 1u)->prev = got;
        pool->used_head = got;
        pool->used_count += 1u;
        *id = got;
        return true;
    }
    if (!seg_grow(pool)) return false;
    U32 got = pool->seg_count;
    U8* seg = seg_bytes(pool, got);
    seg_write_used(seg_header(pool, got - 1u), seg, got);
    SegmentHeader* h = seg_header(pool, got - 1u);
    h->next = pool->used_head;
    if (pool->used_head != 0) seg_header(pool, pool->used_head - 1u)->prev = got;
    pool->used_head = got;
    pool->used_count += 1u;
    *id = got;
    return true;
}

static bool find_free_fit(SegmentPool* pool, U32 rec_bytes, U32 avoid, U32* seg_id, U32* rec_off, U32* have) {
    U32 id = pool->used_head;
    while (id != 0) {
        if (id == avoid) {
            id = seg_header(pool, id - 1u)->next;
            continue;
        }
        U8* seg = seg_bytes(pool, id);
        U32 off = kSegmentHeaderBytes;
        while (off + kMinWildBytes <= kSegmentBytes) {
            U8* rec = seg + off;
            U8 kind = (U8)segment_header_kind(rec);
            U32 bytes = rec_bytes_at(rec);
            U32 min_bytes = segment_header_is_wild(rec) ? kMinWildBytes : kMinRecordBytes;
            if (bytes < min_bytes || off + bytes > kSegmentBytes) break;
            if (kind == SegmentRecordFree && !segment_header_is_wild(rec) && bytes >= rec_bytes) {
                U32 rest = bytes - rec_bytes;
                if (rest == 0 || rest >= kMinRecordBytes) {
                    *seg_id = id;
                    *rec_off = off;
                    *have = bytes;
                    return true;
                }
            }
            if (segment_header_is_wild(rec)) break;
            off += bytes;
        }
        id = seg_header(pool, id - 1u)->next;
    }
    return false;
}

static bool carve_wild(SegmentPool* pool, U32 rec_bytes, SegmentId* seg, U32* body_off) {
    if (pool->current == 0) return false;
    SegmentHeader* h = seg_header(pool, pool->current - 1u);
    U8* raw = seg_bytes(pool, pool->current);
    if (h == nullptr || raw == nullptr) return false;
    if (h->wild_body < kSegmentHeaderBytes + kRecordHeaderBytes) return false;
    U32 wild_off = h->wild_body - kRecordHeaderBytes;
    U32 wild_bytes = rec_bytes_at(raw + wild_off);
    if (wild_bytes < rec_bytes + kMinWildBytes) return false;
    U32 rest = wild_bytes - rec_bytes;
    write_sized(raw + wild_off, SegmentRecordFree, rec_bytes);
    write_wild_at(h, raw, wild_off + rec_bytes, rest);
    seg->v = pool->current;
    *body_off = wild_off + kRecordHeaderBytes;
    h->node_count += 1u;
    return true;
}

static bool carve_free_fit(SegmentPool* pool, U32 rec_bytes, U32 avoid, SegmentId* seg, U32* body_off) {
    U32 fit_seg = 0;
    U32 fit_off = 0;
    U32 fit_have = 0;
    if (!find_free_fit(pool, rec_bytes, avoid, &fit_seg, &fit_off, &fit_have)) return false;
    U8* raw = seg_bytes(pool, fit_seg);
    U32 rest = fit_have - rec_bytes;
    write_sized(raw + fit_off, SegmentRecordFree, rec_bytes);
    if (rest >= kMinRecordBytes) write_sized(raw + fit_off + rec_bytes, SegmentRecordFree, rest);
    seg->v = fit_seg;
    *body_off = fit_off + kRecordHeaderBytes;
    return true;
}

static bool alloc_record_avoid(SegmentPool* pool, U32 rec_bytes, U32 avoid, SegmentId* seg, U32* body_off) {
    if (pool == nullptr || seg == nullptr || body_off == nullptr) return false;
    if (rec_bytes < kMinRecordBytes || (rec_bytes & 3u) != 0) return false;
    if (rec_bytes + kMinWildBytes > kSegmentPayloadBytes) return false;
    if (pool->current != 0 && pool->current != avoid && carve_wild(pool, rec_bytes, seg, body_off)) return true;
    if (carve_free_fit(pool, rec_bytes, avoid, seg, body_off)) return true;
    U32 guard = 0;
    while (guard < pool->seg_count + 2u) {
        guard += 1u;
        if (pool->current == 0) return false;
        if (pool->current == avoid) {
            U32 next = 0;
            if (!take_free_or_grow(pool, &next)) return false;
            pool->current = next;
            continue;
        }
        if (carve_wild(pool, rec_bytes, seg, body_off)) return true;
        U32 next = 0;
        if (!take_free_or_grow(pool, &next)) return false;
        pool->current = next;
    }
    return false;
}

bool segment_alloc_record(TextDocumentSystem* sys, U32 rec_bytes, SegmentId* seg, U32* body_off) {
    return alloc_record_avoid(pool_of(sys), rec_bytes, 0, seg, body_off);
}

bool segment_alloc_record_except(TextDocumentSystem* sys, U32 rec_bytes, SegmentId avoid, SegmentId* seg, U32* body_off) {
    return alloc_record_avoid(pool_of(sys), rec_bytes, avoid.v, seg, body_off);
}

static U8* prev_record(U8* seg, U32 rec_off, U32* prev_off, U32* prev_bytes) {
    if (rec_off <= kSegmentHeaderBytes) return nullptr;
    U32 foot = read_word(seg + rec_off - kRecordFooterBytes);
    U8 kind = (U8)(foot & 0xffu);
    U32 bytes = 0;
    if (kind == SegmentRecordFree && (foot & kRecordWildBit) == 0) bytes = (foot >> 8) & kFreeSizeMask;
    else {
        U32 body = segment_record_body_bytes((SegmentRecord)kind);
        if (body == 0) return nullptr;
        bytes = body + kRecordOverhead;
    }
    if (bytes < kMinRecordBytes || bytes > rec_off - kSegmentHeaderBytes) return nullptr;
    *prev_off = rec_off - bytes;
    *prev_bytes = bytes;
    return seg + *prev_off;
}

bool segment_release_record(TextDocumentSystem* sys, SegmentId seg, U32 body_off) {
    SegmentPool* pool = pool_of(sys);
    if (pool == nullptr || body_off < kSegmentHeaderBytes + kRecordHeaderBytes) return false;
    U8* raw = seg_bytes(pool, seg.v);
    if (raw == nullptr) return false;
    SegmentHeader* h = seg_header(pool, seg.v - 1u);
    if (h->state != 1) return false;
    U32 rec_off = body_off - kRecordHeaderBytes;
    U32 bytes = rec_bytes_at(raw + rec_off);
    if (bytes < kMinRecordBytes || rec_off + bytes > kSegmentBytes) return false;
    U8 kind = (U8)segment_header_kind(raw + rec_off);
    if (segment_header_is_wild(raw + rec_off) || kind == SegmentRecordNone) return false;
    if (kind != SegmentRecordFree) write_sized(raw + rec_off, SegmentRecordFree, bytes);
    U32 prev_off = 0;
    U32 prev_bytes = 0;
    U8* prev = prev_record(raw, rec_off, &prev_off, &prev_bytes);
    if (prev != nullptr && segment_header_kind(prev) == SegmentRecordFree && !segment_header_is_wild(prev)) {
        rec_off = prev_off;
        bytes += prev_bytes;
        write_sized(raw + rec_off, SegmentRecordFree, bytes);
    }
    U32 next_off = rec_off + bytes;
    if (next_off + kMinWildBytes <= kSegmentBytes) {
        U8 next_kind = (U8)segment_header_kind(raw + next_off);
        U32 next_bytes = rec_bytes_at(raw + next_off);
        if (next_kind == SegmentRecordFree && !segment_header_is_wild(raw + next_off) && next_bytes >= kMinRecordBytes) {
            bytes += next_bytes;
            write_sized(raw + rec_off, SegmentRecordFree, bytes);
            next_off = rec_off + bytes;
        }
        if (next_off + kMinWildBytes <= kSegmentBytes) {
            next_kind = (U8)segment_header_kind(raw + rec_off + bytes);
            next_bytes = rec_bytes_at(raw + rec_off + bytes);
        } else {
            next_kind = SegmentRecordNone;
            next_bytes = 0;
        }
        if (segment_header_is_wild(raw + rec_off + bytes) && next_bytes >= kMinWildBytes) {
            bytes += next_bytes;
            write_wild_at(h, raw, rec_off, bytes);
        }
    }
    if (h->node_count > 0) h->node_count -= 1u;
    return true;
}

bool segment_free(TextDocumentSystem* sys, SegmentId seg) {
    SegmentPool* pool = pool_of(sys);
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

bool segment_check(TextDocumentSystem* sys, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    SegmentPool* pool = pool_of(sys);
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
        U8* seg = seg_bytes(pool, id);
        U32 off = kSegmentHeaderBytes;
        U32 wilds = 0;
        while (off + kMinWildBytes <= kSegmentBytes) {
            U8* rec = seg + off;
            U32 hw = read_word(rec);
            U8 kind = (U8)segment_header_kind(rec);
            U32 bytes = rec_bytes_at(rec);
            U32 min_bytes = segment_header_is_wild(rec) ? kMinWildBytes : kMinRecordBytes;
            if (bytes < min_bytes || (bytes & 3u) != 0 || off + bytes > kSegmentBytes) {
                err_set(err, err_cap, "record span");
                return false;
            }
            if (!segment_header_is_wild(rec)) {
                U32 fw = read_word(rec + bytes - kRecordFooterBytes);
                if (hw != fw) {
                    err_set(err, err_cap, "header footer");
                    return false;
                }
            }
            if (segment_header_is_wild(rec)) {
                wilds += 1u;
                if (bytes == 0) {
                    err_set(err, err_cap, "wild size");
                    return false;
                }
                if (off + bytes != kSegmentBytes) {
                    err_set(err, err_cap, "wild last");
                    return false;
                }
                if (h->wild_body != off + kRecordHeaderBytes) {
                    err_set(err, err_cap, "wild body");
                    return false;
                }
                off += bytes;
                break;
            }
            if (kind == SegmentRecordNone || kind > SegmentRecordLineRopeInner3) {
                err_set(err, err_cap, "record kind");
                return false;
            }
            if (segment_record_is_live((SegmentRecord)kind)) {
                U8* body = rec + kRecordHeaderBytes;
                if (segment_node_version(body) == 0) {
                    err_set(err, err_cap, "node version");
                    return false;
                }
            }
            off += bytes;
        }
        if (wilds != 1u || off != kSegmentBytes) {
            err_set(err, err_cap, "wild missing");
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
    return true;
}

}
