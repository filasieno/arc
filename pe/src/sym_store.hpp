#pragma once
#include "pe/sym.hpp"

namespace pe {

struct SymStore {
    static U32 off(SymId id) noexcept { return id.off; }
    static SymId make(U32 off) noexcept { return SymId(off); }
};

} // namespace pe
