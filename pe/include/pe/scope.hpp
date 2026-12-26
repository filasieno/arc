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
private:
    U32 idx;
    constexpr explicit ScopeId(U32 v) : idx(v) {}
    friend U32 scope_idx(ScopeId id) noexcept;
    friend ScopeId scope_from_idx(U32 idx) noexcept;
public:
    constexpr ScopeId() : idx(id_none()) {}
};

struct DefId {
private:
    U32 idx;
    constexpr explicit DefId(U32 v) : idx(v) {}
    friend U32 def_idx(DefId id) noexcept;
    friend DefId def_from_idx(U32 idx) noexcept;
public:
    constexpr DefId() : idx(id_none()) {}
};

struct UseId {
private:
    U32 idx;
    constexpr explicit UseId(U32 v) : idx(v) {}
    friend U32 use_idx(UseId id) noexcept;
    friend UseId use_from_idx(U32 idx) noexcept;
public:
    constexpr UseId() : idx(id_none()) {}
};

struct EdgeId {
private:
    U32 idx;
    constexpr explicit EdgeId(U32 v) : idx(v) {}
    friend U32 edge_idx(EdgeId id) noexcept;
    friend EdgeId edge_from_idx(U32 idx) noexcept;
public:
    constexpr EdgeId() : idx(id_none()) {}
};

struct UnitId {
private:
    U32 idx;
    constexpr explicit UnitId(U32 v) : idx(v) {}
    friend U32 unit_idx(UnitId id) noexcept;
    friend UnitId unit_from_idx(U32 idx) noexcept;
public:
    constexpr UnitId() : idx(id_none()) {}
};

struct DefTarget {
private:
    U32 idx;
    constexpr explicit DefTarget(U32 v) : idx(v) {}
    friend U32 target_idx(DefTarget id) noexcept;
    friend DefTarget target_from_idx(U32 idx) noexcept;
public:
    constexpr DefTarget() : idx(id_none()) {}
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
struct ArcState;
Status scope_build(ArcState* st, ParseError* error) noexcept;
DefId scope_resolve(ArcState* st, ScopeId scope, SymId name, NameNs ns) noexcept;
Bool scope_name_type(ArcState* st, ScopeId scope, SymId name, U8* type) noexcept;
Bool scope_name_class(ArcState* st, ScopeId scope, SymId name, AstClassId* cls) noexcept;
ScopeId scope_unit(ArcState* st, U8 unit_kind, UnitId unit) noexcept;
Bool scope_none(ScopeId id) noexcept;
Bool def_none(DefId id) noexcept;
Bool use_none(UseId id) noexcept;
Bool edge_none(EdgeId id) noexcept;
Bool unit_none(UnitId id) noexcept;
Bool operator==(ScopeId a, ScopeId b) noexcept;
Bool operator!=(ScopeId a, ScopeId b) noexcept;
Bool operator==(DefId a, DefId b) noexcept;
Bool operator!=(DefId a, DefId b) noexcept;
Bool operator==(UseId a, UseId b) noexcept;
Bool operator!=(UseId a, UseId b) noexcept;
DefTarget def_target_stmt(AstStmtId id) noexcept;
DefTarget def_target_param(AstParamId id) noexcept;
DefTarget def_target_slot(AstSlotId id) noexcept;
DefTarget def_target_class(AstClassId id) noexcept;
DefTarget def_target_routine(AstRoutineId id) noexcept;
DefTarget def_target_sprite(AstSpriteId id) noexcept;
DefTarget def_target_buf(AstBufId id) noexcept;
AstStmtId def_target_as_stmt(DefTarget t) noexcept;
AstParamId def_target_as_param(DefTarget t) noexcept;
AstSlotId def_target_as_slot(DefTarget t) noexcept;
AstClassId def_target_as_class(DefTarget t) noexcept;
UnitId unit_from_routine(AstRoutineId id) noexcept;
UnitId unit_from_sprite(AstSpriteId id) noexcept;
AstRoutineId unit_as_routine(UnitId id) noexcept;
AstSpriteId unit_as_sprite(UnitId id) noexcept;
Bool scope_live(const ScopeGraph* graph, ScopeId id) noexcept;
Bool def_live(const ScopeGraph* graph, DefId id) noexcept;
ScopeId scope_first(const ScopeGraph* graph) noexcept;
ScopeId scope_next(const ScopeGraph* graph, ScopeId id) noexcept;
DefId def_first(const ScopeGraph* graph) noexcept;
DefId def_next(const ScopeGraph* graph, DefId id) noexcept;
Bool edge_live(const ScopeGraph* graph, EdgeId id) noexcept;
Bool use_live(const ScopeGraph* graph, UseId id) noexcept;
EdgeId edge_first(const ScopeGraph* graph) noexcept;
EdgeId edge_next(const ScopeGraph* graph, EdgeId id) noexcept;
UseId use_first(const ScopeGraph* graph) noexcept;
UseId use_next(const ScopeGraph* graph, UseId id) noexcept;
ScopeId edge_from(const ScopeGraph* graph, EdgeId id) noexcept;
ScopeId edge_to(const ScopeGraph* graph, EdgeId id) noexcept;
ScopeId use_scope(const ScopeGraph* graph, UseId id) noexcept;
SymId use_name(const ScopeGraph* graph, UseId id) noexcept;
U8 use_ns(const ScopeGraph* graph, UseId id) noexcept;
DefId use_decl(const ScopeGraph* graph, UseId id) noexcept;
Void use_set_decl(ScopeGraph* graph, UseId id, DefId decl) noexcept;
ScopeId scope_parent(const ScopeGraph* graph, ScopeId id) noexcept;
DefId def_next_in_scope(const ScopeGraph* graph, DefId id) noexcept;
SymId def_name(const ScopeGraph* graph, DefId id) noexcept;
U8 def_kind(const ScopeGraph* graph, DefId id) noexcept;
U8 def_type(const ScopeGraph* graph, DefId id) noexcept;
DefTarget def_target(const ScopeGraph* graph, DefId id) noexcept;
ScopeId scope_for_routine(const ScopeGraph* graph, AstRoutineId routine) noexcept;
ScopeId scope_for_sprite(const ScopeGraph* graph, AstSpriteId sprite) noexcept;
ScopeId scope_root(const ScopeGraph* graph) noexcept;

} // namespace pe
