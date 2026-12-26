#pragma once

#include "pe/ast.hpp"
#include "pe/parse.hpp"
#include "pe/sym.hpp"

namespace pe {

enum class NameNs : U8 { Value = 0, Type = 1, Routine = 2, Sprite = 3, Label = 4, Buffer = 5 };

enum class ScopeKind : U8 { Root = 0, Routine = 1, Sprite = 2 };

enum class DeclKind : U8 { Param = 0, Local = 1, Slot = 2, Class = 3, Routine = 4, Sprite = 5, Label = 6, Buffer = 7 };

enum class EdgeLabel : U8 { Parent = 0 };

struct ScopeId {
    U32 idx;
};

struct DefId {
    U32 idx;
};

struct UseId {
    U32 idx;
};

struct EdgeId {
    U32 idx;
};

struct UnitId {
    U32 idx;
};

struct DefTarget {
    U32 idx;
};

struct ScopeGraph {
    Arena* arena;

    U32 scope_count;
    U32 scope_cap;
    ScopeId* scope_parent;
    U8* scope_kind;
    UnitId* scope_unit;
    DefId* scope_decl;

    U32 decl_count;
    U32 decl_cap;
    ScopeId* decl_scope;
    SymId* decl_name;
    U8* decl_ns;
    U8* decl_kind;
    U8* decl_type;
    DefTarget* decl_target;
    DefId* decl_next;

    U32 edge_count;
    U32 edge_cap;
    ScopeId* edge_from;
    ScopeId* edge_to;
    U8* edge_label;

    U32 ref_count;
    U32 ref_cap;
    ScopeId* ref_scope;
    SymId* ref_name;
    U8* ref_ns;
    DefId* ref_decl;

    ScopeId* routine_scope;
    ScopeId* sprite_scope;
    ScopeId root;
};

Status scope_init(ScopeGraph* graph, Arena* arena) noexcept;
Status scope_build(Ast* ast, ParseError* error) noexcept;
DefId scope_resolve(const Ast* ast, ScopeId scope, SymId name, NameNs ns) noexcept;
Bool scope_name_type(const Ast* ast, ScopeId scope, SymId name, U8* type) noexcept;
Bool scope_name_class(const Ast* ast, ScopeId scope, SymId name, AstClassId* cls) noexcept;
ScopeId scope_unit(const Ast* ast, U8 unit_kind, UnitId unit) noexcept;
inline constexpr ScopeId kNoScope{kNone};
inline constexpr DefId kNoDef{kNone};
inline constexpr UseId kNoUse{kNone};
inline constexpr EdgeId kNoEdge{kNone};
inline constexpr UnitId kNoUnit{kNone};
inline constexpr DefTarget kNoDefTarget{kNone};
inline Bool scope_none(ScopeId id) noexcept { return id.idx == kNone; }
inline Bool def_none(DefId id) noexcept { return id.idx == kNone; }
inline Bool use_none(UseId id) noexcept { return id.idx == kNone; }
inline Bool edge_none(EdgeId id) noexcept { return id.idx == kNone; }
inline Bool unit_none(UnitId id) noexcept { return id.idx == kNone; }
inline Bool operator==(ScopeId a, ScopeId b) noexcept { return a.idx == b.idx; }
inline Bool operator!=(ScopeId a, ScopeId b) noexcept { return a.idx != b.idx; }
inline Bool operator==(DefId a, DefId b) noexcept { return a.idx == b.idx; }
inline Bool operator!=(DefId a, DefId b) noexcept { return a.idx != b.idx; }
inline Bool operator==(UseId a, UseId b) noexcept { return a.idx == b.idx; }
inline Bool operator!=(UseId a, UseId b) noexcept { return a.idx != b.idx; }
inline ScopeId scope_id(U32 idx) noexcept { return ScopeId{idx}; }
inline DefId def_id(U32 idx) noexcept { return DefId{idx}; }
inline UseId use_id(U32 idx) noexcept { return UseId{idx}; }
inline EdgeId edge_id(U32 idx) noexcept { return EdgeId{idx}; }
inline UnitId unit_id(U32 idx) noexcept { return UnitId{idx}; }
inline DefTarget def_target(U32 idx) noexcept { return DefTarget{idx}; }
inline DefTarget def_target_stmt(AstStmtId id) noexcept { return DefTarget{id.idx}; }
inline DefTarget def_target_param(AstParamId id) noexcept { return DefTarget{id.idx}; }
inline DefTarget def_target_slot(AstSlotId id) noexcept { return DefTarget{id.idx}; }
inline DefTarget def_target_class(AstClassId id) noexcept { return DefTarget{id.idx}; }
inline DefTarget def_target_routine(AstRoutineId id) noexcept { return DefTarget{id.idx}; }
inline DefTarget def_target_sprite(AstSpriteId id) noexcept { return DefTarget{id.idx}; }
inline DefTarget def_target_buf(AstBufId id) noexcept { return DefTarget{id.idx}; }
inline AstStmtId def_target_as_stmt(DefTarget t) noexcept { return AstStmtId{t.idx}; }
inline AstParamId def_target_as_param(DefTarget t) noexcept { return AstParamId{t.idx}; }
inline AstSlotId def_target_as_slot(DefTarget t) noexcept { return AstSlotId{t.idx}; }
inline AstClassId def_target_as_class(DefTarget t) noexcept { return AstClassId{t.idx}; }
inline UnitId unit_from_routine(AstRoutineId id) noexcept { return UnitId{id.idx}; }
inline UnitId unit_from_sprite(AstSpriteId id) noexcept { return UnitId{id.idx}; }
inline AstRoutineId unit_as_routine(UnitId id) noexcept { return AstRoutineId{id.idx}; }
inline AstSpriteId unit_as_sprite(UnitId id) noexcept { return AstSpriteId{id.idx}; }
inline Bool scope_live(const ScopeGraph* graph, ScopeId id) noexcept { return graph != nullptr && id.idx < graph->scope_count; }
inline Bool def_live(const ScopeGraph* graph, DefId id) noexcept { return graph != nullptr && id.idx < graph->decl_count; }

} // namespace pe
