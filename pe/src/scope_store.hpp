#pragma once
#include "pe/scope.hpp"

namespace pe {

struct ScopeStore {
    static U32 scope(ScopeId id) noexcept { return id.idx; }
    static U32 def(DefId id) noexcept { return id.idx; }
    static U32 use(UseId id) noexcept { return id.idx; }
    static U32 edge(EdgeId id) noexcept { return id.idx; }
    static U32 unit(UnitId id) noexcept { return id.idx; }
    static U32 target(DefTarget id) noexcept { return id.idx; }
    static ScopeId make_scope(U32 v) noexcept { return ScopeId(v); }
    static DefId make_def(U32 v) noexcept { return DefId(v); }
    static UseId make_use(U32 v) noexcept { return UseId(v); }
    static EdgeId make_edge(U32 v) noexcept { return EdgeId(v); }
    static UnitId make_unit(U32 v) noexcept { return UnitId(v); }
    static DefTarget make_target(U32 v) noexcept { return DefTarget(v); }
};

} // namespace pe
