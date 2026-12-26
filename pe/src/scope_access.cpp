#include "scope_store.hpp"
#include "ast_store.hpp"

namespace pe {

Bool scope_none(ScopeId id) noexcept { return ScopeStore::scope(id) == id_none(); }
Bool def_none(DefId id) noexcept { return ScopeStore::def(id) == id_none(); }
Bool use_none(UseId id) noexcept { return ScopeStore::use(id) == id_none(); }
Bool edge_none(EdgeId id) noexcept { return ScopeStore::edge(id) == id_none(); }
Bool unit_none(UnitId id) noexcept { return ScopeStore::unit(id) == id_none(); }
Bool operator==(ScopeId a, ScopeId b) noexcept { return ScopeStore::scope(a) == ScopeStore::scope(b); }
Bool operator!=(ScopeId a, ScopeId b) noexcept { return ScopeStore::scope(a) != ScopeStore::scope(b); }
Bool operator==(DefId a, DefId b) noexcept { return ScopeStore::def(a) == ScopeStore::def(b); }
Bool operator!=(DefId a, DefId b) noexcept { return ScopeStore::def(a) != ScopeStore::def(b); }
Bool operator==(UseId a, UseId b) noexcept { return ScopeStore::use(a) == ScopeStore::use(b); }
Bool operator!=(UseId a, UseId b) noexcept { return ScopeStore::use(a) != ScopeStore::use(b); }
DefTarget def_target_stmt(AstStmtId id) noexcept { return ScopeStore::make_target(AstStore::stmt(id)); }
DefTarget def_target_param(AstParamId id) noexcept { return ScopeStore::make_target(AstStore::param(id)); }
DefTarget def_target_slot(AstSlotId id) noexcept { return ScopeStore::make_target(AstStore::slot(id)); }
DefTarget def_target_class(AstClassId id) noexcept { return ScopeStore::make_target(AstStore::cls(id)); }
DefTarget def_target_routine(AstRoutineId id) noexcept { return ScopeStore::make_target(AstStore::routine(id)); }
DefTarget def_target_sprite(AstSpriteId id) noexcept { return ScopeStore::make_target(AstStore::sprite(id)); }
DefTarget def_target_buf(AstBufId id) noexcept { return ScopeStore::make_target(AstStore::buf(id)); }
AstStmtId def_target_as_stmt(DefTarget t) noexcept { return AstStore::make_stmt(ScopeStore::target(t)); }
AstParamId def_target_as_param(DefTarget t) noexcept { return AstStore::make_param(ScopeStore::target(t)); }
AstSlotId def_target_as_slot(DefTarget t) noexcept { return AstStore::make_slot(ScopeStore::target(t)); }
AstClassId def_target_as_class(DefTarget t) noexcept { return AstStore::make_class(ScopeStore::target(t)); }
UnitId unit_from_routine(AstRoutineId id) noexcept { return ScopeStore::make_unit(AstStore::routine(id)); }
UnitId unit_from_sprite(AstSpriteId id) noexcept { return ScopeStore::make_unit(AstStore::sprite(id)); }
AstRoutineId unit_as_routine(UnitId id) noexcept { return AstStore::make_routine(ScopeStore::unit(id)); }
AstSpriteId unit_as_sprite(UnitId id) noexcept { return AstStore::make_sprite(ScopeStore::unit(id)); }
Bool scope_live(const ScopeGraph* graph, ScopeId id) noexcept { return graph != nullptr && ScopeStore::scope(id) < graph->scope_count; }
Bool def_live(const ScopeGraph* graph, DefId id) noexcept { return graph != nullptr && ScopeStore::def(id) < graph->decl_count; }
ScopeId scope_first(const ScopeGraph* graph) noexcept { return graph != nullptr && graph->scope_count != 0 ? ScopeStore::make_scope(0) : ScopeId{}; }
ScopeId scope_next(const ScopeGraph* graph, ScopeId id) noexcept { if (!scope_live(graph, id)) return ScopeId{}; U32 n = ScopeStore::scope(id) + 1u; return n < graph->scope_count ? ScopeStore::make_scope(n) : ScopeId{}; }
DefId def_first(const ScopeGraph* graph) noexcept { return graph != nullptr && graph->decl_count != 0 ? ScopeStore::make_def(0) : DefId{}; }
DefId def_next(const ScopeGraph* graph, DefId id) noexcept { if (!def_live(graph, id)) return DefId{}; U32 n = ScopeStore::def(id) + 1u; return n < graph->decl_count ? ScopeStore::make_def(n) : DefId{}; }

} // namespace pe
