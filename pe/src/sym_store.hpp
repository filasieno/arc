#pragma once
#include "pe/sym.hpp"

namespace pe {

U32 sym_off(SymId id) noexcept;
SymId sym_make(U32 off) noexcept;

inline U32 sym_off(SymId id) noexcept { return id.off; }
inline SymId sym_make(U32 off) noexcept { return SymId(off); }

} // namespace pe
