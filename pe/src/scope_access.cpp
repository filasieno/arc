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
Bool edge_live(const ScopeGraph* graph, EdgeId id) noexcept { return graph != nullptr && ScopeStore::edge(id) < graph->edge_count; }
Bool use_live(const ScopeGraph* graph, UseId id) noexcept { return graph != nullptr && ScopeStore::use(id) < graph->ref_count; }
EdgeId edge_first(const ScopeGraph* graph) noexcept { return graph != nullptr && graph->edge_count != 0 ? ScopeStore::make_edge(0) : EdgeId{}; }
EdgeId edge_next(const ScopeGraph* graph, EdgeId id) noexcept { if (!edge_live(graph, id)) return EdgeId{}; U32 n = ScopeStore::edge(id) + 1u; return n < graph->edge_count ? ScopeStore::make_edge(n) : EdgeId{}; }
UseId use_first(const ScopeGraph* graph) noexcept { return graph != nullptr && graph->ref_count != 0 ? ScopeStore::make_use(0) : UseId{}; }
UseId use_next(const ScopeGraph* graph, UseId id) noexcept { if (!use_live(graph, id)) return UseId{}; U32 n = ScopeStore::use(id) + 1u; return n < graph->ref_count ? ScopeStore::make_use(n) : UseId{}; }
ScopeId edge_from(const ScopeGraph* graph, EdgeId id) noexcept { return edge_live(graph, id) ? graph->edge_from[ScopeStore::edge(id)] : ScopeId{}; }
ScopeId edge_to(const ScopeGraph* graph, EdgeId id) noexcept { return edge_live(graph, id) ? graph->edge_to[ScopeStore::edge(id)] : ScopeId{}; }
ScopeId use_scope(const ScopeGraph* graph, UseId id) noexcept { return use_live(graph, id) ? graph->ref_scope[ScopeStore::use(id)] : ScopeId{}; }
SymId use_name(const ScopeGraph* graph, UseId id) noexcept { return use_live(graph, id) ? graph->ref_name[ScopeStore::use(id)] : SymId{0xffffffffu}; }
U8 use_ns(const ScopeGraph* graph, UseId id) noexcept { return use_live(graph, id) ? graph->ref_ns[ScopeStore::use(id)] : 0; }
DefId use_decl(const ScopeGraph* graph, UseId id) noexcept { return use_live(graph, id) ? graph->ref_decl[ScopeStore::use(id)] : DefId{}; }
Void use_set_decl(ScopeGraph* graph, UseId id, DefId decl) noexcept { if (use_live(graph, id)) graph->ref_decl[ScopeStore::use(id)] = decl; }
ScopeId scope_parent(const ScopeGraph* graph, ScopeId id) noexcept { return scope_live(graph, id) ? graph->scope_parent[ScopeStore::scope(id)] : ScopeId{}; }
DefId def_next_in_scope(const ScopeGraph* graph, DefId id) noexcept { return def_live(graph, id) ? graph->decl_next[ScopeStore::def(id)] : DefId{}; }
SymId def_name(const ScopeGraph* graph, DefId id) noexcept { return def_live(graph, id) ? graph->decl_name[ScopeStore::def(id)] : SymId{0xffffffffu}; }
U8 def_kind(const ScopeGraph* graph, DefId id) noexcept { return def_live(graph, id) ? graph->decl_kind[ScopeStore::def(id)] : 0; }
U8 def_type(const ScopeGraph* graph, DefId id) noexcept { return def_live(graph, id) ? graph->decl_type[ScopeStore::def(id)] : 0; }
DefTarget def_target(const ScopeGraph* graph, DefId id) noexcept { return def_live(graph, id) ? graph->decl_target[ScopeStore::def(id)] : DefTarget{}; }
ScopeId scope_for_routine(const ScopeGraph* graph, AstRoutineId routine) noexcept {
    if (graph == nullptr || graph->routine_scope == nullptr) return ScopeId{};
    for (ScopeId s = scope_first(graph); !scope_none(s); s = scope_next(graph, s)) {
        if (graph->scope_kind[ScopeStore::scope(s)] == static_cast<U8>(ScopeKind::Routine) && unit_as_routine(graph->scope_unit[ScopeStore::scope(s)]) == routine) return s;
    }
    return ScopeId{};
}
ScopeId scope_for_sprite(const ScopeGraph* graph, AstSpriteId sprite) noexcept {
    if (graph == nullptr || graph->sprite_scope == nullptr) return ScopeId{};
    for (ScopeId s = scope_first(graph); !scope_none(s); s = scope_next(graph, s)) {
        if (graph->scope_kind[ScopeStore::scope(s)] == static_cast<U8>(ScopeKind::Sprite) && unit_as_sprite(graph->scope_unit[ScopeStore::scope(s)]) == sprite) return s;
    }
    return ScopeId{};
}
ScopeId scope_root(const ScopeGraph* graph) noexcept { return graph == nullptr ? ScopeId{} : graph->root; }

} // namespace pe
