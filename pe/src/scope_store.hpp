#pragma once
#include "pe/scope.hpp"

namespace pe {

struct ScopeGraphLayout {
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

U32 scope_idx(ScopeId id) noexcept;
U32 def_idx(DefId id) noexcept;
U32 use_idx(UseId id) noexcept;
U32 edge_idx(EdgeId id) noexcept;
U32 unit_idx(UnitId id) noexcept;
U32 target_idx(DefTarget id) noexcept;
ScopeId scope_from_idx(U32 idx) noexcept;
DefId def_from_idx(U32 idx) noexcept;
UseId use_from_idx(U32 idx) noexcept;
EdgeId edge_from_idx(U32 idx) noexcept;
UnitId unit_from_idx(U32 idx) noexcept;
DefTarget target_from_idx(U32 idx) noexcept;

inline U32 scope_idx(ScopeId id) noexcept { return id.idx; }
inline U32 def_idx(DefId id) noexcept { return id.idx; }
inline U32 use_idx(UseId id) noexcept { return id.idx; }
inline U32 edge_idx(EdgeId id) noexcept { return id.idx; }
inline U32 unit_idx(UnitId id) noexcept { return id.idx; }
inline U32 target_idx(DefTarget id) noexcept { return id.idx; }
inline ScopeId scope_from_idx(U32 idx) noexcept { return ScopeId(idx); }
inline DefId def_from_idx(U32 idx) noexcept { return DefId(idx); }
inline UseId use_from_idx(U32 idx) noexcept { return UseId(idx); }
inline EdgeId edge_from_idx(U32 idx) noexcept { return EdgeId(idx); }
inline UnitId unit_from_idx(U32 idx) noexcept { return UnitId(idx); }
inline DefTarget target_from_idx(U32 idx) noexcept { return DefTarget(idx); }

inline ScopeGraphLayout* scstore(ScopeGraph* graph) noexcept { return reinterpret_cast<ScopeGraphLayout*>(graph); }
inline const ScopeGraphLayout* scstore(const ScopeGraph* graph) noexcept { return reinterpret_cast<const ScopeGraphLayout*>(graph); }

} // namespace pe
