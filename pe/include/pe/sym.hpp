#pragma once

#include "pe/mem.hpp"
#include "pe/types.hpp"

namespace pe {

struct SymId {
    U32 off;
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
};

inline constexpr SymId kNoSym{0xffffffffu};
inline Bool operator==(SymId a, SymId b) noexcept { return a.off == b.off; }
inline Bool operator!=(SymId a, SymId b) noexcept { return a.off != b.off; }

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
U32 name_avl_key(SymId id) noexcept;

} // namespace pe
