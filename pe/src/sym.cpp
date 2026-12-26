#include "pe/sym.hpp"
#include "sym_store.hpp"

namespace pe {

static_assert(sizeof(SymTab) == sizeof(SymTabLayout));
static_assert(alignof(SymTab) == alignof(SymTabLayout));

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

SymId sym_from_off(U32 off) noexcept { return sym_make(off); }

U32 name_key(SymId id) noexcept { return sym_off(id); }

Status sym_init(SymTab* tab, Arena* arena) noexcept {
    if (tab == nullptr || arena == nullptr) return Status::BadArg;
    mem_set(tab, 0, sizeof(SymTab));
    symstore(tab)->arena = arena;
    symstore(tab)->buf_cap = 256;
    symstore(tab)->buf = static_cast<Char*>(arena_alloc(arena, symstore(tab)->buf_cap, 1));
    if (symstore(tab)->buf == nullptr) return Status::Full;
    symstore(tab)->prefix = 8u;
    symstore(tab)->buf_len = symstore(tab)->prefix;
    return Status::Ok;
}

static Status ensure_buf(SymTab* tab, U32 need) noexcept {
    if (symstore(tab)->buf_len + need <= symstore(tab)->buf_cap) return Status::Ok;
    U32 cap = symstore(tab)->buf_cap == 0 ? 256u : symstore(tab)->buf_cap;
    while (symstore(tab)->buf_len + need > cap) cap *= 2u;
    Char* next = static_cast<Char*>(arena_alloc(symstore(tab)->arena, cap, 1));
    if (next == nullptr) return Status::Full;
    mem_copy(next, symstore(tab)->buf, symstore(tab)->buf_len);
    symstore(tab)->buf = next;
    symstore(tab)->buf_cap = cap;
    return Status::Ok;
}

static Status ensure_ids(SymTab* tab) noexcept {
    if (symstore(tab)->sym_count < symstore(tab)->sym_cap) return Status::Ok;
    U32 cap = next_cap(symstore(tab)->sym_cap);
    if (grow_bytes(symstore(tab)->arena, reinterpret_cast<Void**>(&symstore(tab)->id), sizeof(SymId), symstore(tab)->sym_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(symstore(tab)->arena, reinterpret_cast<Void**>(&symstore(tab)->id_hash), sizeof(U32), symstore(tab)->sym_cap, cap) != Status::Ok) return Status::Full;
    symstore(tab)->sym_cap = cap;
    return Status::Ok;
}

static U32 map_probe(const SymTab* tab, U32 hash, const Char* text, U32 len, Bool* hit) noexcept {
    *hit = false;
    if (symstore(tab)->map_cap == 0) return id_none();
    U32 mask = symstore(tab)->map_cap - 1u;
    U32 slot = hash & mask;
    for (U32 n = 0; n < symstore(tab)->map_cap; ++n) {
        U32 dense = symstore(tab)->map[slot];
        if (dense == id_none()) return slot;
        SymId id = symstore(tab)->id[dense];
        if (symstore(tab)->id_hash[dense] == hash && sym_len(tab, id) == len && mem_eq(sym_text(tab, id), len, text, len)) {
            *hit = true;
            return slot;
        }
        slot = (slot + 1u) & mask;
    }
    return id_none();
}

static Status map_grow(SymTab* tab) noexcept {
    U32 cap = symstore(tab)->map_cap == 0 ? 16u : symstore(tab)->map_cap * 2u;
    U32* next = static_cast<U32*>(arena_alloc(symstore(tab)->arena, sizeof(U32) * cap, 4));
    if (next == nullptr) return Status::Full;
    for (U32 i = 0; i < cap; ++i) next[i] = id_none();
    symstore(tab)->map = next;
    symstore(tab)->map_cap = cap;
    symstore(tab)->map_count = 0;
    U32 mask = cap - 1u;
    for (U32 dense = 0; dense < symstore(tab)->sym_count; ++dense) {
        U32 hash = symstore(tab)->id_hash[dense];
        U32 slot = hash & mask;
        while (symstore(tab)->map[slot] != id_none()) slot = (slot + 1u) & mask;
        symstore(tab)->map[slot] = dense;
        store_u32(symstore(tab)->buf, sym_off(symstore(tab)->id[dense]) - symstore(tab)->prefix, slot);
        symstore(tab)->map_count += 1;
    }
    return Status::Ok;
}

const Char* sym_text(const SymTab* tab, SymId id) noexcept {
    if (tab == nullptr || sym_off(id) == id_none() || sym_off(id) < symstore(tab)->prefix || sym_off(id) >= symstore(tab)->buf_len) return "";
    return symstore(tab)->buf + sym_off(id);
}

U32 sym_len(const SymTab* tab, SymId id) noexcept {
    if (tab == nullptr || sym_off(id) == id_none() || sym_off(id) < symstore(tab)->prefix || sym_off(id) >= symstore(tab)->buf_len) return 0;
    return load_u32(symstore(tab)->buf, sym_off(id) - 4u);
}

Bool sym_is(const SymTab* tab, SymId id, const Char* text, U32 len) noexcept {
    if (text == nullptr) return false;
    return sym_len(tab, id) == len && mem_eq(sym_text(tab, id), len, text, len);
}

U32 sym_index(const SymTab* tab, SymId id) noexcept {
    if (tab == nullptr || sym_off(id) == id_none() || sym_off(id) < symstore(tab)->prefix || sym_off(id) >= symstore(tab)->buf_len) return id_none();
    U32 slot = load_u32(symstore(tab)->buf, sym_off(id) - symstore(tab)->prefix);
    if (slot >= symstore(tab)->map_cap) return id_none();
    U32 dense = symstore(tab)->map[slot];
    if (dense >= symstore(tab)->sym_count || sym_off(symstore(tab)->id[dense]) != sym_off(id)) return id_none();
    return dense;
}

SymId sym_find(const SymTab* tab, const Char* text, U32 len) noexcept {
    if (tab == nullptr || text == nullptr) return SymId{};
    if (symstore(tab)->map_cap == 0) return SymId{};
    Bool hit = false;
    U32 slot = map_probe(tab, hash_bytes(text, len), text, len, &hit);
    if (!hit || slot == id_none()) return SymId{};
    return symstore(tab)->id[symstore(tab)->map[slot]];
}

SymId sym_intern(SymTab* tab, const Char* text, U32 len) noexcept {
    if (tab == nullptr || text == nullptr) return SymId{};
    SymId found = sym_find(tab, text, len);
    if (!sym_none(found)) return found;
    if (symstore(tab)->map_cap == 0 || (symstore(tab)->map_count + 1u) * 10u >= symstore(tab)->map_cap * 7u) {
        if (map_grow(tab) != Status::Ok) return SymId{};
    }
    if (ensure_ids(tab) != Status::Ok) return SymId{};
    if (ensure_buf(tab, symstore(tab)->prefix + len) != Status::Ok) return SymId{};
    U32 hash = hash_bytes(text, len);
    Bool hit = false;
    U32 slot = map_probe(tab, hash, text, len, &hit);
    if (slot == id_none() || hit) return hit ? found : SymId{};
    U32 rec = symstore(tab)->buf_len;
    store_u32(symstore(tab)->buf, rec, slot);
    store_u32(symstore(tab)->buf, rec + 4u, len);
    mem_copy(symstore(tab)->buf + rec + symstore(tab)->prefix, text, len);
    symstore(tab)->buf_len += symstore(tab)->prefix + len;
    U32 dense = symstore(tab)->sym_count++;
    symstore(tab)->id[dense] = sym_make(rec + symstore(tab)->prefix);
    symstore(tab)->id_hash[dense] = hash;
    symstore(tab)->map[slot] = dense;
    symstore(tab)->map_count += 1;
    return symstore(tab)->id[dense];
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

SymId sym_first(const SymTab* tab) noexcept { return tab == nullptr || symstore(tab)->sym_count == 0 ? SymId{} : symstore(tab)->id[0]; }

SymId sym_next(const SymTab* tab, SymId id) noexcept {
    U32 dense = sym_index(tab, id);
    if (tab == nullptr || dense == id_none() || dense + 1u >= symstore(tab)->sym_count) return SymId{};
    return symstore(tab)->id[dense + 1u];
}

Status sym_col_init(U8** col, Arena* arena, const SymTab* tab) noexcept {
    if (col == nullptr || arena == nullptr || tab == nullptr) return Status::BadArg;
    U32 n = symstore(tab)->sym_count + 1u;
    U8* out = static_cast<U8*>(arena_alloc(arena, n, 1));
    if (out == nullptr) return Status::Full;
    *col = out;
    return Status::Ok;
}

U8 sym_col_get(const SymTab* tab, const U8* col, SymId id) noexcept {
    U32 dense = sym_index(tab, id);
    if (col == nullptr || dense == id_none()) return 0;
    return col[dense];
}

Void sym_col_set(const SymTab* tab, U8* col, SymId id, U8 value) noexcept {
    U32 dense = sym_index(tab, id);
    if (col == nullptr || dense == id_none()) return;
    col[dense] = value;
}

} // namespace pe
