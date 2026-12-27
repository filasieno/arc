#pragma once
#include "pe/sym.hpp"
#include "id_none.hpp"

namespace pe {

struct SymCol {
    const SymTab* tab;
    U8* bytes;
    U32 count;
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

U32 sym_off(SymId id) noexcept;
SymId sym_make(U32 off) noexcept;

inline U32 sym_off(SymId id) noexcept { return id.off; }
inline SymId sym_make(U32 off) noexcept { return SymId(off); }


} // namespace pe
