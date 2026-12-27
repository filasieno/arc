#include "pe/sym.hpp"
#include "sym_store.hpp"

namespace pe {


static Status grow_bytes(Arena* arena, Void** ptr, U32 elem, U32 old_cap, U32 new_cap) noexcept {
    Void* next = arena_alloc(arena, static_cast<Size>(elem) * new_cap, 8);
    if (next == nullptr) return Status::Full;
    mem_set(next, 0, static_cast<Size>(elem) * new_cap);
    if (*ptr != nullptr && old_cap != 0) mem_copy(next, *ptr, static_cast<Size>(elem) * old_cap);
    *ptr = next;
    return Status::Ok;
}

static U32 next_cap(U32 cap) noexcept { return cap == 0 ? 8u : cap * 2u; }

static U32 hash_bytes(const Char* text, U32 len) noexcept {
    U32 h = 2166136261u;
    for (U32 i = 0; i < len; ++i) {
        h ^= static_cast<U8>(text[i]);
        h *= 16777619u;
    }
    if (h == 0) h = 1;
    return h;
}

static U32 load_u32(const Char* buf, U32 off) noexcept {
    U32 v = 0;
    mem_copy(&v, buf + off, 4);
    return v;
}

static Void store_u32(Char* buf, U32 off, U32 v) noexcept { mem_copy(buf + off, &v, 4); }

Bool operator==(SymId a, SymId b) noexcept { return sym_off(a) == sym_off(b); }

Bool operator!=(SymId a, SymId b) noexcept { return sym_off(a) != sym_off(b); }

Bool sym_eq(SymId a, SymId b) noexcept { return a == b; }

Bool sym_none(SymId id) noexcept { return sym_off(id) == id_none(); }

Bool sym_lt(SymId a, SymId b) noexcept { return sym_off(a) < sym_off(b); }

SymTab* sym_alloc(Arena* arena) noexcept {
    if (arena == nullptr) return nullptr;
    return static_cast<SymTab*>(arena_alloc(arena, sizeof(SymTab), alignof(SymTab)));
}

Status sym_init(SymTab* tab, Arena* arena) noexcept {
    if (tab == nullptr || arena == nullptr) return Status::BadArg;
    mem_set(tab, 0, sizeof(SymTab));
    tab->arena = arena;
    tab->buf_cap = 256;
    tab->buf = static_cast<Char*>(arena_alloc(arena, tab->buf_cap, 1));
    if (tab->buf == nullptr) return Status::Full;
    tab->prefix = 8u;
    tab->buf_len = tab->prefix;
    return Status::Ok;
}

static Status ensure_buf(SymTab* tab, U32 need) noexcept {
    if (tab->buf_len + need <= tab->buf_cap) return Status::Ok;
    U32 cap = tab->buf_cap == 0 ? 256u : tab->buf_cap;
    while (tab->buf_len + need > cap) cap *= 2u;
    Char* next = static_cast<Char*>(arena_alloc(tab->arena, cap, 1));
    if (next == nullptr) return Status::Full;
    mem_copy(next, tab->buf, tab->buf_len);
    tab->buf = next;
    tab->buf_cap = cap;
    return Status::Ok;
}

static Status ensure_ids(SymTab* tab) noexcept {
    if (tab->sym_count < tab->sym_cap) return Status::Ok;
    U32 cap = next_cap(tab->sym_cap);
    if (grow_bytes(tab->arena, reinterpret_cast<Void**>(&tab->id), sizeof(SymId), tab->sym_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(tab->arena, reinterpret_cast<Void**>(&tab->id_hash), sizeof(U32), tab->sym_cap, cap) != Status::Ok) return Status::Full;
    tab->sym_cap = cap;
    return Status::Ok;
}

static U32 map_probe(const SymTab* tab, U32 hash, const Char* text, U32 len, Bool* hit) noexcept {
    *hit = false;
    if (tab->map_cap == 0) return id_none();
    U32 mask = tab->map_cap - 1u;
    U32 slot = hash & mask;
    for (U32 n = 0; n < tab->map_cap; ++n) {
        U32 dense = tab->map[slot];
        if (dense == id_none()) return slot;
        SymId id = tab->id[dense];
        if (tab->id_hash[dense] == hash && sym_len(tab, id) == len && mem_eq(sym_text(tab, id), len, text, len)) {
            *hit = true;
            return slot;
        }
        slot = (slot + 1u) & mask;
    }
    return id_none();
}

static Status map_grow(SymTab* tab) noexcept {
    U32 cap = tab->map_cap == 0 ? 16u : tab->map_cap * 2u;
    U32* next = static_cast<U32*>(arena_alloc(tab->arena, sizeof(U32) * cap, 4));
    if (next == nullptr) return Status::Full;
    for (U32 i = 0; i < cap; ++i) next[i] = id_none();
    tab->map = next;
    tab->map_cap = cap;
    tab->map_count = 0;
    U32 mask = cap - 1u;
    for (U32 dense = 0; dense < tab->sym_count; ++dense) {
        U32 hash = tab->id_hash[dense];
        U32 slot = hash & mask;
        while (tab->map[slot] != id_none()) slot = (slot + 1u) & mask;
        tab->map[slot] = dense;
        store_u32(tab->buf, sym_off(tab->id[dense]) - tab->prefix, slot);
        tab->map_count += 1;
    }
    return Status::Ok;
}

const Char* sym_text(const SymTab* tab, SymId id) noexcept {
    if (tab == nullptr || sym_off(id) == id_none() || sym_off(id) < tab->prefix || sym_off(id) >= tab->buf_len) return "";
    return tab->buf + sym_off(id);
}

U32 sym_len(const SymTab* tab, SymId id) noexcept {
    if (tab == nullptr || sym_off(id) == id_none() || sym_off(id) < tab->prefix || sym_off(id) >= tab->buf_len) return 0;
    return load_u32(tab->buf, sym_off(id) - 4u);
}

Bool sym_is(const SymTab* tab, SymId id, const Char* text, U32 len) noexcept {
    if (text == nullptr) return false;
    return sym_len(tab, id) == len && mem_eq(sym_text(tab, id), len, text, len);
}

static U32 sym_index(const SymTab* tab, SymId id) noexcept {
    if (tab == nullptr || sym_off(id) == id_none() || sym_off(id) < tab->prefix || sym_off(id) >= tab->buf_len) return id_none();
    U32 slot = load_u32(tab->buf, sym_off(id) - tab->prefix);
    if (slot >= tab->map_cap) return id_none();
    U32 dense = tab->map[slot];
    if (dense >= tab->sym_count || sym_off(tab->id[dense]) != sym_off(id)) return id_none();
    return dense;
}

SymId sym_find(const SymTab* tab, const Char* text, U32 len) noexcept {
    if (tab == nullptr || text == nullptr) return SymId{};
    if (tab->map_cap == 0) return SymId{};
    Bool hit = false;
    U32 slot = map_probe(tab, hash_bytes(text, len), text, len, &hit);
    if (!hit || slot == id_none()) return SymId{};
    return tab->id[tab->map[slot]];
}

SymId sym_intern(SymTab* tab, const Char* text, U32 len) noexcept {
    if (tab == nullptr || text == nullptr) return SymId{};
    SymId found = sym_find(tab, text, len);
    if (!sym_none(found)) return found;
    if (tab->map_cap == 0 || (tab->map_count + 1u) * 10u >= tab->map_cap * 7u) {
        if (map_grow(tab) != Status::Ok) return SymId{};
    }
    if (ensure_ids(tab) != Status::Ok) return SymId{};
    if (ensure_buf(tab, tab->prefix + len) != Status::Ok) return SymId{};
    U32 hash = hash_bytes(text, len);
    Bool hit = false;
    U32 slot = map_probe(tab, hash, text, len, &hit);
    if (slot == id_none() || hit) return hit ? found : SymId{};
    U32 rec = tab->buf_len;
    store_u32(tab->buf, rec, slot);
    store_u32(tab->buf, rec + 4u, len);
    mem_copy(tab->buf + rec + tab->prefix, text, len);
    tab->buf_len += tab->prefix + len;
    U32 dense = tab->sym_count++;
    tab->id[dense] = sym_make(rec + tab->prefix);
    tab->id_hash[dense] = hash;
    tab->map[slot] = dense;
    tab->map_count += 1;
    return tab->id[dense];
}

SymId sym_intern_created(SymTab* tab, const Char* text, U32 len, Bool* created) noexcept {
    if (created != nullptr) *created = false;
    if (tab == nullptr || text == nullptr) return SymId{};
    SymId found = sym_find(tab, text, len);
    if (!sym_none(found)) return found;
    SymId id = sym_intern(tab, text, len);
    if (created != nullptr) *created = !sym_none(id);
    return id;
}

SymId sym_first(const SymTab* tab) noexcept { return tab == nullptr || tab->sym_count == 0 ? SymId{} : tab->id[0]; }

SymId sym_next(const SymTab* tab, SymId id) noexcept {
    U32 dense = sym_index(tab, id);
    if (tab == nullptr || dense == id_none() || dense + 1u >= tab->sym_count) return SymId{};
    return tab->id[dense + 1u];
}

SymCol* sym_col_alloc(Arena* arena, const SymTab* tab) noexcept {
    if (arena == nullptr || tab == nullptr) return nullptr;
    SymCol* col = static_cast<SymCol*>(arena_alloc(arena, sizeof(SymCol), alignof(SymCol)));
    if (col == nullptr) return nullptr;
    U32 n = tab->sym_count + 1u;
    U8* out = static_cast<U8*>(arena_alloc(arena, n, 1));
    if (out == nullptr) return nullptr;
    col->tab = tab;
    col->bytes = out;
    col->count = n;
    return col;
}

U8 sym_col_get(const SymCol* col, SymId id) noexcept {
    if (col == nullptr || col->tab == nullptr || col->bytes == nullptr) return 0;
    U32 dense = sym_index(col->tab, id);
    if (dense == id_none() || dense >= col->count) return 0;
    return col->bytes[dense];
}

Void sym_col_set(SymCol* col, SymId id, U8 value) noexcept {
    if (col == nullptr || col->tab == nullptr || col->bytes == nullptr) return;
    U32 dense = sym_index(col->tab, id);
    if (dense == id_none() || dense >= col->count) return;
    col->bytes[dense] = value;
}

} // namespace pe
