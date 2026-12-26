#pragma once
#include "pe/sym.hpp"

namespace pe {

struct SymTabLayout {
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

inline SymTabLayout* symstore(SymTab* tab) noexcept { return reinterpret_cast<SymTabLayout*>(tab); }
inline const SymTabLayout* symstore(const SymTab* tab) noexcept { return reinterpret_cast<const SymTabLayout*>(tab); }

} // namespace pe
