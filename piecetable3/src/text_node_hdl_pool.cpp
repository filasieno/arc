#include "text_node_hdl_pool.hpp"
#include "text_node_hdl_pool_store.hpp"
#include "segment_pool.hpp"
#include "segment_record.hpp"
#include "segment_record_store.hpp"
#include "text_rec_store.hpp"

#include "pe/mem.hpp"

#include <sys/mman.h>

namespace piecetable3 {

static TextNodeHdlSlot* hdl_slots(TextNodeHdlPool* pool) {
    return (TextNodeHdlSlot*)pool->arena.ptr;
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

static U32 hdl_pack(U32 off, TextNodeColor color, bool free) {
    U32 pack = off & kHdlOffMask;
    pack |= ((U32)color & kHdlColorMask) << kHdlColorShift;
    if (free) pack |= kHdlFreeBit;
    return pack;
}

static bool hdl_grow(TextNodeHdlPool* pool, U32 need_slots) {
    U64 need = (U64)need_slots * kHdlSlotBytes;
    if (need <= pool->arena.cap) return true;
    U64 cap = pool->arena.cap;
    while (cap < need) cap += kHdlExtent;
    if (pe::ecs_arena_resize(&pool->arena, cap) != pe::Status::Ok) return false;
    pool->arena.used = pool->arena.cap;
    return true;
}

static TextNodeHdlSlot* hdl_live_slot(TextNodeHdlPool* pool, TextNodeHdl hdl) {
    if (pool == nullptr || hdl.v == 0 || hdl.v >= pool->slot_count) return nullptr;
    TextNodeHdlSlot* slot = &hdl_slots(pool)[hdl.v];
    if ((slot->pack & kHdlFreeBit) != 0) return nullptr;
    if (slot->gen != hdl.gen) return nullptr;
    return slot;
}

TextNodeHdlPool* text_node_hdl_pool_create() {
    void* raw = mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (raw == MAP_FAILED) return nullptr;
    TextNodeHdlPool* pool = (TextNodeHdlPool*)raw;
    pe::mem_set(pool, 0, sizeof(TextNodeHdlPool));
    if (pe::ecs_arena_create(&pool->arena, kHdlExtent) != pe::Status::Ok) {
        munmap(raw, 4096);
        return nullptr;
    }
    pool->arena.used = pool->arena.cap;
    pool->slot_count = 1;
    hdl_slots(pool)[0].segment = 0;
    hdl_slots(pool)[0].pack = kHdlFreeBit;
    hdl_slots(pool)[0].gen = 0;
    hdl_slots(pool)[0].gc_next = 0;
    hdl_slots(pool)[0].stamp = 0;
    return pool;
}

void text_node_hdl_pool_destroy(TextNodeHdlPool* pool) {
    if (pool == nullptr) return;
    pe::ecs_arena_destroy(&pool->arena);
    munmap(pool, 4096);
}

TextNodeHdl text_node_hdl_none() {
    TextNodeHdl hdl{};
    return hdl;
}

bool text_node_hdl_is_none(TextNodeHdl hdl) {
    return hdl.v == 0;
}

TextNodeHdl text_node_hdl_alloc(TextDocumentSystem* sys, SegmentId seg, U32 off) {
    TextNodeHdl out{};
    if (sys == nullptr || sys->hdls == nullptr || seg.v == 0) return out;
    TextNodeHdlPool* pool = sys->hdls;
    if (off < kSegmentHeaderBytes + 4u || off > kHdlOffMask) return out;
    U32 index = 0;
    if (pool->free_head != 0) {
        index = pool->free_head;
        pool->free_head = hdl_slots(pool)[index].segment;
    } else {
        if (pool->slot_count > kHdlSelfCap) return out;
        if (!hdl_grow(pool, pool->slot_count + 1u)) return out;
        index = pool->slot_count;
        pool->slot_count += 1u;
        hdl_slots(pool)[index].gen = 1;
    }
    if (index > kHdlSelfCap) return out;
    TextNodeHdlSlot* slot = &hdl_slots(pool)[index];
    if (slot->gen == 0) slot->gen = 1;
    slot->segment = seg.v;
    slot->pack = hdl_pack(off, TextNodeWhite, false);
    slot->gc_next = 0;
    slot->stamp = 0;
    pool->live_count += 1u;
    out.v = index;
    out.gen = slot->gen;
    return out;
}

bool text_node_hdl_free(TextNodeHdlPool* pool, TextNodeHdl hdl) {
    TextNodeHdlSlot* slot = hdl_live_slot(pool, hdl);
    if (slot == nullptr) return false;
    slot->gen += 1u;
    slot->segment = pool->free_head;
    slot->pack = kHdlFreeBit;
    slot->gc_next = 0;
    slot->stamp = 0;
    if (slot->gen == 0) {
        slot->pack = kHdlFreeBit;
        pool->live_count -= 1u;
        return true;
    }
    pool->free_head = hdl.v;
    pool->live_count -= 1u;
    return true;
}

bool text_node_hdl_live(TextNodeHdlPool* pool, TextNodeHdl hdl) {
    return hdl_live_slot(pool, hdl) != nullptr;
}

TextNodeHdl text_node_hdl_from_slot(TextNodeHdlPool* pool, U32 slot) {
    TextNodeHdl hdl{};
    if (pool == nullptr || slot == 0 || slot >= pool->slot_count) return hdl;
    TextNodeHdlSlot* rec = &hdl_slots(pool)[slot];
    if ((rec->pack & kHdlFreeBit) != 0) return hdl;
    hdl.v = slot;
    hdl.gen = rec->gen;
    return hdl;
}

SegmentId text_node_hdl_segment(TextNodeHdlPool* pool, TextNodeHdl hdl) {
    SegmentId seg{};
    TextNodeHdlSlot* slot = hdl_live_slot(pool, hdl);
    if (slot != nullptr) seg.v = slot->segment;
    return seg;
}

U32 text_node_hdl_offset(TextNodeHdlPool* pool, TextNodeHdl hdl) {
    TextNodeHdlSlot* slot = hdl_live_slot(pool, hdl);
    if (slot == nullptr) return 0;
    return slot->pack & kHdlOffMask;
}

SegmentRecord text_node_hdl_kind(TextDocumentSystem* sys, TextNodeHdl hdl) {
    if (sys == nullptr || sys->hdls == nullptr) return SegmentRecordNone;
    U8* body = segment_record_body(sys, hdl.v);
    if (body == nullptr || !text_node_hdl_live(sys->hdls, hdl)) return SegmentRecordNone;
    return segment_record_kind(body);
}

U32 text_node_hdl_bytes(TextDocumentSystem* sys, TextNodeHdl hdl) {
    U8* body = segment_record_body(sys, hdl.v);
    if (body == nullptr) return 0;
    return segment_record_bytes(body);
}

TextNodeColor text_node_hdl_color(TextNodeHdlPool* pool, TextNodeHdl hdl) {
    TextNodeHdlSlot* slot = hdl_live_slot(pool, hdl);
    if (slot == nullptr) return TextNodeWhite;
    return (TextNodeColor)((slot->pack >> kHdlColorShift) & kHdlColorMask);
}

bool text_node_hdl_set_color(TextNodeHdlPool* pool, TextNodeHdl hdl, TextNodeColor color) {
    TextNodeHdlSlot* slot = hdl_live_slot(pool, hdl);
    if (slot == nullptr || color > TextNodeBlack) return false;
    slot->pack = (slot->pack & ~(kHdlColorMask << kHdlColorShift)) | (((U32)color & kHdlColorMask) << kHdlColorShift);
    return true;
}

bool text_node_hdl_move(TextNodeHdlPool* pool, TextNodeHdl hdl, SegmentId seg, U32 off) {
    TextNodeHdlSlot* slot = hdl_live_slot(pool, hdl);
    if (slot == nullptr || seg.v == 0 || off < kSegmentHeaderBytes + 4u || off > kHdlOffMask) return false;
    slot->segment = seg.v;
    slot->pack = (slot->pack & ~kHdlOffMask) | (off & kHdlOffMask);
    return true;
}

U32 text_node_hdl_gc_next(TextNodeHdlPool* pool, TextNodeHdl hdl) {
    TextNodeHdlSlot* slot = hdl_live_slot(pool, hdl);
    if (slot == nullptr) return 0;
    return slot->gc_next & 0x00ffffffu;
}

bool text_node_hdl_set_gc_next(TextNodeHdlPool* pool, TextNodeHdl hdl, U32 next) {
    TextNodeHdlSlot* slot = hdl_live_slot(pool, hdl);
    if (slot == nullptr) return false;
    slot->gc_next = next & 0x00ffffffu;
    return true;
}

U32 text_node_hdl_stamp(TextNodeHdlPool* pool, TextNodeHdl hdl) {
    TextNodeHdlSlot* slot = hdl_live_slot(pool, hdl);
    if (slot == nullptr) return 0;
    return slot->stamp;
}

bool text_node_hdl_set_stamp(TextNodeHdlPool* pool, TextNodeHdl hdl, U32 stamp) {
    TextNodeHdlSlot* slot = hdl_live_slot(pool, hdl);
    if (slot == nullptr) return false;
    slot->stamp = stamp;
    return true;
}

U32 text_node_hdl_pool_live_count(TextNodeHdlPool* pool) {
    return pool == nullptr ? 0 : pool->live_count;
}

U32 text_node_hdl_pool_slots(TextNodeHdlPool* pool) {
    return pool == nullptr ? 0 : pool->slot_count;
}

bool text_node_hdl_pool_check(TextDocumentSystem* sys, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    if (sys == nullptr || sys->hdls == nullptr || sys->segs == nullptr) {
        err_set(err, err_cap, "null pool");
        return false;
    }
    TextNodeHdlPool* pool = sys->hdls;
    if (pool->arena.ptr == nullptr) {
        err_set(err, err_cap, "null pool");
        return false;
    }
    if (pool->slot_count == 0 || (pool->arena.cap % kHdlExtent) != 0) {
        err_set(err, err_cap, "extent");
        return false;
    }
    if ((U64)pool->slot_count * kHdlSlotBytes > pool->arena.cap) {
        err_set(err, err_cap, "slot cap");
        return false;
    }
    TextNodeHdlSlot* slots = hdl_slots(pool);
    if ((slots[0].pack & kHdlFreeBit) == 0) {
        err_set(err, err_cap, "slot zero");
        return false;
    }
    U32 free_seen = 0;
    U32 id = pool->free_head;
    while (id != 0) {
        if (id >= pool->slot_count || free_seen > pool->slot_count) {
            err_set(err, err_cap, "free list");
            return false;
        }
        if ((slots[id].pack & kHdlFreeBit) == 0) {
            err_set(err, err_cap, "free bit");
            return false;
        }
        free_seen += 1u;
        id = slots[id].segment;
    }
    U32 live_seen = 0;
    for (U32 i = 1; i < pool->slot_count; i++) {
        if ((slots[i].pack & kHdlFreeBit) != 0) continue;
        U32 off = slots[i].pack & kHdlOffMask;
        SegmentId seg{};
        seg.v = slots[i].segment;
        U8* body = segment_at(sys, seg, off);
        if (body == nullptr || off < kSegmentHeaderBytes + 4u) {
            err_set(err, err_cap, "node span");
            return false;
        }
        if (!segment_record_is_live(segment_record_kind(body)) || segment_record_self(body) != i) {
            err_set(err, err_cap, "node header");
            return false;
        }
        live_seen += 1u;
    }
    if (live_seen != pool->live_count) {
        err_set(err, err_cap, "live count");
        return false;
    }
    return true;
}

}
