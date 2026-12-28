#include "text_rec.hpp"
#include "text_rec_store.hpp"

#include "pe/mem.hpp"

#include <stdio.h>

#ifdef PIECETABLE3_COVERAGE
extern "C" int __llvm_profile_write_file(void);
#endif

namespace piecetable3 {

#if defined(TEXTDOC_DEBUG_SLOW)
extern U32 piecetable3_test_fail_cover_grow;
#endif

static TextRec* recs(TextRecTable* table) {
    return (TextRec*)table->arena->ptr;
}

static const TextRec* recs(const TextRecTable* table) {
    return (const TextRec*)table->arena->ptr;
}

static U32 rec_height(const TextRecTable* table, U32 id) {
    if (id == text_rec_none_index()) return 0;
    return recs(table)[id].height;
}

static U32 rec_max_u32(U32 a, U32 b) {
    return a > b ? a : b;
}

static void rec_refresh(TextRecTable* table, U32 id) {
    TextRec* rec = &recs(table)[id];
    rec->height = rec_max_u32(rec_height(table, rec->left), rec_height(table, rec->right)) + 1u;
}

static I32 rec_balance(const TextRecTable* table, U32 id) {
    const TextRec* rec = &recs(table)[id];
    return (I32)rec_height(table, rec->left) - (I32)rec_height(table, rec->right);
}

static void rec_set_child(TextRecTable* table, U32 parent, U32 child, bool left) {
    TextRec* rec = recs(table);
    if (left) rec[parent].left = child;
    else rec[parent].right = child;
    if (child != text_rec_none_index()) rec[child].parent = parent;
}

static void rec_replace_child(TextRecTable* table, U32 parent, U32 old_child, U32 new_child) {
    if (parent == text_rec_none_index()) {
        table->root = new_child;
        if (new_child != text_rec_none_index()) recs(table)[new_child].parent = text_rec_none_index();
        return;
    }
    TextRec* rec = recs(table);
    rec_set_child(table, parent, new_child, rec[parent].left == old_child);
}

static U32 rec_rotate_left(TextRecTable* table, U32 id) {
    TextRec* rec = recs(table);
    U32 right = rec[id].right;
    U32 parent = rec[id].parent;
    rec_set_child(table, id, rec[right].left, false);
    rec_replace_child(table, parent, id, right);
    rec_set_child(table, right, id, true);
    rec_refresh(table, id);
    rec_refresh(table, right);
    return right;
}

static U32 rec_rotate_right(TextRecTable* table, U32 id) {
    TextRec* rec = recs(table);
    U32 left = rec[id].left;
    U32 parent = rec[id].parent;
    rec_set_child(table, id, rec[left].right, true);
    rec_replace_child(table, parent, id, left);
    rec_set_child(table, left, id, false);
    rec_refresh(table, id);
    rec_refresh(table, left);
    return left;
}

static void rec_rebalance_up(TextRecTable* table, U32 id) {
    while (id != text_rec_none_index()) {
        rec_refresh(table, id);
        I32 bal = rec_balance(table, id);
        TextRec* rec = recs(table);
        if (bal > 1) {
            if (rec_balance(table, rec[id].left) < 0) rec_rotate_left(table, rec[id].left);
            id = rec_rotate_right(table, id);
        } else if (bal < -1) {
            if (rec_balance(table, rec[id].right) > 0) rec_rotate_right(table, rec[id].right);
            id = rec_rotate_left(table, id);
        }
        id = recs(table)[id].parent;
    }
}

static U32 rec_min(TextRecTable* table, U32 id) {
    if (id == text_rec_none_index()) return id;
    TextRec* rec = recs(table);
    while (rec[id].left != text_rec_none_index()) id = rec[id].left;
    return id;
}

static U32 rec_max(TextRecTable* table, U32 id) {
    if (id == text_rec_none_index()) return id;
    TextRec* rec = recs(table);
    while (rec[id].right != text_rec_none_index()) id = rec[id].right;
    return id;
}

static void rec_reset_ends(TextRecTable* table) {
    table->left = rec_min(table, table->root);
    table->right = rec_max(table, table->root);
}

static void rec_insert(TextRecTable* table, U32 id) {
    TextRec* rec = recs(table);
    rec[id].left = text_rec_none_index();
    rec[id].right = text_rec_none_index();
    rec[id].parent = text_rec_none_index();
    rec[id].height = 1;
    rec[id].live = 1;
    rec[id].next_free = text_rec_none_index();
    if (table->root == text_rec_none_index()) {
        table->root = id;
        rec_reset_ends(table);
        return;
    }
    U32 cur = table->root;
    while (true) {
        if (rec[id].off < rec[cur].off) {
            if (rec[cur].left == text_rec_none_index()) {
                rec_set_child(table, cur, id, true);
                break;
            }
            cur = rec[cur].left;
        } else {
            if (rec[cur].right == text_rec_none_index()) {
                rec_set_child(table, cur, id, false);
                break;
            }
            cur = rec[cur].right;
        }
    }
    rec_rebalance_up(table, cur);
    rec_reset_ends(table);
}

static void rec_remove(TextRecTable* table, U32 id) {
    TextRec* rec = recs(table);
    U32 rebalance = rec[id].parent;
    if (rec[id].left != text_rec_none_index() && rec[id].right != text_rec_none_index()) {
        U32 succ = rec_min(table, rec[id].right);
        U32 succ_parent = rec[succ].parent;
        U32 succ_right = rec[succ].right;
        if (succ_parent != id) {
            rec_replace_child(table, succ_parent, succ, succ_right);
            rec_set_child(table, succ, rec[id].right, false);
            rebalance = succ_parent;
        } else {
            rebalance = succ;
        }
        rec_replace_child(table, rec[id].parent, id, succ);
        rec_set_child(table, succ, rec[id].left, true);
    } else {
        U32 child = rec[id].left != text_rec_none_index() ? rec[id].left : rec[id].right;
        rec_replace_child(table, rec[id].parent, id, child);
    }
    rec[id].parent = text_rec_none_index();
    rec[id].left = text_rec_none_index();
    rec[id].right = text_rec_none_index();
    rec[id].height = 0;
    rec[id].live = 0;
    if (rebalance != text_rec_none_index()) rec_rebalance_up(table, rebalance);
    else if (table->root != text_rec_none_index()) rec_refresh(table, table->root);
    rec_reset_ends(table);
}

static U32 rec_next_index(const TextRecTable* table, U32 id) {
    const TextRec* rec = recs(table);
    if (rec[id].right != text_rec_none_index()) return rec_min((TextRecTable*)table, rec[id].right);
    U32 cur = id;
    U32 parent = rec[cur].parent;
    while (parent != text_rec_none_index() && rec[parent].right == cur) {
        cur = parent;
        parent = rec[cur].parent;
    }
    return parent;
}

static void rec_stats_refresh(TextRecTable* table) {
    U32 cur = table->left;
    TextRec* rec = recs(table);
    table->free_blocks = 0;
    table->live_blocks = 0;
    table->used_bytes = 0;
    table->unused_bytes = 0;
    while (cur != text_rec_none_index()) {
        if (rec[cur].refcount == 0) {
            table->free_blocks += 1u;
            table->unused_bytes += rec[cur].size;
        } else {
            table->live_blocks += 1u;
            table->used_bytes += rec[cur].size;
        }
        cur = rec_next_index(table, cur);
    }
}

static U32 rec_adjacent_zero(TextRecTable* table) {
    U32 cur = table->left;
    TextRec* rec = recs(table);
    while (cur != text_rec_none_index()) {
        U32 next = rec_next_index(table, cur);
        if (next != text_rec_none_index() && rec[cur].refcount == 0 && rec[next].refcount == 0) return cur;
        cur = next;
    }
    return text_rec_none_index();
}

static bool rec_table_grow(TextRecTable* table, U32 need) {
    if (need <= table->cap) return true;
    U64 need_bytes = (U64)need * sizeof(TextRec);
    if (need_bytes <= table->arena->cap) {
        table->cap = (U32)(table->arena->cap / sizeof(TextRec));
        table->arena->used = table->arena->cap;
        return true;
    }
    U64 extent = text_rec_default_extent();
    U64 target = 0;
    if (!text_store_grow_target(table->arena->cap, need_bytes, extent, &target)) return false;
    U64 old = table->arena->cap;
    if (!text_store_probe_alloc(target - old)) return false;
    if (pe::ecs_arena_resize(table->arena, target) != pe::Status::Ok) return false;
    if (!text_store_commit_pages(table->arena->ptr, old, table->arena->cap - old)) return false;
    table->arena->used = table->arena->cap;
    table->cap = (U32)(table->arena->cap / sizeof(TextRec));
    return true;
}

static U32 rec_slot_alloc(TextRecTable* table) {
    if (table->free_head != text_rec_none_index()) {
        U32 id = table->free_head;
        if (id == 0) return text_rec_none_index();
        table->free_head = recs(table)[id].next_free;
        table->free -= 1u;
        recs(table)[id].next_free = text_rec_none_index();
        return id;
    }
    if (table->slots == 0) {
        if (!rec_table_grow(table, 1)) return text_rec_none_index();
        table->slots = 1;
        recs(table)[0].live = 0;
        recs(table)[0].gen = 0;
        recs(table)[0].next_free = text_rec_none_index();
    }
    if (!rec_table_grow(table, table->slots + 1u)) return text_rec_none_index();
    U32 id = table->slots;
    table->slots += 1u;
    recs(table)[id].gen = 1;
    return id;
}

static void rec_slot_free(TextRecTable* table, U32 id) {
    if (id == 0) return;
    TextRec* rec = &recs(table)[id];
    rec->parent = text_rec_none_index();
    rec->left = text_rec_none_index();
    rec->right = text_rec_none_index();
    rec->height = 0;
    rec->refcount = 0;
    rec->live = 0;
    rec->off = 0;
    rec->size = 0;
    rec->code_point_size = 0;
    rec->pad = 0;
    rec->gen += 1u;
    rec->next_free = text_rec_none_index();
    if (rec->gen == 0) return;
    rec->next_free = table->free_head;
    table->free_head = id;
    table->free += 1u;
}

static U32 rec_index(const TextRecTable* table, TextRecId id) {
    if (id.v == 0 || id.v >= table->slots) return text_rec_none_index();
    const TextRec* rec = recs(table);
    if (rec[id.v].live == 0 || rec[id.v].gen != id.gen) return text_rec_none_index();
    return id.v;
}

static TextRecId rec_id(const TextRecTable* table, U32 index) {
    TextRecId id{};
    if (index == 0 || index == text_rec_none_index()) {
        id.v = 0;
        id.gen = 0;
        return id;
    }
    id.v = index;
    id.gen = recs(table)[index].gen;
    return id;
}

static void rec_shift_left(ArcState* state, U64 dst, U64 src, U64 n) {
    U8* bytes = state->text.bytes.ptr;
    for (U64 i = 0; i < n; i++) bytes[dst + i] = bytes[src + i];
}

bool text_rec_table_init(TextRecTable* table, pe::EcsArena* arena, U64 cover) {
    if (table == nullptr || arena == nullptr || arena->ptr == nullptr || cover == 0) return false;
    table->arena = arena;
    table->cap = 0;
    table->used = 0;
    table->free = 0;
    table->slots = 0;
    table->root = text_rec_none_index();
    table->left = text_rec_none_index();
    table->right = text_rec_none_index();
    table->free_head = text_rec_none_index();
    table->trim_id = text_rec_none_index();
    table->shrink_pending = 0;
    table->trim_size = 0;
    table->shrink_size = 0;
    table->free_blocks = 0;
    table->live_blocks = 0;
    table->used_bytes = 0;
    table->unused_bytes = 0;
    if (!rec_table_grow(table, 2)) return false;
    table->slots = 1;
    recs(table)[0].live = 0;
    recs(table)[0].gen = 0;
    recs(table)[0].next_free = text_rec_none_index();
    U32 id = rec_slot_alloc(table);
    TextRec* rec = &recs(table)[id];
    rec->refcount = 0;
    rec->off = 0;
    rec->size = cover;
    rec->code_point_size = 0;
    rec->pad = 0;
    rec_insert(table, id);
    table->used = 1;
    rec_stats_refresh(table);
    return true;
}

bool text_rec_table_can_cover_grow(ArcState* state, U64 new_size) {
#if defined(TEXTDOC_DEBUG_SLOW)
    if (piecetable3_test_fail_cover_grow != 0) {
        piecetable3_test_fail_cover_grow -= 1u;
        if (piecetable3_test_fail_cover_grow == 0) return false;
    }
#endif
    if (state == nullptr || new_size < state->text.size) return false;
    if (new_size == state->text.size) return true;
    U32 last = state->text.table.right;
    if (last == text_rec_none_index()) return false;
    return recs(&state->text.table)[last].refcount == 0;
}

bool text_rec_table_cover_grow(ArcState* state, U64 new_size) {
    if (!text_rec_table_can_cover_grow(state, new_size)) return false;
    if (new_size == state->text.size) return true;
    TextRecTable* table = &state->text.table;
    U32 last = table->right;
    TextRec* rec = recs(table);
    rec[last].size = new_size - rec[last].off;
    rec_rebalance_up(table, last);
    state->text.size = new_size;
    rec_stats_refresh(table);
    return true;
}

static bool rec_live_past(const TextRecTable* table, U32 id, U64 new_size) {
    if (id == text_rec_none_index()) return false;
    const TextRec* rec = recs(table);
    if (rec_live_past(table, rec[id].left, new_size)) return true;
    if (rec[id].refcount != 0 && (rec[id].off >= new_size || rec[id].size > new_size - rec[id].off)) return true;
    return rec_live_past(table, rec[id].right, new_size);
}

bool text_rec_table_cover_shrink(ArcState* state, U64 new_size) {
    if (state == nullptr || new_size == 0 || new_size > state->text.size) return false;
    if (new_size == state->text.size) return true;
    TextRecTable* table = &state->text.table;
    if (table->shrink_pending != 0) return false;
    if (table->root == text_rec_none_index()) return false;
    if (rec_live_past(table, table->root, new_size)) return false;
    U32 last = table->right;
    TextRec* rec = recs(table);
    if (last == text_rec_none_index() || rec[last].off >= new_size) return false;
    table->trim_id = text_rec_none_index();
    table->trim_size = 0;
    table->shrink_size = state->text.size;
    table->trim_id = last;
    table->trim_size = rec[last].size;
    rec[last].size = new_size - rec[last].off;
    rec_rebalance_up(table, last);
    table->shrink_pending = 1;
    state->text.size = new_size;
    rec_stats_refresh(table);
    return true;
}

void text_rec_table_cover_shrink_commit(ArcState* state) {
    if (state == nullptr || state->text.table.shrink_pending == 0) return;
    TextRecTable* table = &state->text.table;
    table->trim_id = text_rec_none_index();
    table->trim_size = 0;
    table->shrink_size = 0;
    table->shrink_pending = 0;
}

void text_rec_table_cover_shrink_abort(ArcState* state) {
    if (state == nullptr || state->text.table.shrink_pending == 0) return;
    TextRecTable* table = &state->text.table;
    recs(table)[table->trim_id].size = table->trim_size;
    rec_rebalance_up(table, table->trim_id);
    state->text.size = table->shrink_size;
    table->trim_id = text_rec_none_index();
    table->trim_size = 0;
    table->shrink_size = 0;
    table->shrink_pending = 0;
    rec_stats_refresh(table);
}

static bool rec_grow_cover(ArcState* state, U64 need) {
    return textdoc_doc_store_truncate(state, need);
}

static U32 rec_wild_fit(TextRecTable* table, U64 size) {
    U32 last = table->right;
    TextRec* rec = recs(table);
    if (rec[last].size > size) return last;
    return text_rec_none_index();
}

static bool rec_split_live(TextRecTable* table, U32 hole, U64 size, U32* live) {
    U32 id = rec_slot_alloc(table);
    TextRec* rec = recs(table);
    rec[id].refcount = 1;
    rec[id].off = rec[hole].off;
    rec[id].size = size;
    rec[id].code_point_size = 0;
    rec[hole].off += size;
    rec[hole].size -= size;
    rec_remove(table, hole);
    rec_insert(table, id);
    rec_insert(table, hole);
    table->used += 1u;
    *live = id;
    return true;
}

static void rec_merge_zero(TextRecTable* table, U32 keep, U32 drop) {
    recs(table)[keep].size += recs(table)[drop].size;
    rec_remove(table, drop);
    rec_slot_free(table, drop);
    table->used -= 1u;
    rec_rebalance_up(table, keep);
}

#ifdef TEXTDOC_DEBUG_SLOW
static void debug_enter(ArcState* state) {
    text_rec_debug_check(state, "before");
}

static void debug_exit(ArcState* state) {
    text_rec_debug_check(state, "after");
}
#else
static void debug_enter(ArcState* state) { (void)state; }
static void debug_exit(ArcState* state) { (void)state; }
#endif

TextRecId text_rec_none() {
    TextRecId id{};
    id.v = 0;
    id.gen = 0;
    return id;
}

bool text_rec_is_none(TextRecId id) {
    return id.v == 0;
}

TextRecId text_rec_alloc(ArcState* state, U64 size) {
    debug_enter(state);
    TextRecId out = text_rec_none();
    if (state != nullptr && size != 0 && size <= ~0ull - state->text.size) {
        TextRecTable* table = &state->text.table;
        U32 hole = rec_wild_fit(table, size);
        U64 grow_target = 0;
        if (hole == text_rec_none_index() && !text_store_ready_grow(state, state->text.size + size, &grow_target)) hole = text_rec_none_index();
        else if (table->free_head == text_rec_none_index() && !rec_table_grow(table, table->slots + 1u)) hole = text_rec_none_index();
        else if (hole == text_rec_none_index() && rec_grow_cover(state, state->text.size + size)) hole = table->right;
        if (hole != text_rec_none_index()) {
            U32 live = text_rec_none_index();
            rec_split_live(table, hole, size, &live);
            out = rec_id(table, live);
        }
        rec_stats_refresh(table);
    }
    debug_exit(state);
    return out;
}

bool text_rec_free(ArcState* state, TextRecId id) {
    debug_enter(state);
    bool ok = false;
    U32 index = state == nullptr ? text_rec_none_index() : rec_index(&state->text.table, id);
    if (index != text_rec_none_index() && recs(&state->text.table)[index].refcount != 0) {
        TextRec* rec = &recs(&state->text.table)[index];
        rec->refcount -= 1u;
        rec_stats_refresh(&state->text.table);
        ok = true;
    }
    debug_exit(state);
    return ok;
}

bool text_rec_retain(ArcState* state, TextRecId id) {
    debug_enter(state);
    bool ok = false;
    U32 index = state == nullptr ? text_rec_none_index() : rec_index(&state->text.table, id);
    if (index != text_rec_none_index() && recs(&state->text.table)[index].refcount != 0 && recs(&state->text.table)[index].refcount != 0xffffffffu) {
        recs(&state->text.table)[index].refcount += 1u;
        ok = true;
    }
    debug_exit(state);
    return ok;
}

bool text_rec_compact_step(ArcState* state) {
    debug_enter(state);
    bool moved = false;
    if (state != nullptr) {
        TextRecTable* table = &state->text.table;
        U32 merge = rec_adjacent_zero(table);
        if (merge != text_rec_none_index()) {
            rec_merge_zero(table, merge, rec_next_index(table, merge));
            rec_stats_refresh(table);
            moved = true;
        }
        U32 hole = table->left;
        TextRec* rec = recs(table);
        while (!moved && hole != text_rec_none_index()) {
            U32 live = rec_next_index(table, hole);
            if (rec[hole].refcount == 0 && live != text_rec_none_index()) break;
            hole = live;
        }
        if (!moved && hole != text_rec_none_index()) {
            U32 live = rec_next_index(table, hole);
            rec_shift_left(state, rec[hole].off, rec[live].off, rec[live].size);
            U64 hole_size = rec[hole].size;
            rec[live].off = rec[hole].off;
            rec[hole].off = rec[live].off + rec[live].size;
            rec_remove(table, hole);
            rec_remove(table, live);
            rec_insert(table, live);
            rec_insert(table, hole);
            rec = recs(table);
            U32 next = rec_next_index(table, hole);
            if (next != text_rec_none_index() && rec[next].refcount == 0) rec_merge_zero(table, hole, next);
            (void)hole_size;
            rec_stats_refresh(table);
            moved = true;
        }
    }
    debug_exit(state);
    return moved;
}

bool text_rec_compact(ArcState* state) {
    debug_enter(state);
    bool ok = state != nullptr;
    if (ok) {
        while (text_rec_compact_step(state)) {
        }
    }
    debug_exit(state);
    return ok;
}

TextRecId text_rec_iter_first(ArcState* state) {
    debug_enter(state);
    TextRecId id = state == nullptr ? text_rec_none() : rec_id(&state->text.table, state->text.table.left);
    debug_exit(state);
    return id;
}

TextRecId text_rec_iter_next(ArcState* state, TextRecId id) {
    debug_enter(state);
    TextRecId out = text_rec_none();
    U32 index = state == nullptr ? text_rec_none_index() : rec_index(&state->text.table, id);
    if (index != text_rec_none_index()) out = rec_id(&state->text.table, rec_next_index(&state->text.table, index));
    debug_exit(state);
    return out;
}

TextRecId text_rec_leftmost(ArcState* state) {
    debug_enter(state);
    TextRecId id = state == nullptr ? text_rec_none() : rec_id(&state->text.table, state->text.table.left);
    debug_exit(state);
    return id;
}

TextRecId text_rec_rightmost(ArcState* state) {
    debug_enter(state);
    TextRecId id = state == nullptr ? text_rec_none() : rec_id(&state->text.table, state->text.table.right);
    debug_exit(state);
    return id;
}

U64 text_rec_off(ArcState* state, TextRecId id) {
    debug_enter(state);
    U64 off = 0;
    U32 index = state == nullptr ? text_rec_none_index() : rec_index(&state->text.table, id);
    if (index != text_rec_none_index()) off = recs(&state->text.table)[index].off;
    debug_exit(state);
    return off;
}

U64 text_rec_size(ArcState* state, TextRecId id) {
    debug_enter(state);
    U64 size = 0;
    U32 index = state == nullptr ? text_rec_none_index() : rec_index(&state->text.table, id);
    if (index != text_rec_none_index()) size = recs(&state->text.table)[index].size;
    debug_exit(state);
    return size;
}

U32 text_rec_code_point_size(ArcState* state, TextRecId id) {
    debug_enter(state);
    U32 code_point_size = 0;
    U32 index = state == nullptr ? text_rec_none_index() : rec_index(&state->text.table, id);
    if (index != text_rec_none_index()) code_point_size = recs(&state->text.table)[index].code_point_size;
    debug_exit(state);
    return code_point_size;
}

static U32 rec_scan_code_points(ArcState* state, U32 index) {
    U64 size = recs(&state->text.table)[index].size;
    U64 off = 0;
    U32 total = 0;
    U8 buf[260];
    U32 carry = 0;
    while (off < size) {
        U64 chunk = size - off;
        if (chunk > 256u) chunk = 256u;
        if (textdoc_doc_store_read(state, recs(&state->text.table)[index].off + off, buf + carry, chunk) != chunk) return total;
        U32 have = carry + (U32)chunk;
        U32 keep = 0;
        if (off + chunk < size && have > 0) {
            U32 start = have - 1u;
            while (start > 0 && (buf[start] & 0xC0u) == 0x80u) start -= 1u;
            U8 c = buf[start];
            U32 need = 1;
            if ((c & 0xE0u) == 0xC0u) need = 2;
            else if ((c & 0xF0u) == 0xE0u) need = 3;
            else if ((c & 0xF8u) == 0xF0u) need = 4;
            if (have - start < need) keep = have - start;
        }
        U32 scan = have - keep;
        U32 i = 0;
        while (i < scan) {
            U8 c = buf[i];
            if (c < 0x80u) {
                total += 1u;
                i += 1u;
                continue;
            }
            U32 need = 0;
            U32 cp = 0;
            if ((c & 0xE0u) == 0xC0u) {
                need = 1;
                cp = c & 0x1Fu;
            } else if ((c & 0xF0u) == 0xE0u) {
                need = 2;
                cp = c & 0x0Fu;
            } else if ((c & 0xF8u) == 0xF0u) {
                need = 3;
                cp = c & 0x07u;
            } else {
                total += 1u;
                i += 1u;
                continue;
            }
            if (i + need >= scan) {
                total += 1u;
                i += 1u;
                continue;
            }
            bool bad = false;
            for (U32 k = 1; k <= need; k++) {
                U8 cc = buf[i + k];
                if ((cc & 0xC0u) != 0x80u) {
                    bad = true;
                    break;
                }
                cp = (cp << 6) | (cc & 0x3Fu);
            }
            if (c == 0xEDu && need == 2 && buf[i + 1] >= 0xA0u && buf[i + 1] <= 0xBFu && (buf[i + 2] & 0xC0u) == 0x80u) {
                total += 1u;
                i += 3u;
                continue;
            }
            if (bad || (need == 1 && cp < 0x80u) || (need == 2 && cp < 0x800u) || (need == 3 && cp < 0x10000u) || cp > 0x10FFFFu) {
                total += 1u;
                i += 1u;
                continue;
            }
            total += cp >= 0x10000u ? 2u : 1u;
            i += need + 1u;
        }
        for (U32 k = 0; k < keep; k++) buf[k] = buf[scan + k];
        carry = keep;
        off += chunk;
    }
    return total;
}

U32 text_rec_refcount(ArcState* state, TextRecId id) {
    debug_enter(state);
    U32 n = 0;
    U32 index = state == nullptr ? text_rec_none_index() : rec_index(&state->text.table, id);
    if (index != text_rec_none_index()) n = recs(&state->text.table)[index].refcount;
    debug_exit(state);
    return n;
}

void text_rec_visit_begin(ArcState* state) {
    if (state == nullptr) return;
    state->text.rec_visit += 1u;
    if (state->text.rec_visit != 0) return;
    TextRec* rec = recs(&state->text.table);
    for (U32 i = 0; i < state->text.table.slots; i++) rec[i].pad = 0;
    state->text.rec_visit = 1;
}

bool text_rec_visit_first(ArcState* state, TextRecId id) {
    if (state == nullptr) return false;
    U32 index = rec_index(&state->text.table, id);
    if (index == text_rec_none_index()) return false;
    TextRec* rec = &recs(&state->text.table)[index];
    if (rec->refcount == 0 || rec->pad == state->text.rec_visit) return false;
    rec->pad = state->text.rec_visit;
    return true;
}

U64 text_rec_read(ArcState* state, TextRecId id, U64 off, void* out, U64 out_size) {
    debug_enter(state);
    U64 n = 0;
    U32 index = state == nullptr ? text_rec_none_index() : rec_index(&state->text.table, id);
    if (index != text_rec_none_index() && recs(&state->text.table)[index].refcount != 0) {
        U64 size = recs(&state->text.table)[index].size;
        if (off < size) {
            U64 avail = size - off;
            n = out_size;
            if (n > avail) n = avail;
            n = textdoc_doc_store_read(state, recs(&state->text.table)[index].off + off, out, n);
        }
    }
    debug_exit(state);
    return n;
}

U64 text_rec_write(ArcState* state, TextRecId id, U64 off, const void* in, U64 in_size) {
    debug_enter(state);
    U64 n = 0;
    U32 index = state == nullptr ? text_rec_none_index() : rec_index(&state->text.table, id);
    if (index != text_rec_none_index() && recs(&state->text.table)[index].refcount != 0) {
        U64 size = recs(&state->text.table)[index].size;
        if (off < size) {
            U64 avail = size - off;
            n = in_size;
            if (n > avail) n = avail;
            n = textdoc_doc_store_write(state, recs(&state->text.table)[index].off + off, in, n);
            recs(&state->text.table)[index].code_point_size = rec_scan_code_points(state, index);
        }
    }
    debug_exit(state);
    return n;
}

U32 text_rec_table_cap(ArcState* state) {
    debug_enter(state);
    U32 n = state == nullptr ? 0 : state->text.table.cap;
    debug_exit(state);
    return n;
}

U32 text_rec_table_used(ArcState* state) {
    debug_enter(state);
    U32 n = state == nullptr ? 0 : state->text.table.used;
    debug_exit(state);
    return n;
}

U32 text_rec_table_free(ArcState* state) {
    debug_enter(state);
    U32 n = state == nullptr ? 0 : state->text.table.free;
    debug_exit(state);
    return n;
}

bool text_rec_stats(ArcState* state, TextRecStats* out) {
    debug_enter(state);
    bool ok = false;
    if (state != nullptr && out != nullptr) {
        out->free_blocks = state->text.table.free_blocks;
        out->live_blocks = state->text.table.live_blocks;
        out->used_bytes = state->text.table.used_bytes;
        out->unused_bytes = state->text.table.unused_bytes;
        ok = true;
    }
    debug_exit(state);
    return ok;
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

static bool rec_check_node(const TextRecTable* table, U32 id, U32 parent, U64* expect_off, U32* used, char* err, U32 err_cap) {
    if (id == text_rec_none_index()) return true;
    const TextRec* rec = recs(table);
    if (id == 0 || id >= table->slots || rec[id].live == 0) {
        err_set(err, err_cap, "record index");
        return false;
    }
    if (rec[id].parent != parent) {
        err_set(err, err_cap, "parent");
        return false;
    }
    if (!rec_check_node(table, rec[id].left, id, expect_off, used, err, err_cap)) return false;
    if (rec[id].off != *expect_off) {
        err_set(err, err_cap, "record offset");
        return false;
    }
    if (rec[id].size == 0) {
        err_set(err, err_cap, "record size");
        return false;
    }
    if (rec[id].off > ~0ull - rec[id].size) {
        err_set(err, err_cap, "record span");
        return false;
    }
    if (rec[id].height != rec_max_u32(rec_height(table, rec[id].left), rec_height(table, rec[id].right)) + 1u) {
        err_set(err, err_cap, "height");
        return false;
    }
    I32 bal = rec_balance(table, id);
    if (bal < -1 || bal > 1) {
        err_set(err, err_cap, "balance");
        return false;
    }
    *used += 1u;
    *expect_off += rec[id].size;
    return rec_check_node(table, rec[id].right, id, expect_off, used, err, err_cap);
}

bool text_rec_check_invariants(ArcState* state, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    if (state == nullptr) {
        err_set(err, err_cap, "state");
        return false;
    }
    const TextRecTable* table = &state->text.table;
    if (table->slots == 0 || recs(table)[0].live != 0 || table->free_head == 0) {
        err_set(err, err_cap, "dead handle");
        return false;
    }
    if (table->root == text_rec_none_index() || table->left == text_rec_none_index() || table->right == text_rec_none_index()) {
        err_set(err, err_cap, "ends");
        return false;
    }
    if (table->root == 0 || table->left == 0 || table->right == 0) {
        err_set(err, err_cap, "dead handle");
        return false;
    }
    if (recs(table)[table->root].parent != text_rec_none_index()) {
        err_set(err, err_cap, "root parent");
        return false;
    }
    if (table->left != rec_min((TextRecTable*)table, table->root) || table->right != rec_max((TextRecTable*)table, table->root)) {
        err_set(err, err_cap, "leftmost or rightmost");
        return false;
    }
    U64 expect_off = 0;
    U32 used = 0;
    if (!rec_check_node(table, table->root, text_rec_none_index(), &expect_off, &used, err, err_cap)) return false;
    if (recs(table)[table->right].refcount != 0) {
        err_set(err, err_cap, "wild");
        return false;
    }
    if (expect_off != state->text.size) {
        err_set(err, err_cap, "cover");
        return false;
    }
    if (state->text.extent < 4096u || (state->text.extent & 4095u) != 0) {
        err_set(err, err_cap, "extent");
        return false;
    }
    if (used != table->used) {
        err_set(err, err_cap, "used");
        return false;
    }
    U32 free_n = 0;
    U32 cur = table->free_head;
    const TextRec* rec = recs(table);
    while (cur != text_rec_none_index()) {
        if (cur == 0 || cur >= table->slots || rec[cur].live != 0) {
            err_set(err, err_cap, "free list");
            return false;
        }
        free_n += 1u;
        cur = rec[cur].next_free;
        if (free_n > table->slots) {
            err_set(err, err_cap, "free cycle");
            return false;
        }
    }
    if (free_n != table->free) {
        err_set(err, err_cap, "free count");
        return false;
    }
    U32 free_blocks = 0;
    U32 live_blocks = 0;
    U64 used_bytes = 0;
    U64 unused_bytes = 0;
    cur = table->left;
    while (cur != text_rec_none_index()) {
        if (rec[cur].refcount == 0) {
            free_blocks += 1u;
            unused_bytes += rec[cur].size;
        } else {
            live_blocks += 1u;
            used_bytes += rec[cur].size;
        }
        cur = rec_next_index(table, cur);
    }
    if (free_blocks != table->free_blocks || live_blocks != table->live_blocks) {
        err_set(err, err_cap, "block stats");
        return false;
    }
    if (used_bytes != table->used_bytes || unused_bytes != table->unused_bytes) {
        err_set(err, err_cap, "byte stats");
        return false;
    }
    return true;
}

void text_rec_debug_check(ArcState* state, const char* when) {
#ifdef TEXTDOC_DEBUG_SLOW
    if (state == nullptr) return;
    char err[80];
    err[0] = 0;
    if (!text_rec_check_invariants(state, err, 80)) {
        fprintf(stderr, "TEXTDOC_DEBUG_SLOW %s: %s\n", when, err);
#ifdef PIECETABLE3_COVERAGE
        __llvm_profile_write_file();
#endif
        __builtin_trap();
    }
#else
    (void)state;
    (void)when;
#endif
}

}
