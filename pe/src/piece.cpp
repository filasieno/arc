#include "pe/piece.hpp"
#include "piece_store.hpp"

namespace pe {

static_assert(sizeof(PieceTable) == sizeof(PieceTableLayout));
static_assert(alignof(PieceTable) == alignof(PieceTableLayout));

static Status piece_grow_nodes(PieceTable* table, U32 need) noexcept {
    if (need <= ptstore(table)->node_cap) return Status::Ok;
    U32 cap = ptstore(table)->node_cap == 0 ? 16u : ptstore(table)->node_cap;
    while (cap < need) cap *= 2u;
    PieceNode* next = static_cast<PieceNode*>(arena_alloc(ptstore(table)->arena, sizeof(PieceNode) * cap, alignof(PieceNode)));
    if (next == nullptr) return Status::Full;
    mem_set(next, 0, sizeof(PieceNode) * cap);
    for (U32 i = 0; i < ptstore(table)->node_count; ++i) next[i] = ptstore(table)->nodes[i];
    ptstore(table)->nodes = next;
    ptstore(table)->node_cap = cap;
    return Status::Ok;
}

static Status piece_grow_orig(PieceTable* table, U32 need) noexcept {
    if (need <= ptstore(table)->orig_len && ptstore(table)->orig != nullptr) return Status::Ok;
    U32 cap = ptstore(table)->orig_len == 0 ? 16u : ptstore(table)->orig_len;
    while (cap < need) cap *= 2u;
    Cell* next = static_cast<Cell*>(arena_alloc(ptstore(table)->arena, sizeof(Cell) * cap, alignof(Cell)));
    if (next == nullptr) return Status::Full;
    mem_set(next, 0, sizeof(Cell) * cap);
    for (U32 i = 0; i < ptstore(table)->orig_len; ++i) next[i] = ptstore(table)->orig[i];
    ptstore(table)->orig = next;
    return Status::Ok;
}

static Status piece_grow_add(PieceTable* table, U32 need) noexcept {
    if (need <= ptstore(table)->add_cap) return Status::Ok;
    U32 cap = ptstore(table)->add_cap == 0 ? 16u : ptstore(table)->add_cap;
    while (cap < need) cap *= 2u;
    Cell* next = static_cast<Cell*>(arena_alloc(ptstore(table)->arena, sizeof(Cell) * cap, alignof(Cell)));
    if (next == nullptr) return Status::Full;
    mem_set(next, 0, sizeof(Cell) * cap);
    for (U32 i = 0; i < ptstore(table)->add_len; ++i) next[i] = ptstore(table)->add[i];
    ptstore(table)->add = next;
    ptstore(table)->add_cap = cap;
    return Status::Ok;
}

static U32 piece_height(const PieceTable* table, U32 root) noexcept {
    if (root == id_none()) return 0;
    return ptstore(table)->nodes[root].height;
}

static U32 piece_span(const PieceTable* table, U32 root) noexcept {
    if (root == id_none()) return 0;
    return ptstore(table)->nodes[root].span;
}

static U32 piece_max(U32 a, U32 b) noexcept { return a > b ? a : b; }

static Status piece_make(PieceTable* table, Piece piece, U32 left, U32 right, U32* out) noexcept {
    if (piece_grow_nodes(table, ptstore(table)->node_count + 1u) != Status::Ok) return Status::Full;
    U32 id = ptstore(table)->node_count++;
    ptstore(table)->nodes[id].piece = piece;
    ptstore(table)->nodes[id].left = left;
    ptstore(table)->nodes[id].right = right;
    ptstore(table)->nodes[id].height = piece_max(piece_height(table, left), piece_height(table, right)) + 1u;
    ptstore(table)->nodes[id].span = piece_span(table, left) + piece.len + piece_span(table, right);
    *out = id;
    return Status::Ok;
}

static Status piece_join(PieceTable* table, U32 left, Piece piece, U32 right, U32* out) noexcept {
    if (piece.len == 0) {
        if (left == id_none()) {
            *out = right;
            return Status::Ok;
        }
        if (right == id_none()) {
            *out = left;
            return Status::Ok;
        }
    }
    U32 node = id_none();
    if (piece_make(table, piece, left, right, &node) != Status::Ok) return Status::Full;
    I32 bal = static_cast<I32>(piece_height(table, left)) - static_cast<I32>(piece_height(table, right));
    if (bal > 1) {
        PieceNode l = ptstore(table)->nodes[left];
        if (piece_height(table, l.left) >= piece_height(table, l.right)) {
            U32 new_right = id_none();
            if (piece_join(table, l.right, piece, right, &new_right) != Status::Ok) return Status::Full;
            return piece_make(table, l.piece, l.left, new_right, out);
        }
        PieceNode lr = ptstore(table)->nodes[l.right];
        U32 new_left = id_none();
        U32 new_right = id_none();
        if (piece_make(table, l.piece, l.left, lr.left, &new_left) != Status::Ok) return Status::Full;
        if (piece_join(table, lr.right, piece, right, &new_right) != Status::Ok) return Status::Full;
        return piece_make(table, lr.piece, new_left, new_right, out);
    }
    if (bal < -1) {
        PieceNode r = ptstore(table)->nodes[right];
        if (piece_height(table, r.right) >= piece_height(table, r.left)) {
            U32 new_left = id_none();
            if (piece_join(table, left, piece, r.left, &new_left) != Status::Ok) return Status::Full;
            return piece_make(table, r.piece, new_left, r.right, out);
        }
        PieceNode rl = ptstore(table)->nodes[r.left];
        U32 new_left = id_none();
        U32 new_right = id_none();
        if (piece_join(table, left, piece, rl.left, &new_left) != Status::Ok) return Status::Full;
        if (piece_make(table, r.piece, rl.right, r.right, &new_right) != Status::Ok) return Status::Full;
        return piece_make(table, rl.piece, new_left, new_right, out);
    }
    *out = node;
    return Status::Ok;
}

static Status piece_concat(PieceTable* table, U32 left, U32 right, U32* out) noexcept {
    if (left == id_none()) {
        *out = right;
        return Status::Ok;
    }
    if (right == id_none()) {
        *out = left;
        return Status::Ok;
    }
    PieceNode r = ptstore(table)->nodes[right];
    U32 joined_left = id_none();
    if (piece_concat(table, left, r.left, &joined_left) != Status::Ok) return Status::Full;
    return piece_join(table, joined_left, r.piece, r.right, out);
}

static Status piece_split(PieceTable* table, U32 root, U32 addr, U32* left, U32* right) noexcept {
    if (root == id_none()) {
        *left = id_none();
        *right = id_none();
        return Status::Ok;
    }
    PieceNode node = ptstore(table)->nodes[root];
    U32 left_span = piece_span(table, node.left);
    if (addr < left_span) {
        U32 l = id_none();
        U32 r = id_none();
        if (piece_split(table, node.left, addr, &l, &r) != Status::Ok) return Status::Full;
        *left = l;
        return piece_join(table, r, node.piece, node.right, right);
    }
    if (addr < left_span + node.piece.len) {
        U32 off = addr - left_span;
        Piece before = node.piece;
        before.len = off;
        Piece after = node.piece;
        after.start += off;
        after.len = node.piece.len - off;
        if (before.len == 0) *left = node.left;
        else if (piece_join(table, node.left, before, id_none(), left) != Status::Ok) return Status::Full;
        if (after.len == 0) *right = node.right;
        else if (piece_join(table, id_none(), after, node.right, right) != Status::Ok) return Status::Full;
        return Status::Ok;
    }
    U32 l = id_none();
    U32 r = id_none();
    if (piece_split(table, node.right, addr - left_span - node.piece.len, &l, &r) != Status::Ok) return Status::Full;
    if (piece_join(table, node.left, node.piece, l, left) != Status::Ok) return Status::Full;
    *right = r;
    return Status::Ok;
}

static Cell piece_cell(const PieceTable* table, Piece piece, U32 off) noexcept {
    if (piece.buf == static_cast<U8>(PieceBuf::Orig)) return ptstore(table)->orig[piece.start + off];
    return ptstore(table)->add[piece.start + off];
}

Status piece_init(PieceTable* table, Arena* arena) noexcept {
    if (table == nullptr || arena == nullptr) return Status::BadArg;
    mem_set(table, 0, sizeof(PieceTable));
    ptstore(table)->arena = arena;
    ptstore(table)->root = id_none();
    return Status::Ok;
}

static U32 piece_length_raw(const PieceTable* table, U32 root) noexcept { return piece_span(table, root); }

static Status piece_get_raw(const PieceTable* table, U32 root, U32 addr, Cell* out) noexcept {
    if (table == nullptr || out == nullptr) return Status::BadArg;
    while (root != id_none()) {
        PieceNode node = ptstore(table)->nodes[root];
        U32 left_span = piece_span(table, node.left);
        if (addr < left_span) {
            root = node.left;
            continue;
        }
        if (addr < left_span + node.piece.len) {
            *out = piece_cell(table, node.piece, addr - left_span);
            return Status::Ok;
        }
        addr -= left_span + node.piece.len;
        root = node.right;
    }
    return Status::NotFound;
}

static Status piece_append_cell(PieceTable* table, Cell value, Piece* piece) noexcept {
    if (piece_grow_add(table, ptstore(table)->add_len + 1u) != Status::Ok) return Status::Full;
    piece->buf = static_cast<U8>(PieceBuf::Add);
    piece->start = ptstore(table)->add_len;
    piece->len = 1;
    ptstore(table)->add[ptstore(table)->add_len++] = value;
    return Status::Ok;
}

static Status piece_set_raw(PieceTable* table, U32 root, U32 addr, Cell value, U32* next_root) noexcept {
    if (table == nullptr || next_root == nullptr) return Status::BadArg;
    if (addr >= piece_span(table, root)) return Status::NotFound;
    U32 left = id_none();
    U32 rest = id_none();
    U32 mid = id_none();
    U32 right = id_none();
    if (piece_split(table, root, addr, &left, &rest) != Status::Ok) return Status::Full;
    if (piece_split(table, rest, 1, &mid, &right) != Status::Ok) return Status::Full;
    Piece piece{};
    if (piece_append_cell(table, value, &piece) != Status::Ok) return Status::Full;
    U32 with_left = id_none();
    if (piece_join(table, left, piece, id_none(), &with_left) != Status::Ok) return Status::Full;
    return piece_concat(table, with_left, right, next_root);
}

static Status piece_push_raw(PieceTable* table, U32 root, Cell value, U32* next_root, U32* addr) noexcept {
    if (table == nullptr || next_root == nullptr || addr == nullptr) return Status::BadArg;
    Piece piece{};
    if (piece_append_cell(table, value, &piece) != Status::Ok) return Status::Full;
    *addr = piece_span(table, root);
    return piece_join(table, root, piece, id_none(), next_root);
}

static Status piece_rebuild_raw(PieceTable* table, const Cell* cells, U32 count, U32* root) noexcept {
    if (table == nullptr || root == nullptr || (cells == nullptr && count != 0)) return Status::BadArg;
    if (piece_grow_orig(table, count + 1u) != Status::Ok) return Status::Full;
    for (U32 i = 0; i < count; ++i) ptstore(table)->orig[i] = cells[i];
    ptstore(table)->orig_len = count;
    ptstore(table)->add_len = 0;
    ptstore(table)->node_count = 0;
    ptstore(table)->length = count;
    if (count == 0) {
        *root = id_none();
        ptstore(table)->root = id_none();
        return Status::Ok;
    }
    Piece piece{};
    piece.buf = static_cast<U8>(PieceBuf::Orig);
    piece.start = 0;
    piece.len = count;
    U32 next = id_none();
    if (piece_make(table, piece, id_none(), id_none(), &next) != Status::Ok) return Status::Full;
    ptstore(table)->root = next;
    *root = next;
    return Status::Ok;
}

Status piece_load_text(PieceTable* table, const Char* text, U32 len) noexcept {
    if (table == nullptr || (text == nullptr && len != 0)) return Status::BadArg;
    U32 start = ptstore(table)->orig_len;
    if (piece_grow_orig(table, start + len + 1u) != Status::Ok) return Status::Full;
    for (U32 i = 0; i < len; ++i) {
        ptstore(table)->orig[start + i].data = static_cast<U8>(text[i]);
        ptstore(table)->orig[start + i].kind = 0;
    }
    ptstore(table)->orig[start + len].data = 0;
    ptstore(table)->orig[start + len].kind = 0;
    ptstore(table)->orig_len = start + len;
    if (len == 0) {
        ptstore(table)->root = id_none();
        ptstore(table)->length = 0;
        return Status::Ok;
    }
    Piece piece{};
    piece.buf = static_cast<U8>(PieceBuf::Orig);
    piece.start = start;
    piece.len = len;
    U32 root = id_none();
    if (piece_make(table, piece, id_none(), id_none(), &root) != Status::Ok) return Status::Full;
    ptstore(table)->root = root;
    ptstore(table)->length = len;
    return Status::Ok;
}

static Status piece_append_text_raw(PieceTable* table, U32 root, const Char* text, U32 len, U32* next_root) noexcept {
    if (table == nullptr || next_root == nullptr || (text == nullptr && len != 0)) return Status::BadArg;
    U32 cur = root;
    for (U32 i = 0; i < len; ++i) {
        Cell cell{};
        cell.data = static_cast<U8>(text[i]);
        U32 addr = 0;
        U32 next = id_none();
        if (piece_push_raw(table, cur, cell, &next, &addr) != Status::Ok) return Status::Full;
        cur = next;
    }
    *next_root = cur;
    ptstore(table)->root = cur;
    ptstore(table)->length = piece_span(table, cur);
    return Status::Ok;
}

static Status piece_flatten_text_raw(const PieceTable* table, U32 root, Char* out, U32 cap, U32* len) noexcept {
    if (table == nullptr || out == nullptr || len == nullptr) return Status::BadArg;
    U32 n = piece_span(table, root);
    if (n + 1u > cap) return Status::Full;
    for (U32 i = 0; i < n; ++i) {
        Cell cell{};
        if (piece_get_raw(table, root, i, &cell) != Status::Ok) return Status::NotFound;
        out[i] = static_cast<Char>(cell.data);
    }
    out[n] = 0;
    *len = n;
    return Status::Ok;
}

U32 piece_length(const PieceTable* table, PieceRoot root) noexcept { return piece_length_raw(table, piece_root_idx(root)); }
PieceAddr piece_store_end(const PieceTable* table, PieceRoot root) noexcept { return piece_addr_from_idx(piece_length(table, root)); }
Status piece_get(const PieceTable* table, PieceRoot root, PieceAddr addr, Cell* out) noexcept { return piece_get_raw(table, piece_root_idx(root), piece_addr_idx(addr), out); }
Status piece_set(PieceTable* table, PieceRoot root, PieceAddr addr, Cell value, PieceRoot* next_root) noexcept {
    U32 next = id_none();
    Status st = piece_set_raw(table, piece_root_idx(root), piece_addr_idx(addr), value, &next);
    if (st == Status::Ok && next_root != nullptr) *next_root = piece_root_from_idx(next);
    return st;
}
Status piece_push(PieceTable* table, PieceRoot root, Cell value, PieceRoot* next_root, PieceAddr* addr) noexcept {
    U32 next = id_none();
    U32 at = 0;
    Status st = piece_push_raw(table, piece_root_idx(root), value, &next, &at);
    if (st == Status::Ok && next_root != nullptr) *next_root = piece_root_from_idx(next);
    if (st == Status::Ok && addr != nullptr) *addr = piece_addr_from_idx(at);
    return st;
}
Status piece_rebuild(PieceTable* table, const Cell* cells, U32 count, PieceRoot* root) noexcept {
    U32 next = id_none();
    Status st = piece_rebuild_raw(table, cells, count, &next);
    if (st == Status::Ok && root != nullptr) *root = piece_root_from_idx(next);
    return st;
}
Status piece_append_text(PieceTable* table, PieceRoot root, const Char* text, U32 len, PieceRoot* next_root) noexcept {
    U32 next = id_none();
    Status st = piece_append_text_raw(table, piece_root_idx(root), text, len, &next);
    if (st == Status::Ok && next_root != nullptr) *next_root = piece_root_from_idx(next);
    return st;
}
Status piece_flatten_text(const PieceTable* table, PieceRoot root, Char* out, U32 cap, U32* len) noexcept { return piece_flatten_text_raw(table, piece_root_idx(root), out, cap, len); }
Bool piece_root_none(PieceRoot id) noexcept { return piece_root_idx(id) == id_none(); }
Bool piece_addr_none(PieceAddr id) noexcept { return piece_addr_idx(id) == id_none(); }
PieceRoot piece_table_root(const PieceTable* table) noexcept { return table == nullptr ? PieceRoot{} : piece_root_from_idx(ptstore(table)->root); }
PieceAddr piece_addr_begin() noexcept { return piece_addr_from_idx(0); }
PieceAddr piece_addr_add(PieceAddr addr, U32 n) noexcept { return piece_addr_from_idx(piece_addr_idx(addr) + n); }
PieceAddr piece_addr_from_payload(I64 value) noexcept { return value < 0 ? PieceAddr{} : piece_addr_from_idx(static_cast<U32>(value)); }
I64 piece_addr_payload(PieceAddr addr) noexcept { return piece_addr_none(addr) ? -1 : static_cast<I64>(piece_addr_idx(addr)); }
Bool operator==(PieceRoot a, PieceRoot b) noexcept { return piece_root_idx(a) == piece_root_idx(b); }
Bool operator!=(PieceRoot a, PieceRoot b) noexcept { return piece_root_idx(a) != piece_root_idx(b); }
Bool operator==(PieceAddr a, PieceAddr b) noexcept { return piece_addr_idx(a) == piece_addr_idx(b); }
Bool operator!=(PieceAddr a, PieceAddr b) noexcept { return piece_addr_idx(a) != piece_addr_idx(b); }

} // namespace pe
