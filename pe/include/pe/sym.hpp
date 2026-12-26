#pragma once

#include "pe/mem.hpp"
#include "pe/types.hpp"

namespace pe {

struct SymId {
private:
    U32 off;
    constexpr explicit SymId(U32 v) : off(v) {}
    friend U32 sym_off(SymId id) noexcept;
    friend SymId sym_make(U32 off) noexcept;
public:
    constexpr SymId() : off(id_none()) {}
};

struct SymTab {
    Arena* arena;
    Char* buf;
    U32 buf_len;
    U32 buf_cap;
    U32* map;
    U32 map_cap;
    U32 map_count;
    SymId* id;
    U32* id_hash;
    U32 sym_count;
    U32 sym_cap;
    U32 prefix;
};

Bool operator==(SymId a, SymId b) noexcept;
Bool operator!=(SymId a, SymId b) noexcept;

Status sym_init(SymTab* tab, Arena* arena) noexcept;
SymId sym_intern(SymTab* tab, const Char* text, U32 len) noexcept;
SymId sym_find(const SymTab* tab, const Char* text, U32 len) noexcept;
const Char* sym_text(const SymTab* tab, SymId id) noexcept;
U32 sym_len(const SymTab* tab, SymId id) noexcept;
U32 sym_index(const SymTab* tab, SymId id) noexcept;
Bool sym_is(const SymTab* tab, SymId id, const Char* text, U32 len) noexcept;
Bool sym_eq(SymId a, SymId b) noexcept;
Bool sym_none(SymId id) noexcept;
SymId sym_from_off(U32 off) noexcept;
U32 name_key(SymId id) noexcept;
SymId sym_intern_created(SymTab* tab, const Char* text, U32 len, Bool* created) noexcept;
SymId sym_first(const SymTab* tab) noexcept;
SymId sym_next(const SymTab* tab, SymId id) noexcept;
Status sym_col_init(U8** col, Arena* arena, const SymTab* tab) noexcept;
U8 sym_col_get(const SymTab* tab, const U8* col, SymId id) noexcept;
Void sym_col_set(const SymTab* tab, U8* col, SymId id, U8 value) noexcept;

} // namespace pe
