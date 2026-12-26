#pragma once
#include "pe/ast.hpp"

namespace pe {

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

} // namespace pe
