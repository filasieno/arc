#include "piece_sumtree/sum_internal.hpp"

#include <string.h>

namespace textdoc {

static constexpr U32 kAllocHeader = 16;
static constexpr U32 kAllocAlign = 32;
static constexpr U32 kAllocMin = 32;
static constexpr U32 kAllocSmallMax = 2048;
static constexpr U32 kAllocBins = 64;
static constexpr U8 kStateFree = 1;
static constexpr U8 kStateUsed = 2;
static constexpr U8 kStateWild = 3;
static constexpr U8 kStateBegin = 4;
static constexpr U8 kStateEnd = 5;
static constexpr U32 kNil = 0xFFFFFFFFu;

struct TextBlock {
    U32 size;
    U32 prev_size;
    U8 state;
    U8 prev_state;
    U8 pad[6];
};

static TextBlock* block_at(Store* store, U32 off) { return (TextBlock*)(store->heap + off); }

static U32 bin_of(U32 size) {
    U32 bin = size / kAllocAlign;
    if (bin == 0) bin = 1;
    bin -= 1;
    if (bin >= kAllocBins) bin = kAllocBins - 1;
    return bin;
}

static U32 align_block(U32 payload) {
    U32 need = kAllocHeader + (payload ? payload : 1);
    U32 aligned = (need + kAllocAlign - 1) & ~(kAllocAlign - 1);
    if (aligned < kAllocMin) aligned = kAllocMin;
    return aligned;
}

static void set_block(Store* store, U32 off, U32 size, U8 state, U32 prev_size, U8 prev_state) {
    TextBlock* b = block_at(store, off);
    b->size = size;
    b->prev_size = prev_size;
    b->state = state;
    b->prev_state = prev_state;
}

static void link_free(Store* store, U32 off) {
    TextBlock* b = block_at(store, off);
    U32 size = b->size;
    if (size > kAllocSmallMax) {
        set_u32(store->heap + off + kAllocHeader, store->large_free_head);
        store->large_free_head = off;
        if (size > store->max_free_block_size) store->max_free_block_size = size;
        return;
    }
    U32 bin = bin_of(size);
    set_u32(store->heap + off + kAllocHeader, store->freelist_head[bin]);
    store->freelist_head[bin] = off;
    store->freelist_count[bin]++;
    store->freelist_mask |= 1ull << bin;
}

static void unlink_large(Store* store, U32 off) {
    U32 prev = kNil;
    U32 cur = store->large_free_head;
    while (cur != kNil) {
        U32 next = get_u32(store->heap + cur + kAllocHeader);
        if (cur == off) {
            if (prev == kNil) store->large_free_head = next;
            else set_u32(store->heap + prev + kAllocHeader, next);
            return;
        }
        prev = cur;
        cur = next;
    }
}

static void unlink_small(Store* store, U32 off) {
    TextBlock* b = block_at(store, off);
    U32 bin = bin_of(b->size);
    U32 prev = kNil;
    U32 cur = store->freelist_head[bin];
    while (cur != kNil) {
        U32 next = get_u32(store->heap + cur + kAllocHeader);
        if (cur == off) {
            if (prev == kNil) store->freelist_head[bin] = next;
            else set_u32(store->heap + prev + kAllocHeader, next);
            if (store->freelist_count[bin] > 0) store->freelist_count[bin]--;
            if (store->freelist_count[bin] == 0) store->freelist_mask &= ~(1ull << bin);
            return;
        }
        prev = cur;
        cur = next;
    }
}

static void unlink_free(Store* store, U32 off) {
    if (block_at(store, off)->size > kAllocSmallMax) unlink_large(store, off);
    else unlink_small(store, off);
}

static void refresh_max_free(Store* store) {
    U32 max = 0;
    for (U32 bin = 0; bin < kAllocBins; bin++) {
        if (store->freelist_count[bin]) {
            U32 size = (bin + 1) * kAllocAlign;
            if (size > max) max = size;
        }
    }
    U32 cur = store->large_free_head;
    while (cur != kNil) {
        U32 size = block_at(store, cur)->size;
        if (size > max) max = size;
        cur = get_u32(store->heap + cur + kAllocHeader);
    }
    TextBlock* wild = block_at(store, store->wild_off);
    if (wild->size > max) max = wild->size;
    store->max_free_block_size = max;
}

static void rebind_all(Store* store) {
    for (U32 i = 0; i < store->buf_count; i++) {
        if (store->bufs[i].placed) heap_bind(store, &store->bufs[i]);
    }
}

static void alloc_init(Store* store, U64 cap) {
    if (cap < 65536) cap = 65536;
    store->heap = (U8*)arena_alloc(store->arena, cap, 32);
    store->heap_cap = cap;
    memset(store->heap, 0, cap);
    U32 begin = 0;
    U32 wild = kAllocAlign;
    U32 end = (U32)cap - kAllocAlign;
    set_block(store, begin, kAllocAlign, kStateBegin, 0, 0);
    set_block(store, wild, end - wild, kStateWild, kAllocAlign, kStateBegin);
    set_block(store, end, kAllocAlign, kStateEnd, end - wild, kStateWild);
    store->wild_off = wild;
    store->end_off = end;
    store->heap_used = cap;
    store->large_free_head = kNil;
    for (U32 i = 0; i < kAllocBins; i++) {
        store->freelist_head[i] = kNil;
        store->freelist_count[i] = 0;
    }
    store->freelist_mask = 0;
    store->free_mem_size = end - wild;
    store->max_free_block_size = end - wild;
    store->alloc_ready = 1;
}

static void alloc_grow(Store* store, U32 need) {
    U64 cap = store->heap_cap ? store->heap_cap * 2 : 65536;
    while (cap < store->heap_cap + need) cap *= 2;
    U8* old = store->heap;
    U64 old_cap = store->heap_cap;
    U32 old_wild = store->wild_off;
    U32 old_wild_size = block_at(store, old_wild)->size;
    store->heap = (U8*)arena_alloc(store->arena, cap, 32);
    store->heap_cap = cap;
    memcpy(store->heap, old, old_cap);
    memset(store->heap + old_cap, 0, cap - old_cap);
    U32 new_end = (U32)cap - kAllocAlign;
    U32 new_wild_size = old_wild_size + (new_end - (U32)old_cap + kAllocAlign);
    set_block(store, old_wild, new_wild_size, kStateWild, block_at(store, old_wild)->prev_size, block_at(store, old_wild)->prev_state);
    set_block(store, new_end, kAllocAlign, kStateEnd, new_wild_size, kStateWild);
    store->end_off = new_end;
    store->free_mem_size += new_wild_size - old_wild_size;
    rebind_all(store);
    refresh_max_free(store);
}

void heap_bind(Store* store, TextBuf* buf) {
    buf->data = (store->heap && buf->placed) ? store->heap + buf->off : nullptr;
}

static U32 split_take(Store* store, U32 off, U32 need) {
    TextBlock* b = block_at(store, off);
    U32 size = b->size;
    U8 prev_state = b->prev_state;
    U32 prev_size = b->prev_size;
    if (size >= need + kAllocMin) {
        U32 rest = size - need;
        set_block(store, off, need, kStateUsed, prev_size, prev_state);
        U32 next = off + need;
        U32 after = next + rest;
        set_block(store, next, rest, kStateFree, need, kStateUsed);
        block_at(store, after)->prev_size = rest;
        block_at(store, after)->prev_state = kStateFree;
        link_free(store, next);
        store->free_mem_size -= need;
    } else {
        set_block(store, off, size, kStateUsed, prev_size, prev_state);
        U32 after = off + size;
        block_at(store, after)->prev_size = size;
        block_at(store, after)->prev_state = kStateUsed;
        store->free_mem_size -= size;
    }
    refresh_max_free(store);
    return off + kAllocHeader;
}

U32 heap_alloc(Store* store, U32 size) {
    if (!store->alloc_ready) alloc_init(store, 1u << 20);
    U32 need = align_block(size);
    if (store->max_free_block_size < need && block_at(store, store->wild_off)->size < need + kAllocMin) {
        alloc_grow(store, need + kAllocMin);
    }
    if (need <= kAllocSmallMax) {
        U32 start = bin_of(need);
        U64 mask = store->freelist_mask & (~0ull << start);
        if (mask) {
            U32 bin = (U32)__builtin_ctzll(mask);
            U32 off = store->freelist_head[bin];
            unlink_small(store, off);
            return split_take(store, off, need);
        }
    }
    U32 cur = store->large_free_head;
    U32 best = kNil;
    U32 best_size = 0xFFFFFFFFu;
    while (cur != kNil) {
        U32 sz = block_at(store, cur)->size;
        if (sz >= need && sz < best_size) {
            best = cur;
            best_size = sz;
        }
        cur = get_u32(store->heap + cur + kAllocHeader);
    }
    if (best != kNil) {
        unlink_large(store, best);
        return split_take(store, best, need);
    }
    TextBlock* wild = block_at(store, store->wild_off);
    if (wild->size < need + kAllocMin) alloc_grow(store, need + kAllocMin);
    wild = block_at(store, store->wild_off);
    U32 off = store->wild_off;
    U32 rest = wild->size - need;
    U32 prev_size = wild->prev_size;
    U8 prev_state = wild->prev_state;
    set_block(store, off, need, kStateUsed, prev_size, prev_state);
    U32 wild_off = off + need;
    set_block(store, wild_off, rest, kStateWild, need, kStateUsed);
    block_at(store, store->end_off)->prev_size = rest;
    block_at(store, store->end_off)->prev_state = kStateWild;
    store->wild_off = wild_off;
    store->free_mem_size -= need;
    refresh_max_free(store);
    return off + kAllocHeader;
}

void heap_free(Store* store, U32 off, U32 size) {
    (void)size;
    if (!store->alloc_ready || off < kAllocHeader) return;
    U32 block_off = off - kAllocHeader;
    TextBlock* b = block_at(store, block_off);
    if (b->state != kStateUsed) return;
    b->state = kStateFree;
    U32 after = block_off + b->size;
    block_at(store, after)->prev_state = kStateFree;
    store->free_mem_size += b->size;
    if (b->prev_state == kStateFree) {
        U32 left = block_off - b->prev_size;
        unlink_free(store, left);
        U32 merged = block_at(store, left)->size + b->size;
        block_at(store, left)->size = merged;
        block_at(store, after)->prev_size = merged;
        block_off = left;
        b = block_at(store, block_off);
    }
    after = block_off + b->size;
    TextBlock* right = block_at(store, after);
    if (right->state == kStateFree) {
        unlink_free(store, after);
        b->size += right->size;
        U32 next = block_off + b->size;
        block_at(store, next)->prev_size = b->size;
        block_at(store, next)->prev_state = kStateFree;
    } else if (right->state == kStateWild) {
        b->state = kStateWild;
        b->size += right->size;
        store->wild_off = block_off;
        block_at(store, store->end_off)->prev_size = b->size;
        block_at(store, store->end_off)->prev_state = kStateWild;
        refresh_max_free(store);
        return;
    }
    link_free(store, block_off);
    refresh_max_free(store);
}

void heap_collect_dead(Store* store) {
    for (U32 i = 0; i < store->buf_count; i++) {
        TextBuf* buf = &store->bufs[i];
        if (buf->refs == 0 && buf->placed) {
            heap_free(store, buf->off, (U32)buf->bytes);
            buf->placed = 0;
            buf->data = nullptr;
        }
    }
}

void heap_compact(Store* store) {
    if (!store->alloc_ready) return;
    U32 off = kAllocAlign;
    while (off < store->end_off) {
        TextBlock* b = block_at(store, off);
        if (b->state == kStateFree) {
            U32 next = off + b->size;
            TextBlock* r = block_at(store, next);
            if (r->state == kStateFree || r->state == kStateWild) {
                unlink_free(store, off);
                if (r->state == kStateFree) unlink_free(store, next);
                b->size += r->size;
                if (r->state == kStateWild) {
                    b->state = kStateWild;
                    store->wild_off = off;
                } else {
                    link_free(store, off);
                }
                U32 after = off + b->size;
                block_at(store, after)->prev_size = b->size;
                block_at(store, after)->prev_state = b->state;
                continue;
            }
        }
        off += b->size;
    }
    refresh_max_free(store);
}

}
