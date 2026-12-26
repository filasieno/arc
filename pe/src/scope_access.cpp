#include "scope_store.hpp"
#include "pe/scope.hpp"
#include "ast_store.hpp"

namespace pe {

Bool scope_none(ScopeId id) noexcept { return scope_idx(id) == id_none(); }
Bool def_none(DefId id) noexcept { return def_idx(id) == id_none(); }
Bool use_none(UseId id) noexcept { return use_idx(id) == id_none(); }
Bool edge_none(EdgeId id) noexcept { return edge_idx(id) == id_none(); }
Bool unit_none(UnitId id) noexcept { return unit_idx(id) == id_none(); }
Bool operator==(ScopeId a, ScopeId b) noexcept { return scope_idx(a) == scope_idx(b); }
Bool operator!=(ScopeId a, ScopeId b) noexcept { return scope_idx(a) != scope_idx(b); }
Bool operator==(DefId a, DefId b) noexcept { return def_idx(a) == def_idx(b); }
Bool operator!=(DefId a, DefId b) noexcept { return def_idx(a) != def_idx(b); }
Bool operator==(UseId a, UseId b) noexcept { return use_idx(a) == use_idx(b); }
Bool operator!=(UseId a, UseId b) noexcept { return use_idx(a) != use_idx(b); }
DefTarget def_target_stmt(AstStmtId id) noexcept { return target_from_idx(ast_stmt_idx(id)); }
DefTarget def_target_param(AstParamId id) noexcept { return target_from_idx(ast_param_idx(id)); }
DefTarget def_target_slot(AstSlotId id) noexcept { return target_from_idx(ast_slot_idx(id)); }
DefTarget def_target_class(AstClassId id) noexcept { return target_from_idx(ast_class_idx(id)); }
DefTarget def_target_routine(AstRoutineId id) noexcept { return target_from_idx(ast_routine_idx(id)); }
DefTarget def_target_sprite(AstSpriteId id) noexcept { return target_from_idx(ast_sprite_idx(id)); }
DefTarget def_target_buf(AstBufId id) noexcept { return target_from_idx(ast_buf_idx(id)); }
AstStmtId def_target_as_stmt(DefTarget t) noexcept { return ast_stmt_from_idx(target_idx(t)); }
AstParamId def_target_as_param(DefTarget t) noexcept { return ast_param_from_idx(target_idx(t)); }
AstSlotId def_target_as_slot(DefTarget t) noexcept { return ast_slot_from_idx(target_idx(t)); }
AstClassId def_target_as_class(DefTarget t) noexcept { return ast_class_from_idx(target_idx(t)); }
UnitId unit_from_routine(AstRoutineId id) noexcept { return unit_from_idx(ast_routine_idx(id)); }
UnitId unit_from_sprite(AstSpriteId id) noexcept { return unit_from_idx(ast_sprite_idx(id)); }
AstRoutineId unit_as_routine(UnitId id) noexcept { return ast_routine_from_idx(unit_idx(id)); }
AstSpriteId unit_as_sprite(UnitId id) noexcept { return ast_sprite_from_idx(unit_idx(id)); }
Bool scope_live(const ScopeGraph* graph, ScopeId id) noexcept { return graph != nullptr && scope_idx(id) < scstore(graph)->scope_count; }
Bool def_live(const ScopeGraph* graph, DefId id) noexcept { return graph != nullptr && def_idx(id) < scstore(graph)->decl_count; }
ScopeId scope_first(const ScopeGraph* graph) noexcept { return graph != nullptr && scstore(graph)->scope_count != 0 ? scope_from_idx(0) : ScopeId{}; }
ScopeId scope_next(const ScopeGraph* graph, ScopeId id) noexcept { if (!scope_live(graph, id)) return ScopeId{}; U32 n = scope_idx(id) + 1u; return n < scstore(graph)->scope_count ? scope_from_idx(n) : ScopeId{}; }
DefId def_first(const ScopeGraph* graph) noexcept { return graph != nullptr && scstore(graph)->decl_count != 0 ? def_from_idx(0) : DefId{}; }
DefId def_next(const ScopeGraph* graph, DefId id) noexcept { if (!def_live(graph, id)) return DefId{}; U32 n = def_idx(id) + 1u; return n < scstore(graph)->decl_count ? def_from_idx(n) : DefId{}; }
Bool edge_live(const ScopeGraph* graph, EdgeId id) noexcept { return graph != nullptr && edge_idx(id) < scstore(graph)->edge_count; }
Bool use_live(const ScopeGraph* graph, UseId id) noexcept { return graph != nullptr && use_idx(id) < scstore(graph)->ref_count; }
EdgeId edge_first(const ScopeGraph* graph) noexcept { return graph != nullptr && scstore(graph)->edge_count != 0 ? edge_from_idx(0) : EdgeId{}; }
EdgeId edge_next(const ScopeGraph* graph, EdgeId id) noexcept { if (!edge_live(graph, id)) return EdgeId{}; U32 n = edge_idx(id) + 1u; return n < scstore(graph)->edge_count ? edge_from_idx(n) : EdgeId{}; }
UseId use_first(const ScopeGraph* graph) noexcept { return graph != nullptr && scstore(graph)->ref_count != 0 ? use_from_idx(0) : UseId{}; }
UseId use_next(const ScopeGraph* graph, UseId id) noexcept { if (!use_live(graph, id)) return UseId{}; U32 n = use_idx(id) + 1u; return n < scstore(graph)->ref_count ? use_from_idx(n) : UseId{}; }
ScopeId edge_from(const ScopeGraph* graph, EdgeId id) noexcept { return edge_live(graph, id) ? scstore(graph)->edge_from[edge_idx(id)] : ScopeId{}; }
ScopeId edge_to(const ScopeGraph* graph, EdgeId id) noexcept { return edge_live(graph, id) ? scstore(graph)->edge_to[edge_idx(id)] : ScopeId{}; }
ScopeId use_scope(const ScopeGraph* graph, UseId id) noexcept { return use_live(graph, id) ? scstore(graph)->ref_scope[use_idx(id)] : ScopeId{}; }
SymId use_name(const ScopeGraph* graph, UseId id) noexcept { return use_live(graph, id) ? scstore(graph)->ref_name[use_idx(id)] : SymId{}; }
U8 use_ns(const ScopeGraph* graph, UseId id) noexcept { return use_live(graph, id) ? scstore(graph)->ref_ns[use_idx(id)] : 0; }
DefId use_decl(const ScopeGraph* graph, UseId id) noexcept { return use_live(graph, id) ? scstore(graph)->ref_decl[use_idx(id)] : DefId{}; }
Void use_set_decl(ScopeGraph* graph, UseId id, DefId decl) noexcept { if (use_live(graph, id)) scstore(graph)->ref_decl[use_idx(id)] = decl; }
ScopeId scope_parent(const ScopeGraph* graph, ScopeId id) noexcept { return scope_live(graph, id) ? scstore(graph)->scope_parent[scope_idx(id)] : ScopeId{}; }
DefId def_next_in_scope(const ScopeGraph* graph, DefId id) noexcept { return def_live(graph, id) ? scstore(graph)->decl_next[def_idx(id)] : DefId{}; }
SymId def_name(const ScopeGraph* graph, DefId id) noexcept { return def_live(graph, id) ? scstore(graph)->decl_name[def_idx(id)] : SymId{}; }
U8 def_kind(const ScopeGraph* graph, DefId id) noexcept { return def_live(graph, id) ? scstore(graph)->decl_kind[def_idx(id)] : 0; }
U8 def_type(const ScopeGraph* graph, DefId id) noexcept { return def_live(graph, id) ? scstore(graph)->decl_type[def_idx(id)] : 0; }
DefTarget def_target(const ScopeGraph* graph, DefId id) noexcept { return def_live(graph, id) ? scstore(graph)->decl_target[def_idx(id)] : DefTarget{}; }
ScopeId scope_for_routine(const ScopeGraph* graph, AstRoutineId routine) noexcept {
    if (graph == nullptr || scstore(graph)->routine_scope == nullptr) return ScopeId{};
    for (ScopeId s = scope_first(graph); !scope_none(s); s = scope_next(graph, s)) {
        if (scstore(graph)->scope_kind[scope_idx(s)] == static_cast<U8>(ScopeKind::Routine) && unit_as_routine(scstore(graph)->scope_unit[scope_idx(s)]) == routine) return s;
    }
    return ScopeId{};
}
ScopeId scope_for_sprite(const ScopeGraph* graph, AstSpriteId sprite) noexcept {
    if (graph == nullptr || scstore(graph)->sprite_scope == nullptr) return ScopeId{};
    for (ScopeId s = scope_first(graph); !scope_none(s); s = scope_next(graph, s)) {
        if (scstore(graph)->scope_kind[scope_idx(s)] == static_cast<U8>(ScopeKind::Sprite) && unit_as_sprite(scstore(graph)->scope_unit[scope_idx(s)]) == sprite) return s;
    }
    return ScopeId{};
}
ScopeId scope_root(const ScopeGraph* graph) noexcept { return graph == nullptr ? ScopeId{} : scstore(graph)->root; }

} // namespace pe
