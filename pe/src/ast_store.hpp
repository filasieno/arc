#pragma once
#include "pe/ast.hpp"
#include "pe/scope.hpp"

namespace pe {

struct AstLayout {
    Arena* arena;
    SymTab* syms;
    ScopeGraph* names;

    U32 expr_count;
    U32 expr_cap;
    U8* expr_op;
    U8* expr_kind;
    U8* expr_type;
    I64* expr_payload;
    SymId* expr_name;
    U32* expr_a;
    U32* expr_b;

    U32 stmt_count;
    U32 stmt_cap;
    U8* stmt_op;
    SymId* stmt_dst;
    U32* stmt_slot;
    U32* stmt_a;
    U32* stmt_b;
    U32* stmt_c;
    SymId* stmt_sym;
    U32* stmt_next;
    U32* stmt_arg_begin;
    U32* stmt_arg_count;
    U8* stmt_type;
    U8* stmt_bt;

    U32 arg_count;
    U32 arg_cap;
    U32* arg_expr;
    SymId* arg_pred;

    U32 routine_count;
    U32 routine_cap;
    SymId* routine_name;
    U32* routine_param_begin;
    U32* routine_param_count;
    U32* routine_entry;
    U8* routine_result;

    U32 sprite_count;
    U32 sprite_cap;
    SymId* sprite_name;
    U32* sprite_param_begin;
    U32* sprite_param_count;
    U32* sprite_slot_begin;
    U32* sprite_slot_count;
    U32* sprite_entry;
    U32* sprite_class;
    SymId* sprite_class_name;
    U32 main_sprite;

    U32 class_count;
    U32 class_cap;
    SymId* class_name;
    U32* class_slot_count;

    U32 buf_count;
    U32 buf_cap;
    SymId* buf_name;
    U8* buf_bt;
    U8* buf_kind;
    U32* buf_size;

    U32 param_count;
    U32 param_cap;
    SymId* param_name;
    U8* param_type;
    U32* param_class;
    SymId* param_class_name;
    U8* param_bt;

    U32 slot_count;
    U32 slot_cap;
    U8 slots_indexed;
    U32* slot_sprite;
    SymId* slot_owner_name;
    SymId* slot_name;
    U32* slot_class;
    U32* slot_offset;
    U8* slot_type;
    U8* slot_bt;
    I64* slot_init_data;
    U8* slot_init_kind;

    AstOpPrec prec[20];
    U32 prec_count;
    AstKeyword keyword[48];
    U32 keyword_count;
};

U32 ast_expr_idx(AstExprId id) noexcept;
U32 ast_stmt_idx(AstStmtId id) noexcept;
U32 ast_routine_idx(AstRoutineId id) noexcept;
U32 ast_sprite_idx(AstSpriteId id) noexcept;
U32 ast_class_idx(AstClassId id) noexcept;
U32 ast_buf_idx(AstBufId id) noexcept;
U32 ast_param_idx(AstParamId id) noexcept;
U32 ast_slot_idx(AstSlotId id) noexcept;
U32 ast_arg_idx(AstArgId id) noexcept;
AstExprId ast_expr_from_idx(U32 idx) noexcept;
AstStmtId ast_stmt_from_idx(U32 idx) noexcept;
AstRoutineId ast_routine_from_idx(U32 idx) noexcept;
AstSpriteId ast_sprite_from_idx(U32 idx) noexcept;
AstClassId ast_class_from_idx(U32 idx) noexcept;
AstBufId ast_buf_from_idx(U32 idx) noexcept;
AstParamId ast_param_from_idx(U32 idx) noexcept;
AstSlotId ast_slot_from_idx(U32 idx) noexcept;
AstArgId ast_arg_from_idx(U32 idx) noexcept;

inline U32 ast_expr_idx(AstExprId id) noexcept { return id.idx; }
inline U32 ast_stmt_idx(AstStmtId id) noexcept { return id.idx; }
inline U32 ast_routine_idx(AstRoutineId id) noexcept { return id.idx; }
inline U32 ast_sprite_idx(AstSpriteId id) noexcept { return id.idx; }
inline U32 ast_class_idx(AstClassId id) noexcept { return id.idx; }
inline U32 ast_buf_idx(AstBufId id) noexcept { return id.idx; }
inline U32 ast_param_idx(AstParamId id) noexcept { return id.idx; }
inline U32 ast_slot_idx(AstSlotId id) noexcept { return id.idx; }
inline U32 ast_arg_idx(AstArgId id) noexcept { return id.idx; }
inline AstExprId ast_expr_from_idx(U32 idx) noexcept { return AstExprId(idx); }
inline AstStmtId ast_stmt_from_idx(U32 idx) noexcept { return AstStmtId(idx); }
inline AstRoutineId ast_routine_from_idx(U32 idx) noexcept { return AstRoutineId(idx); }
inline AstSpriteId ast_sprite_from_idx(U32 idx) noexcept { return AstSpriteId(idx); }
inline AstClassId ast_class_from_idx(U32 idx) noexcept { return AstClassId(idx); }
inline AstBufId ast_buf_from_idx(U32 idx) noexcept { return AstBufId(idx); }
inline AstParamId ast_param_from_idx(U32 idx) noexcept { return AstParamId(idx); }
inline AstSlotId ast_slot_from_idx(U32 idx) noexcept { return AstSlotId(idx); }
inline AstArgId ast_arg_from_idx(U32 idx) noexcept { return AstArgId(idx); }

inline AstLayout* astore(Ast* ast) noexcept { return reinterpret_cast<AstLayout*>(ast); }
inline const AstLayout* astore(const Ast* ast) noexcept { return reinterpret_cast<const AstLayout*>(ast); }

} // namespace pe
