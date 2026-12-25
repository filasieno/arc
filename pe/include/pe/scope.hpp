#pragma once

#include "pe/ir.hpp"
#include "pe/parse.hpp"

namespace pe {

enum class NameNs : U8 { Value = 0, Type = 1, Routine = 2, Sprite = 3, Label = 4, Buffer = 5 };

enum class ScopeKind : U8 { Root = 0, Routine = 1, Sprite = 2 };

enum class DeclKind : U8 { Param = 0, Local = 1, Slot = 2, Class = 3, Routine = 4, Sprite = 5, Label = 6, Buffer = 7 };

enum class EdgeLabel : U8 { Parent = 0 };

struct ScopeGraph {
    Arena* arena;

    U32 scope_count;
    U32 scope_cap;
    U32* scope_parent;
    U8* scope_kind;
    U32* scope_unit;
    U32* scope_decl;

    U32 decl_count;
    U32 decl_cap;
    U32* decl_scope;
    U32* decl_name;
    U8* decl_ns;
    U8* decl_kind;
    U8* decl_type;
    U32* decl_target;
    U32* decl_next;

    U32 edge_count;
    U32 edge_cap;
    U32* edge_from;
    U32* edge_to;
    U8* edge_label;

    U32 ref_count;
    U32 ref_cap;
    U32* ref_scope;
    U32* ref_name;
    U8* ref_ns;
    U32* ref_decl;

    U32* routine_scope;
    U32* sprite_scope;
    U32 root;
};

Status scope_init(ScopeGraph* graph, Arena* arena) noexcept;
Status scope_build(Program* program, ParseError* error) noexcept;
U32 scope_resolve(const Program* program, U32 scope, U32 name, NameNs ns) noexcept;
Bool scope_name_type(const Program* program, U32 scope, U32 name, U8* type) noexcept;
Bool scope_name_class(const Program* program, U32 scope, U32 name, U32* cls) noexcept;
U32 scope_unit(const Program* program, U8 unit_kind, U32 unit) noexcept;

} // namespace pe
