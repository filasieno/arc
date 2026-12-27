#include "piecetable3/text_rec.hpp"
#include "text_rec_store.hpp"

#include "pe/mem.hpp"

namespace piecetable3 {

static TextRec* recs(TextRecTable* table) {
    if (table == nullptr || table->arena == nullptr || table->arena->ptr == nullptr) return nullptr;
    return (TextRec*)table->arena->ptr;
}

static const TextRec* recs(const TextRecTable* table) {
    if (table == nullptr || table->arena == nullptr || table->arena->ptr == nullptr) return nullptr;
    return (const TextRec*)table->arena->ptr;
}

static U32 rec_height(const TextRecTable* table, U32 id) {
    if (id == text_rec_none_index()) return 0;
    return recs(table)[id].height;
}

static U64 rec_span(const TextRecTable* table, U32 id) {
    if (id == text_rec_none_index()) return 0;
    const TextRec* rec = &recs(table)[id];
    return rec->left_sum_size + rec->size + rec_span(table, rec->right);
}

static U32 rec_max_u32(U32 a, U32 b) {
    return a > b ? a : b;
}

static void rec_refresh(TextRecTable* table, U32 id) {
    TextRec* rec = &recs(table)[id];
    rec->height = rec_max_u32(rec_height(table, rec->left), rec_height(table, rec->right)) + 1u;
    rec->left_sum_size = rec_span(table, rec->left);
}

static I32 rec_balance(const TextRecTable* table, U32 id) {
    const TextRec* rec = &recs(table)[id];
    return (I32)rec_height(table, rec->left) - (I32)rec_height(table, rec->right);
}

static U32 rec_rotate_left(TextRecTable* table, U32 id) {
    TextRec* rec = recs(table);
    U32 right = rec[id].right;
    rec[id].right = rec[right].left;
    rec[right].left = id;
    rec_refresh(table, id);
    rec_refresh(table, right);
    return right;
}

static U32 rec_rotate_right(TextRecTable* table, U32 id) {
    TextRec* rec = recs(table);
    U32 left = rec[id].left;
    rec[id].left = rec[left].right;
    rec[left].right = id;
    rec_refresh(table, id);
    rec_refresh(table, left);
    return left;
}

static U32 rec_rebalance(TextRecTable* table, U32 id) {
    rec_refresh(table, id);
    I32 bal = rec_balance(table, id);
    TextRec* rec = recs(table);
    if (bal > 1) {
        if (rec_balance(table, rec[id].left) < 0) rec[id].left = rec_rotate_left(table, rec[id].left);
        return rec_rotate_right(table, id);
    }
    if (bal < -1) {
        if (rec_balance(table, rec[id].right) > 0) rec[id].right = rec_rotate_right(table, rec[id].right);
        return rec_rotate_left(table, id);
    }
    return id;
}

static U32 rec_insert(TextRecTable* table, U32 root, U32 id) {
    if (root == text_rec_none_index()) {
        TextRec* rec = &recs(table)[id];
        rec->left = text_rec_none_index();
        rec->right = text_rec_none_index();
        rec->height = 1;
        rec->left_sum_size = 0;
        return id;
    }
    TextRec* rec = recs(table);
    if (rec[id].off < rec[root].off) rec[root].left = rec_insert(table, rec[root].left, id);
    else rec[root].right = rec_insert(table, rec[root].right, id);
    return rec_rebalance(table, root);
}

static U32 rec_min(TextRecTable* table, U32 root) {
    TextRec* rec = recs(table);
    while (rec[root].left != text_rec_none_index()) root = rec[root].left;
    return root;
}

static U32 rec_remove(TextRecTable* table, U32 root, U32 id) {
    if (root == text_rec_none_index()) return root;
    TextRec* rec = recs(table);
    if (rec[id].off < rec[root].off) {
        rec[root].left = rec_remove(table, rec[root].left, id);
        return rec_rebalance(table, root);
    }
    if (rec[id].off > rec[root].off) {
        rec[root].right = rec_remove(table, rec[root].right, id);
        return rec_rebalance(table, root);
    }
    if (rec[root].left == text_rec_none_index() || rec[root].right == text_rec_none_index()) {
        U32 child = rec[root].left != text_rec_none_index() ? rec[root].left : rec[root].right;
        rec[root].left = text_rec_none_index();
        rec[root].right = text_rec_none_index();
        rec[root].height = 0;
        rec[root].left_sum_size = 0;
        return child;
    }
    U32 succ = rec_min(table, rec[root].right);
    U32 left = rec[root].left;
    U32 right = rec_remove(table, rec[root].right, succ);
    rec[root].left = text_rec_none_index();
    rec[root].right = text_rec_none_index();
    rec[root].height = 0;
    rec[root].left_sum_size = 0;
    rec[succ].left = left;
    rec[succ].right = right;
    return rec_rebalance(table, succ);
}

static U32 rec_find_off(const TextRecTable* table, U64 off) {
    U32 cur = table->root;
    const TextRec* rec = recs(table);
    while (cur != text_rec_none_index()) {
        if (off < rec[cur].off) cur = rec[cur].left;
        else if (off >= rec[cur].off + rec[cur].size) cur = rec[cur].right;
        else return cur;
    }
    return text_rec_none_index();
}

static U32 rec_prev(const TextRecTable* table, U32 id) {
    const TextRec* rec = recs(table);
    if (rec[id].off == 0) return text_rec_none_index();
    return rec_find_off(table, rec[id].off - 1u);
}

static U32 rec_next(const TextRecTable* table, U32 id) {
    const TextRec* rec = recs(table);
    U64 end = rec[id].off + rec[id].size;
    return rec_find_off(table, end);
}

static bool rec_table_grow(TextRecTable* table, U32 need) {
    if (need <= table->cap) return true;
    U32 cap = table->cap == 0 ? 8u : table->cap;
    while (cap < need) cap *= 2u;
    pe::Size bytes = (pe::Size)cap * sizeof(TextRec);
    if (table->arena->used > bytes) table->arena->used = bytes;
    if (pe::ecs_arena_resize(table->arena, bytes) != pe::Status::Ok) return false;
    table->arena->used = table->arena->cap;
    table->cap = (U32)(table->arena->cap / sizeof(TextRec));
    return table->cap >= need;
}

static U32 rec_slot_alloc(TextRecTable* table) {
    if (table->slot_free != text_rec_none_index()) {
        U32 id = table->slot_free;
        table->slot_free = recs(table)[id].slot_next;
        return id;
    }
    if (!rec_table_grow(table, table->slots + 1u)) return text_rec_none_index();
    U32 id = table->slots;
    table->slots += 1u;
    return id;
}

static void rec_slot_free(TextRecTable* table, U32 id) {
    TextRec* rec = &recs(table)[id];
    rec->left = text_rec_none_index();
    rec->right = text_rec_none_index();
    rec->height = 0;
    rec->refcount = 0;
    rec->next_free = text_rec_none_index();
    rec->slot_next = table->slot_free;
    rec->off = 0;
    rec->size = 0;
    rec->left_sum_size = 0;
    table->slot_free = id;
}

static void rec_free_push(TextRecTable* table, U32 id) {
    recs(table)[id].next_free = table->free_head;
    table->free_head = id;
}

static void rec_free_unlink(TextRecTable* table, U32 id) {
    TextRec* rec = recs(table);
    if (table->free_head == id) {
        table->free_head = rec[id].next_free;
        rec[id].next_free = text_rec_none_index();
        return;
    }
    U32 cur = table->free_head;
    while (cur != text_rec_none_index()) {
        if (rec[cur].next_free == id) {
            rec[cur].next_free = rec[id].next_free;
            rec[id].next_free = text_rec_none_index();
            return;
        }
        cur = rec[cur].next_free;
    }
}

static void rec_refresh_path(TextRecTable* table, U32 root, U64 off) {
    while (root != text_rec_none_index()) {
        rec_refresh(table, root);
        TextRec* rec = &recs(table)[root];
        if (off < rec->off) root = rec->left;
        else if (off >= rec->off + rec->size) root = rec->right;
        else return;
    }
}

static U32 rec_live(const TextRecTable* table, TextRecId id) {
    if (id.v == text_rec_none_index() || table == nullptr || id.v >= table->slots) return text_rec_none_index();
    const TextRec* rec = recs(table);
    if (rec == nullptr) return text_rec_none_index();
    if (rec[id.v].size == 0 || rec[id.v].off != id.off || rec[id.v].refcount == 0) return text_rec_none_index();
    return id.v;
}

static TextRecId rec_id(const TextRecTable* table, U32 index) {
    TextRecId id{};
    id.v = index;
    id.off = recs(table)[index].off;
    return id;
}

static U32 rec_last_index(TextRecTable* table) {
    U32 cur = table->root;
    TextRec* rec = recs(table);
    while (cur != text_rec_none_index() && rec[cur].right != text_rec_none_index()) cur = rec[cur].right;
    return cur;
}

bool text_rec_table_cover_grow(ArcState* state, U64 new_size) {
    if (state == nullptr || new_size < state->size) return false;
    if (new_size == state->size) return true;
    TextRecTable* table = &state->table;
    U32 last = rec_last_index(table);
    if (last == text_rec_none_index()) return false;
    TextRec* rec = recs(table);
    if (rec[last].refcount == 0) {
        rec[last].size = new_size - rec[last].off;
        rec_refresh_path(table, table->root, rec[last].off);
        state->size = new_size;
        return true;
    }
    U32 id = rec_slot_alloc(table);
    if (id == text_rec_none_index()) return false;
    rec = recs(table);
    rec[id].left = text_rec_none_index();
    rec[id].right = text_rec_none_index();
    rec[id].height = 1;
    rec[id].refcount = 0;
    rec[id].next_free = text_rec_none_index();
    rec[id].slot_next = text_rec_none_index();
    rec[id].off = state->size;
    rec[id].size = new_size - state->size;
    rec[id].left_sum_size = 0;
    table->root = rec_insert(table, table->root, id);
    table->unused += 1u;
    rec_free_push(table, id);
    state->size = new_size;
    return true;
}

static bool rec_used_past(const TextRecTable* table, U32 id, U64 new_size) {
    if (id == text_rec_none_index()) return false;
    const TextRec* rec = recs(table);
    if (rec_used_past(table, rec[id].left, new_size)) return true;
    if (rec[id].refcount != 0 && rec[id].off + rec[id].size > new_size) return true;
    return rec_used_past(table, rec[id].right, new_size);
}

bool text_rec_table_cover_shrink(ArcState* state, U64 new_size) {
    if (state == nullptr || new_size == 0 || new_size > state->size) return false;
    if (new_size == state->size) return true;
    TextRecTable* table = &state->table;
    if (rec_used_past(table, table->root, new_size)) return false;
    U32 last = rec_last_index(table);
    while (last != text_rec_none_index()) {
        TextRec* rec = recs(table);
        if (rec[last].off + rec[last].size <= new_size) break;
        if (rec[last].off >= new_size) {
            rec_free_unlink(table, last);
            table->root = rec_remove(table, table->root, last);
            rec_slot_free(table, last);
            table->unused -= 1u;
            last = rec_last_index(table);
            continue;
        }
        rec[last].size = new_size - rec[last].off;
        rec_refresh_path(table, table->root, rec[last].off);
        break;
    }
    if (table->root == text_rec_none_index()) return false;
    state->size = new_size;
    return true;
}

bool text_rec_table_init(TextRecTable* table, pe::EcsArena* arena, U64 cover) {
    if (table == nullptr || arena == nullptr || arena->ptr == nullptr || cover == 0) return false;
    table->arena = arena;
    table->cap = 0;
    table->used = 0;
    table->unused = 0;
    table->slots = 0;
    table->root = text_rec_none_index();
    table->free_head = text_rec_none_index();
    table->slot_free = text_rec_none_index();
    if (!rec_table_grow(table, 1)) return false;
    U32 id = rec_slot_alloc(table);
    if (id == text_rec_none_index()) return false;
    TextRec* rec = &recs(table)[id];
    rec->left = text_rec_none_index();
    rec->right = text_rec_none_index();
    rec->height = 1;
    rec->refcount = 0;
    rec->next_free = text_rec_none_index();
    rec->slot_next = text_rec_none_index();
    rec->off = 0;
    rec->size = cover;
    rec->left_sum_size = 0;
    table->root = id;
    table->unused = 1;
    rec_free_push(table, id);
    return true;
}

static bool rec_grow_cover(ArcState* state, U64 need) {
    if (need <= state->size) return true;
    U64 grow = state->size == 0 ? 4096u : state->size;
    while (grow < need) grow *= 2u;
    return textdoc_doc_store_truncate(state, grow);
}

static U32 rec_first_fit(TextRecTable* table, U64 size) {
    U32 cur = table->free_head;
    TextRec* rec = recs(table);
    while (cur != text_rec_none_index()) {
        if (rec[cur].refcount == 0 && rec[cur].size >= size) return cur;
        cur = rec[cur].next_free;
    }
    return text_rec_none_index();
}

static bool rec_split(TextRecTable* table, U32 id, U64 size) {
    TextRec* rec = recs(table);
    if (rec[id].size == size) return true;
    U32 rest = rec_slot_alloc(table);
    if (rest == text_rec_none_index()) return false;
    rec = recs(table);
    rec[rest].left = text_rec_none_index();
    rec[rest].right = text_rec_none_index();
    rec[rest].height = 1;
    rec[rest].refcount = 0;
    rec[rest].next_free = text_rec_none_index();
    rec[rest].slot_next = text_rec_none_index();
    rec[rest].off = rec[id].off + size;
    rec[rest].size = rec[id].size - size;
    rec[rest].left_sum_size = 0;
    rec[id].size = size;
    table->root = rec_insert(table, table->root, rest);
    rec_refresh_path(table, table->root, recs(table)[id].off);
    table->unused += 1u;
    rec_free_push(table, rest);
    return true;
}

static void rec_merge_into(TextRecTable* table, U32 keep, U32 drop) {
    rec_free_unlink(table, drop);
    table->root = rec_remove(table, table->root, drop);
    recs(table)[keep].size += recs(table)[drop].size;
    rec_slot_free(table, drop);
    table->unused -= 1u;
    rec_refresh_path(table, table->root, recs(table)[keep].off);
}

static void rec_coalesce(TextRecTable* table, U32 id) {
    U32 prev = rec_prev(table, id);
    if (prev != text_rec_none_index() && recs(table)[prev].refcount == 0) {
        rec_merge_into(table, prev, id);
        id = prev;
    }
    U32 next = rec_next(table, id);
    if (next != text_rec_none_index() && recs(table)[next].refcount == 0) rec_merge_into(table, id, next);
}

TextRecId text_rec_none() {
    TextRecId id{};
    id.v = text_rec_none_index();
    return id;
}

bool text_rec_is_none(TextRecId id) {
    return id.v == text_rec_none_index();
}

TextRecId text_rec_alloc(ArcState* state, U64 size) {
    if (state == nullptr || size == 0) return text_rec_none();
    TextRecTable* table = &state->table;
    U32 id = rec_first_fit(table, size);
    if (id == text_rec_none_index()) {
        U64 need = state->size + size;
        if (!rec_grow_cover(state, need)) return text_rec_none();
        id = rec_first_fit(table, size);
        if (id == text_rec_none_index()) return text_rec_none();
    }
    rec_free_unlink(table, id);
    if (!rec_split(table, id, size)) {
        rec_free_push(table, id);
        return text_rec_none();
    }
    recs(table)[id].refcount = 1;
    table->unused -= 1u;
    table->used += 1u;
    return rec_id(table, id);
}

bool text_rec_retain(ArcState* state, TextRecId id) {
    if (state == nullptr) return false;
    U32 index = rec_live(&state->table, id);
    if (index == text_rec_none_index()) return false;
    recs(&state->table)[index].refcount += 1u;
    return true;
}

bool text_rec_release(ArcState* state, TextRecId id) {
    if (state == nullptr) return false;
    U32 index = rec_live(&state->table, id);
    if (index == text_rec_none_index()) return false;
    TextRecTable* table = &state->table;
    TextRec* rec = &recs(table)[index];
    rec->refcount -= 1u;
    if (rec->refcount != 0) return true;
    table->used -= 1u;
    table->unused += 1u;
    rec_free_push(table, index);
    rec_coalesce(table, index);
    return true;
}

U64 text_rec_off(TextRecId id) {
    return id.off;
}

U64 text_rec_size(ArcState* state, TextRecId id) {
    if (state == nullptr) return 0;
    U32 index = rec_live(&state->table, id);
    if (index == text_rec_none_index()) return 0;
    return recs(&state->table)[index].size;
}

U32 text_rec_refcount(ArcState* state, TextRecId id) {
    if (state == nullptr) return 0;
    U32 index = rec_live(&state->table, id);
    if (index == text_rec_none_index()) return 0;
    return recs(&state->table)[index].refcount;
}

U32 text_rec_read(ArcState* state, TextRecId id, U64 off, void* out, U32 out_size) {
    if (state == nullptr) return 0;
    U32 index = rec_live(&state->table, id);
    if (index == text_rec_none_index()) return 0;
    U64 size = recs(&state->table)[index].size;
    if (off >= size) return 0;
    U64 avail = size - off;
    U32 n = out_size;
    if ((U64)n > avail) n = (U32)avail;
    return textdoc_doc_store_read(state, id.off + off, out, n);
}

U32 text_rec_write(ArcState* state, TextRecId id, U64 off, const void* in, U32 in_size) {
    if (state == nullptr) return 0;
    U32 index = rec_live(&state->table, id);
    if (index == text_rec_none_index()) return 0;
    U64 size = recs(&state->table)[index].size;
    if (off >= size) return 0;
    U64 avail = size - off;
    U32 n = in_size;
    if ((U64)n > avail) n = (U32)avail;
    return textdoc_doc_store_write(state, id.off + off, in, n);
}

U32 text_rec_table_cap(ArcState* state) {
    return state == nullptr ? 0 : state->table.cap;
}

U32 text_rec_table_used(ArcState* state) {
    return state == nullptr ? 0 : state->table.used;
}

U32 text_rec_table_unused(ArcState* state) {
    return state == nullptr ? 0 : state->table.unused;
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

static bool rec_check_node(const TextRecTable* table, U32 id, U64* expect_off, U32* used, U32* unused, U32* free_seen, char* err, U32 err_cap) {
    if (id == text_rec_none_index()) return true;
    const TextRec* rec = recs(table);
    if (id >= table->slots) {
        err_set(err, err_cap, "record index");
        return false;
    }
    if (!rec_check_node(table, rec[id].left, expect_off, used, unused, free_seen, err, err_cap)) return false;
    if (rec[id].off != *expect_off) {
        err_set(err, err_cap, "record offset");
        return false;
    }
    if (rec[id].size == 0) {
        err_set(err, err_cap, "record size");
        return false;
    }
    if (rec[id].left_sum_size != rec_span(table, rec[id].left)) {
        err_set(err, err_cap, "left_sum_size");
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
    if (rec[id].refcount == 0) {
        *unused += 1u;
        U32 cur = table->free_head;
        bool found = false;
        while (cur != text_rec_none_index()) {
            if (cur == id) found = true;
            cur = rec[cur].next_free;
        }
        if (!found) {
            err_set(err, err_cap, "freepool");
            return false;
        }
        *free_seen += 1u;
        U32 prev = rec_prev(table, id);
        U32 next = rec_next(table, id);
        if (prev != text_rec_none_index() && rec[prev].refcount == 0) {
            err_set(err, err_cap, "adjacent unused");
            return false;
        }
        if (next != text_rec_none_index() && rec[next].refcount == 0) {
            err_set(err, err_cap, "adjacent unused");
            return false;
        }
    } else {
        *used += 1u;
    }
    *expect_off += rec[id].size;
    return rec_check_node(table, rec[id].right, expect_off, used, unused, free_seen, err, err_cap);
}

bool text_rec_table_check(ArcState* state, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    if (state == nullptr) {
        err_set(err, err_cap, "state");
        return false;
    }
    const TextRecTable* table = &state->table;
    if (table->root == text_rec_none_index()) {
        err_set(err, err_cap, "root");
        return false;
    }
    U64 expect_off = 0;
    U32 used = 0;
    U32 unused = 0;
    U32 free_seen = 0;
    if (!rec_check_node(table, table->root, &expect_off, &used, &unused, &free_seen, err, err_cap)) return false;
    if (expect_off != state->size) {
        err_set(err, err_cap, "cover");
        return false;
    }
    if (used != table->used || unused != table->unused || free_seen != table->unused) {
        err_set(err, err_cap, "counts");
        return false;
    }
    return true;
}

}
