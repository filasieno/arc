#include "ast_store.hpp"
#include "pe/ast.hpp"
#include "id_store.hpp"

namespace pe {

Bool ast_expr_none(AstExprId id) noexcept { return ast_expr_idx(id) == id_none(); }
Bool ast_stmt_none(AstStmtId id) noexcept { return ast_stmt_idx(id) == id_none(); }
Bool ast_routine_none(AstRoutineId id) noexcept { return ast_routine_idx(id) == id_none(); }
Bool ast_sprite_none(AstSpriteId id) noexcept { return ast_sprite_idx(id) == id_none(); }
Bool ast_class_none(AstClassId id) noexcept { return ast_class_idx(id) == id_none(); }
Bool ast_buf_none(AstBufId id) noexcept { return ast_buf_idx(id) == id_none(); }
Bool ast_slot_none(AstSlotId id) noexcept { return ast_slot_idx(id) == id_none(); }
Bool operator==(AstExprId a, AstExprId b) noexcept { return ast_expr_idx(a) == ast_expr_idx(b); }
Bool operator!=(AstExprId a, AstExprId b) noexcept { return ast_expr_idx(a) != ast_expr_idx(b); }
Bool operator==(AstStmtId a, AstStmtId b) noexcept { return ast_stmt_idx(a) == ast_stmt_idx(b); }
Bool operator!=(AstStmtId a, AstStmtId b) noexcept { return ast_stmt_idx(a) != ast_stmt_idx(b); }
Bool operator==(AstRoutineId a, AstRoutineId b) noexcept { return ast_routine_idx(a) == ast_routine_idx(b); }
Bool operator!=(AstRoutineId a, AstRoutineId b) noexcept { return ast_routine_idx(a) != ast_routine_idx(b); }
Bool operator==(AstSpriteId a, AstSpriteId b) noexcept { return ast_sprite_idx(a) == ast_sprite_idx(b); }
Bool operator!=(AstSpriteId a, AstSpriteId b) noexcept { return ast_sprite_idx(a) != ast_sprite_idx(b); }
Bool operator==(AstClassId a, AstClassId b) noexcept { return ast_class_idx(a) == ast_class_idx(b); }
Bool operator!=(AstClassId a, AstClassId b) noexcept { return ast_class_idx(a) != ast_class_idx(b); }
Bool operator==(AstBufId a, AstBufId b) noexcept { return ast_buf_idx(a) == ast_buf_idx(b); }
Bool operator!=(AstBufId a, AstBufId b) noexcept { return ast_buf_idx(a) != ast_buf_idx(b); }
Bool operator==(AstSlotId a, AstSlotId b) noexcept { return ast_slot_idx(a) == ast_slot_idx(b); }
Bool operator!=(AstSlotId a, AstSlotId b) noexcept { return ast_slot_idx(a) != ast_slot_idx(b); }
Bool operator==(AstParamId a, AstParamId b) noexcept { return ast_param_idx(a) == ast_param_idx(b); }
Bool operator!=(AstParamId a, AstParamId b) noexcept { return ast_param_idx(a) != ast_param_idx(b); }
Bool operator==(AstArgId a, AstArgId b) noexcept { return ast_arg_idx(a) == ast_arg_idx(b); }
Bool operator!=(AstArgId a, AstArgId b) noexcept { return ast_arg_idx(a) != ast_arg_idx(b); }
Bool ast_expr_live(const Ast* ast, AstExprId id) noexcept { return ast != nullptr && ast_expr_idx(id) < astore(ast)->expr_count; }
Bool ast_stmt_live(const Ast* ast, AstStmtId id) noexcept { return ast != nullptr && ast_stmt_idx(id) < astore(ast)->stmt_count; }
Bool ast_routine_live(const Ast* ast, AstRoutineId id) noexcept { return ast != nullptr && ast_routine_idx(id) < astore(ast)->routine_count; }
Bool ast_sprite_live(const Ast* ast, AstSpriteId id) noexcept { return ast != nullptr && ast_sprite_idx(id) < astore(ast)->sprite_count; }
Bool ast_class_live(const Ast* ast, AstClassId id) noexcept { return ast != nullptr && ast_class_idx(id) < astore(ast)->class_count; }
Bool ast_buf_live(const Ast* ast, AstBufId id) noexcept { return ast != nullptr && ast_buf_idx(id) < astore(ast)->buf_count; }
Bool ast_param_live(const Ast* ast, AstParamId id) noexcept { return ast != nullptr && ast_param_idx(id) < astore(ast)->param_count; }
Bool ast_slot_live(const Ast* ast, AstSlotId id) noexcept { return ast != nullptr && ast_slot_idx(id) < astore(ast)->slot_count; }
Bool ast_arg_live(const Ast* ast, AstArgId id) noexcept { return ast != nullptr && ast_arg_idx(id) < astore(ast)->arg_count; }
AstParamId ast_last_param(const Ast* ast) noexcept { return ast == nullptr || astore(ast)->param_count == 0 ? AstParamId{} : ast_param_from_idx(astore(ast)->param_count - 1u); }
AstSlotId ast_last_slot(const Ast* ast) noexcept { return ast == nullptr || astore(ast)->slot_count == 0 ? AstSlotId{} : ast_slot_from_idx(astore(ast)->slot_count - 1u); }
U8 ast_expr_op(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? astore(ast)->expr_op[ast_expr_idx(id)] : 0; }
U8 ast_expr_kind(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? astore(ast)->expr_kind[ast_expr_idx(id)] : 0; }
U8 ast_expr_type(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? astore(ast)->expr_type[ast_expr_idx(id)] : 0; }
I64 ast_expr_payload(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? astore(ast)->expr_payload[ast_expr_idx(id)] : 0; }
SymId ast_expr_name(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? astore(ast)->expr_name[ast_expr_idx(id)] : SymId{}; }
AstExprId ast_expr_a(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? ast_expr_from_idx(astore(ast)->expr_a[ast_expr_idx(id)]) : AstExprId{}; }
AstExprId ast_expr_b(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? ast_expr_from_idx(astore(ast)->expr_b[ast_expr_idx(id)]) : AstExprId{}; }
AstExprId ast_expr_select_alt(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? ast_expr_from_idx(static_cast<U32>(astore(ast)->expr_payload[ast_expr_idx(id)])) : AstExprId{}; }
AstSlotId ast_expr_slot(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? ast_slot_from_idx(static_cast<U32>(astore(ast)->expr_payload[ast_expr_idx(id)])) : AstSlotId{}; }
AstBufId ast_expr_buf(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? ast_buf_from_idx(static_cast<U32>(astore(ast)->expr_payload[ast_expr_idx(id)])) : AstBufId{}; }
Void ast_set_expr_kind(Ast* ast, AstExprId id, U8 kind) noexcept { if (ast_expr_live(ast, id)) astore(ast)->expr_kind[ast_expr_idx(id)] = kind; }
Void ast_set_expr_type(Ast* ast, AstExprId id, U8 type) noexcept { if (ast_expr_live(ast, id)) astore(ast)->expr_type[ast_expr_idx(id)] = type; }
Void ast_set_expr_payload(Ast* ast, AstExprId id, I64 payload) noexcept { if (ast_expr_live(ast, id)) astore(ast)->expr_payload[ast_expr_idx(id)] = payload; }
Void ast_set_expr_name(Ast* ast, AstExprId id, SymId name) noexcept { if (ast_expr_live(ast, id)) astore(ast)->expr_name[ast_expr_idx(id)] = name; }
Void ast_set_expr_a(Ast* ast, AstExprId id, AstExprId a) noexcept { if (ast_expr_live(ast, id)) astore(ast)->expr_a[ast_expr_idx(id)] = ast_expr_idx(a); }
Void ast_set_expr_b(Ast* ast, AstExprId id, AstExprId b) noexcept { if (ast_expr_live(ast, id)) astore(ast)->expr_b[ast_expr_idx(id)] = ast_expr_idx(b); }
Void ast_set_expr_select_alt(Ast* ast, AstExprId id, AstExprId alt) noexcept { if (ast_expr_live(ast, id)) astore(ast)->expr_payload[ast_expr_idx(id)] = static_cast<I64>(ast_expr_idx(alt)); }
Void ast_set_expr_slot(Ast* ast, AstExprId id, AstSlotId slot) noexcept { if (ast_expr_live(ast, id)) astore(ast)->expr_payload[ast_expr_idx(id)] = static_cast<I64>(ast_slot_idx(slot)); }
Void ast_set_expr_buf(Ast* ast, AstExprId id, AstBufId buf) noexcept { if (ast_expr_live(ast, id)) astore(ast)->expr_payload[ast_expr_idx(id)] = static_cast<I64>(ast_buf_idx(buf)); }
U8 ast_stmt_op(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? astore(ast)->stmt_op[ast_stmt_idx(id)] : 0; }
SymId ast_stmt_dst(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? astore(ast)->stmt_dst[ast_stmt_idx(id)] : SymId{}; }
AstSlotId ast_stmt_slot(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast_slot_from_idx(astore(ast)->stmt_slot[ast_stmt_idx(id)]) : AstSlotId{}; }
AstExprId ast_stmt_a_expr(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast_expr_from_idx(astore(ast)->stmt_a[ast_stmt_idx(id)]) : AstExprId{}; }
AstExprId ast_stmt_b_expr(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast_expr_from_idx(astore(ast)->stmt_b[ast_stmt_idx(id)]) : AstExprId{}; }
AstExprId ast_stmt_c_expr(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast_expr_from_idx(astore(ast)->stmt_c[ast_stmt_idx(id)]) : AstExprId{}; }
AstStmtId ast_stmt_b_stmt(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast_stmt_from_idx(astore(ast)->stmt_b[ast_stmt_idx(id)]) : AstStmtId{}; }
AstStmtId ast_stmt_c_stmt(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast_stmt_from_idx(astore(ast)->stmt_c[ast_stmt_idx(id)]) : AstStmtId{}; }
AstBufId ast_stmt_c_buf(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast_buf_from_idx(astore(ast)->stmt_c[ast_stmt_idx(id)]) : AstBufId{}; }
AstClassId ast_stmt_c_class(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast_class_from_idx(astore(ast)->stmt_c[ast_stmt_idx(id)]) : AstClassId{}; }
SymId ast_stmt_sym(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? astore(ast)->stmt_sym[ast_stmt_idx(id)] : SymId{}; }
AstStmtId ast_stmt_next(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast_stmt_from_idx(astore(ast)->stmt_next[ast_stmt_idx(id)]) : AstStmtId{}; }
AstArgId ast_stmt_arg_begin(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast_arg_from_idx(astore(ast)->stmt_arg_begin[ast_stmt_idx(id)]) : AstArgId{}; }
U32 ast_stmt_arg_count(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? astore(ast)->stmt_arg_count[ast_stmt_idx(id)] : 0; }
U8 ast_stmt_type(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? astore(ast)->stmt_type[ast_stmt_idx(id)] : 0; }
U8 ast_stmt_bt(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? astore(ast)->stmt_bt[ast_stmt_idx(id)] : 0; }
Void ast_set_stmt_dst(Ast* ast, AstStmtId id, SymId dst) noexcept { if (ast_stmt_live(ast, id)) astore(ast)->stmt_dst[ast_stmt_idx(id)] = dst; }
Void ast_set_stmt_slot(Ast* ast, AstStmtId id, AstSlotId slot) noexcept { if (ast_stmt_live(ast, id)) astore(ast)->stmt_slot[ast_stmt_idx(id)] = ast_slot_idx(slot); }
Void ast_set_stmt_a_expr(Ast* ast, AstStmtId id, AstExprId expr) noexcept { if (ast_stmt_live(ast, id)) astore(ast)->stmt_a[ast_stmt_idx(id)] = ast_expr_idx(expr); }
Void ast_set_stmt_b_expr(Ast* ast, AstStmtId id, AstExprId expr) noexcept { if (ast_stmt_live(ast, id)) astore(ast)->stmt_b[ast_stmt_idx(id)] = ast_expr_idx(expr); }
Void ast_set_stmt_c_expr(Ast* ast, AstStmtId id, AstExprId expr) noexcept { if (ast_stmt_live(ast, id)) astore(ast)->stmt_c[ast_stmt_idx(id)] = ast_expr_idx(expr); }
Void ast_set_stmt_b_stmt(Ast* ast, AstStmtId id, AstStmtId next) noexcept { if (ast_stmt_live(ast, id)) astore(ast)->stmt_b[ast_stmt_idx(id)] = ast_stmt_idx(next); }
Void ast_set_stmt_c_stmt(Ast* ast, AstStmtId id, AstStmtId next) noexcept { if (ast_stmt_live(ast, id)) astore(ast)->stmt_c[ast_stmt_idx(id)] = ast_stmt_idx(next); }
Void ast_set_stmt_c_buf(Ast* ast, AstStmtId id, AstBufId buf) noexcept { if (ast_stmt_live(ast, id)) astore(ast)->stmt_c[ast_stmt_idx(id)] = ast_buf_idx(buf); }
Void ast_set_stmt_c_class(Ast* ast, AstStmtId id, AstClassId cls) noexcept { if (ast_stmt_live(ast, id)) astore(ast)->stmt_c[ast_stmt_idx(id)] = ast_class_idx(cls); }
Void ast_set_stmt_sym(Ast* ast, AstStmtId id, SymId name) noexcept { if (ast_stmt_live(ast, id)) astore(ast)->stmt_sym[ast_stmt_idx(id)] = name; }
Void ast_set_stmt_next(Ast* ast, AstStmtId id, AstStmtId next) noexcept { if (ast_stmt_live(ast, id)) astore(ast)->stmt_next[ast_stmt_idx(id)] = ast_stmt_idx(next); }
Void ast_set_stmt_arg_begin(Ast* ast, AstStmtId id, AstArgId begin) noexcept { if (ast_stmt_live(ast, id)) astore(ast)->stmt_arg_begin[ast_stmt_idx(id)] = ast_arg_idx(begin); }
Void ast_set_stmt_arg_count(Ast* ast, AstStmtId id, U32 count) noexcept { if (ast_stmt_live(ast, id)) astore(ast)->stmt_arg_count[ast_stmt_idx(id)] = count; }
Void ast_set_stmt_type(Ast* ast, AstStmtId id, U8 type) noexcept { if (ast_stmt_live(ast, id)) astore(ast)->stmt_type[ast_stmt_idx(id)] = type; }
Void ast_set_stmt_bt(Ast* ast, AstStmtId id, U8 bt) noexcept { if (ast_stmt_live(ast, id)) astore(ast)->stmt_bt[ast_stmt_idx(id)] = bt; }
AstExprId ast_arg_expr(const Ast* ast, AstArgId id) noexcept { return ast_arg_live(ast, id) ? ast_expr_from_idx(astore(ast)->arg_expr[ast_arg_idx(id)]) : AstExprId{}; }
SymId ast_arg_pred(const Ast* ast, AstArgId id) noexcept { return ast_arg_live(ast, id) ? astore(ast)->arg_pred[ast_arg_idx(id)] : SymId{}; }
SymId ast_routine_name(const Ast* ast, AstRoutineId id) noexcept { return ast_routine_live(ast, id) ? astore(ast)->routine_name[ast_routine_idx(id)] : SymId{}; }
AstParamId ast_routine_param_begin(const Ast* ast, AstRoutineId id) noexcept { return ast_routine_live(ast, id) ? ast_param_from_idx(astore(ast)->routine_param_begin[ast_routine_idx(id)]) : AstParamId{}; }
U32 ast_routine_param_count(const Ast* ast, AstRoutineId id) noexcept { return ast_routine_live(ast, id) ? astore(ast)->routine_param_count[ast_routine_idx(id)] : 0; }
AstStmtId ast_routine_entry(const Ast* ast, AstRoutineId id) noexcept { return ast_routine_live(ast, id) ? ast_stmt_from_idx(astore(ast)->routine_entry[ast_routine_idx(id)]) : AstStmtId{}; }
U8 ast_routine_result(const Ast* ast, AstRoutineId id) noexcept { return ast_routine_live(ast, id) ? astore(ast)->routine_result[ast_routine_idx(id)] : 0; }
Void ast_set_routine_result(Ast* ast, AstRoutineId id, U8 result) noexcept { if (ast_routine_live(ast, id)) astore(ast)->routine_result[ast_routine_idx(id)] = result; }
Void ast_set_routine_param_begin(Ast* ast, AstRoutineId id, AstParamId begin) noexcept { if (ast_routine_live(ast, id)) astore(ast)->routine_param_begin[ast_routine_idx(id)] = ast_param_idx(begin); }
Void ast_set_routine_entry(Ast* ast, AstRoutineId id, AstStmtId entry) noexcept { if (ast_routine_live(ast, id)) astore(ast)->routine_entry[ast_routine_idx(id)] = ast_stmt_idx(entry); }
SymId ast_sprite_name(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? astore(ast)->sprite_name[ast_sprite_idx(id)] : SymId{}; }
AstParamId ast_sprite_param_begin(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? ast_param_from_idx(astore(ast)->sprite_param_begin[ast_sprite_idx(id)]) : AstParamId{}; }
U32 ast_sprite_param_count(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? astore(ast)->sprite_param_count[ast_sprite_idx(id)] : 0; }
AstSlotId ast_sprite_slot_begin(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? ast_slot_from_idx(astore(ast)->sprite_slot_begin[ast_sprite_idx(id)]) : AstSlotId{}; }
U32 ast_sprite_slot_count(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? astore(ast)->sprite_slot_count[ast_sprite_idx(id)] : 0; }
AstStmtId ast_sprite_entry(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? ast_stmt_from_idx(astore(ast)->sprite_entry[ast_sprite_idx(id)]) : AstStmtId{}; }
AstClassId ast_sprite_class(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? ast_class_from_idx(astore(ast)->sprite_class[ast_sprite_idx(id)]) : AstClassId{}; }
SymId ast_sprite_class_name(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? astore(ast)->sprite_class_name[ast_sprite_idx(id)] : SymId{}; }
AstSpriteId ast_main_sprite(const Ast* ast) noexcept { return ast == nullptr ? AstSpriteId{} : ast_sprite_from_idx(astore(ast)->main_sprite); }
Void ast_set_sprite_class_name(Ast* ast, AstSpriteId id, SymId name) noexcept { if (ast_sprite_live(ast, id)) astore(ast)->sprite_class_name[ast_sprite_idx(id)] = name; }
Void ast_set_sprite_param_begin(Ast* ast, AstSpriteId id, AstParamId begin) noexcept { if (ast_sprite_live(ast, id)) astore(ast)->sprite_param_begin[ast_sprite_idx(id)] = ast_param_idx(begin); }
Void ast_add_sprite_param(Ast* ast, AstSpriteId id) noexcept { if (ast_sprite_live(ast, id)) astore(ast)->sprite_param_count[ast_sprite_idx(id)] += 1; }
Void ast_add_routine_param(Ast* ast, AstRoutineId id) noexcept { if (ast_routine_live(ast, id)) astore(ast)->routine_param_count[ast_routine_idx(id)] += 1; }
Void ast_set_sprite_entry(Ast* ast, AstSpriteId id, AstStmtId entry) noexcept { if (ast_sprite_live(ast, id)) astore(ast)->sprite_entry[ast_sprite_idx(id)] = ast_stmt_idx(entry); }
Void ast_set_sprite_class(Ast* ast, AstSpriteId id, AstClassId cls) noexcept { if (ast_sprite_live(ast, id)) astore(ast)->sprite_class[ast_sprite_idx(id)] = ast_class_idx(cls); }
Void ast_set_sprite_slot_begin(Ast* ast, AstSpriteId id, AstSlotId begin) noexcept { if (ast_sprite_live(ast, id)) astore(ast)->sprite_slot_begin[ast_sprite_idx(id)] = ast_slot_idx(begin); }
Void ast_set_sprite_slot_count(Ast* ast, AstSpriteId id, U32 count) noexcept { if (ast_sprite_live(ast, id)) astore(ast)->sprite_slot_count[ast_sprite_idx(id)] = count; }
Void ast_add_sprite_slot(Ast* ast, AstSpriteId id) noexcept { if (ast_sprite_live(ast, id)) astore(ast)->sprite_slot_count[ast_sprite_idx(id)] += 1; }
Void ast_set_main_sprite(Ast* ast, AstSpriteId id) noexcept { if (ast != nullptr) astore(ast)->main_sprite = ast_sprite_idx(id); }
SymId ast_class_name(const Ast* ast, AstClassId id) noexcept { return ast_class_live(ast, id) ? astore(ast)->class_name[ast_class_idx(id)] : SymId{}; }
U32 ast_class_slot_count(const Ast* ast, AstClassId id) noexcept { return ast_class_live(ast, id) ? astore(ast)->class_slot_count[ast_class_idx(id)] : 0; }
SymId ast_buf_name(const Ast* ast, AstBufId id) noexcept { return ast_buf_live(ast, id) ? astore(ast)->buf_name[ast_buf_idx(id)] : SymId{}; }
U8 ast_buf_bt(const Ast* ast, AstBufId id) noexcept { return ast_buf_live(ast, id) ? astore(ast)->buf_bt[ast_buf_idx(id)] : 0; }
U8 ast_buf_kind(const Ast* ast, AstBufId id) noexcept { return ast_buf_live(ast, id) ? astore(ast)->buf_kind[ast_buf_idx(id)] : 0; }
U32 ast_buf_size(const Ast* ast, AstBufId id) noexcept { return ast_buf_live(ast, id) ? astore(ast)->buf_size[ast_buf_idx(id)] : 0; }
Void ast_set_buf_bt(Ast* ast, AstBufId id, U8 bt) noexcept { if (ast_buf_live(ast, id)) astore(ast)->buf_bt[ast_buf_idx(id)] = bt; }
Void ast_set_buf_kind(Ast* ast, AstBufId id, U8 kind) noexcept { if (ast_buf_live(ast, id)) astore(ast)->buf_kind[ast_buf_idx(id)] = kind; }
Void ast_set_buf_size(Ast* ast, AstBufId id, U32 size) noexcept { if (ast_buf_live(ast, id)) astore(ast)->buf_size[ast_buf_idx(id)] = size; }
SymId ast_param_name(const Ast* ast, AstParamId id) noexcept { return ast_param_live(ast, id) ? astore(ast)->param_name[ast_param_idx(id)] : SymId{}; }
U8 ast_param_type(const Ast* ast, AstParamId id) noexcept { return ast_param_live(ast, id) ? astore(ast)->param_type[ast_param_idx(id)] : 0; }
AstClassId ast_param_class(const Ast* ast, AstParamId id) noexcept { return ast_param_live(ast, id) ? ast_class_from_idx(astore(ast)->param_class[ast_param_idx(id)]) : AstClassId{}; }
SymId ast_param_class_name(const Ast* ast, AstParamId id) noexcept { return ast_param_live(ast, id) ? astore(ast)->param_class_name[ast_param_idx(id)] : SymId{}; }
U8 ast_param_bt(const Ast* ast, AstParamId id) noexcept { return ast_param_live(ast, id) ? astore(ast)->param_bt[ast_param_idx(id)] : 0; }
Void ast_set_param_type(Ast* ast, AstParamId id, U8 type) noexcept { if (ast_param_live(ast, id)) astore(ast)->param_type[ast_param_idx(id)] = type; }
Void ast_set_param_class(Ast* ast, AstParamId id, AstClassId cls) noexcept { if (ast_param_live(ast, id)) astore(ast)->param_class[ast_param_idx(id)] = ast_class_idx(cls); }
Void ast_set_param_class_name(Ast* ast, AstParamId id, SymId name) noexcept { if (ast_param_live(ast, id)) astore(ast)->param_class_name[ast_param_idx(id)] = name; }
Void ast_set_param_bt(Ast* ast, AstParamId id, U8 bt) noexcept { if (ast_param_live(ast, id)) astore(ast)->param_bt[ast_param_idx(id)] = bt; }
AstSpriteId ast_slot_sprite(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? ast_sprite_from_idx(astore(ast)->slot_sprite[ast_slot_idx(id)]) : AstSpriteId{}; }
SymId ast_slot_owner_name(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? astore(ast)->slot_owner_name[ast_slot_idx(id)] : SymId{}; }
SymId ast_slot_name(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? astore(ast)->slot_name[ast_slot_idx(id)] : SymId{}; }
AstClassId ast_slot_class(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? ast_class_from_idx(astore(ast)->slot_class[ast_slot_idx(id)]) : AstClassId{}; }
U32 ast_slot_offset(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? astore(ast)->slot_offset[ast_slot_idx(id)] : 0; }
U8 ast_slot_type(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? astore(ast)->slot_type[ast_slot_idx(id)] : 0; }
U8 ast_slot_bt(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? astore(ast)->slot_bt[ast_slot_idx(id)] : 0; }
I64 ast_slot_init_data(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? astore(ast)->slot_init_data[ast_slot_idx(id)] : 0; }
U8 ast_slot_init_kind(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? astore(ast)->slot_init_kind[ast_slot_idx(id)] : 0; }
Void ast_set_slot_sprite(Ast* ast, AstSlotId id, AstSpriteId sprite) noexcept { if (ast_slot_live(ast, id)) astore(ast)->slot_sprite[ast_slot_idx(id)] = ast_sprite_idx(sprite); }
Void ast_set_slot_type(Ast* ast, AstSlotId id, U8 type) noexcept { if (ast_slot_live(ast, id)) astore(ast)->slot_type[ast_slot_idx(id)] = type; }
Void ast_set_slot_bt(Ast* ast, AstSlotId id, U8 bt) noexcept { if (ast_slot_live(ast, id)) astore(ast)->slot_bt[ast_slot_idx(id)] = bt; }
Void ast_set_slot_init_data(Ast* ast, AstSlotId id, I64 data) noexcept { if (ast_slot_live(ast, id)) astore(ast)->slot_init_data[ast_slot_idx(id)] = data; }
Void ast_set_slot_init_kind(Ast* ast, AstSlotId id, U8 kind) noexcept { if (ast_slot_live(ast, id)) astore(ast)->slot_init_kind[ast_slot_idx(id)] = kind; }
AstArgId ast_arg_end(const Ast* ast) noexcept { return ast == nullptr ? AstArgId{} : ast_arg_from_idx(astore(ast)->arg_count); }
AstParamId ast_param_end(const Ast* ast) noexcept { return ast == nullptr ? AstParamId{} : ast_param_from_idx(astore(ast)->param_count); }
Void ast_stmt_mark(U8* seen, AstStmtId id) noexcept { if (seen != nullptr && !ast_stmt_none(id)) seen[ast_stmt_idx(id)] = 1; }
Bool ast_stmt_marked(const U8* seen, AstStmtId id) noexcept { return seen != nullptr && !ast_stmt_none(id) && seen[ast_stmt_idx(id)] != 0; }
Void ast_expr_mark(U8* seen, AstExprId id) noexcept { if (seen != nullptr && !ast_expr_none(id)) seen[ast_expr_idx(id)] = 1; }
Bool ast_expr_marked(const U8* seen, AstExprId id) noexcept { return seen != nullptr && !ast_expr_none(id) && seen[ast_expr_idx(id)] != 0; }

AstExprId ast_expr_first(const Ast* ast) noexcept { return ast != nullptr && astore(ast)->expr_count != 0 ? ast_expr_from_idx(0) : AstExprId{}; }
AstStmtId ast_stmt_first(const Ast* ast) noexcept { return ast != nullptr && astore(ast)->stmt_count != 0 ? ast_stmt_from_idx(0) : AstStmtId{}; }
AstRoutineId ast_routine_first(const Ast* ast) noexcept { return ast != nullptr && astore(ast)->routine_count != 0 ? ast_routine_from_idx(0) : AstRoutineId{}; }
AstSpriteId ast_sprite_first(const Ast* ast) noexcept { return ast != nullptr && astore(ast)->sprite_count != 0 ? ast_sprite_from_idx(0) : AstSpriteId{}; }
AstClassId ast_class_first(const Ast* ast) noexcept { return ast != nullptr && astore(ast)->class_count != 0 ? ast_class_from_idx(0) : AstClassId{}; }
AstBufId ast_buf_first(const Ast* ast) noexcept { return ast != nullptr && astore(ast)->buf_count != 0 ? ast_buf_from_idx(0) : AstBufId{}; }
AstParamId ast_param_first(const Ast* ast) noexcept { return ast != nullptr && astore(ast)->param_count != 0 ? ast_param_from_idx(0) : AstParamId{}; }
AstSlotId ast_slot_first(const Ast* ast) noexcept { return ast != nullptr && astore(ast)->slot_count != 0 ? ast_slot_from_idx(0) : AstSlotId{}; }
AstArgId ast_arg_first(const Ast* ast) noexcept { return ast != nullptr && astore(ast)->arg_count != 0 ? ast_arg_from_idx(0) : AstArgId{}; }
AstExprId ast_next_expr(const Ast* ast, AstExprId id) noexcept { if (!ast_expr_live(ast, id)) return AstExprId{}; U32 n = ast_expr_idx(id) + 1u; return n < astore(ast)->expr_count ? ast_expr_from_idx(n) : AstExprId{}; }
AstStmtId ast_next_stmt(const Ast* ast, AstStmtId id) noexcept { if (!ast_stmt_live(ast, id)) return AstStmtId{}; U32 n = ast_stmt_idx(id) + 1u; return n < astore(ast)->stmt_count ? ast_stmt_from_idx(n) : AstStmtId{}; }
AstRoutineId ast_next_routine(const Ast* ast, AstRoutineId id) noexcept { if (!ast_routine_live(ast, id)) return AstRoutineId{}; U32 n = ast_routine_idx(id) + 1u; return n < astore(ast)->routine_count ? ast_routine_from_idx(n) : AstRoutineId{}; }
AstSpriteId ast_next_sprite(const Ast* ast, AstSpriteId id) noexcept { if (!ast_sprite_live(ast, id)) return AstSpriteId{}; U32 n = ast_sprite_idx(id) + 1u; return n < astore(ast)->sprite_count ? ast_sprite_from_idx(n) : AstSpriteId{}; }
AstClassId ast_next_class(const Ast* ast, AstClassId id) noexcept { if (!ast_class_live(ast, id)) return AstClassId{}; U32 n = ast_class_idx(id) + 1u; return n < astore(ast)->class_count ? ast_class_from_idx(n) : AstClassId{}; }
AstBufId ast_next_buf(const Ast* ast, AstBufId id) noexcept { if (!ast_buf_live(ast, id)) return AstBufId{}; U32 n = ast_buf_idx(id) + 1u; return n < astore(ast)->buf_count ? ast_buf_from_idx(n) : AstBufId{}; }
AstParamId ast_next_param(const Ast* ast, AstParamId id) noexcept { if (!ast_param_live(ast, id)) return AstParamId{}; U32 n = ast_param_idx(id) + 1u; return n < astore(ast)->param_count ? ast_param_from_idx(n) : AstParamId{}; }
AstSlotId ast_next_slot(const Ast* ast, AstSlotId id) noexcept { if (!ast_slot_live(ast, id)) return AstSlotId{}; U32 n = ast_slot_idx(id) + 1u; return n < astore(ast)->slot_count ? ast_slot_from_idx(n) : AstSlotId{}; }
AstArgId ast_next_arg(const Ast* ast, AstArgId id) noexcept { if (!ast_arg_live(ast, id)) return AstArgId{}; U32 n = ast_arg_idx(id) + 1u; return n < astore(ast)->arg_count ? ast_arg_from_idx(n) : AstArgId{}; }
AstParamId ast_routine_param_first(const Ast* ast, AstRoutineId routine) noexcept { return ast_routine_param_count(ast, routine) == 0 ? AstParamId{} : ast_routine_param_begin(ast, routine); }
AstParamId ast_sprite_param_first(const Ast* ast, AstSpriteId sprite) noexcept { return ast_sprite_param_count(ast, sprite) == 0 ? AstParamId{} : ast_sprite_param_begin(ast, sprite); }
AstParamId ast_routine_param_next(const Ast* ast, AstRoutineId routine, AstParamId id) noexcept {
    AstParamId next = ast_next_param(ast, id);
    if (ast_param_none(next)) return AstParamId{};
    AstParamId begin = ast_routine_param_begin(ast, routine);
    U32 off = ast_param_idx(next) - ast_param_idx(begin);
    return off < ast_routine_param_count(ast, routine) ? next : AstParamId{};
}
AstParamId ast_sprite_param_next(const Ast* ast, AstSpriteId sprite, AstParamId id) noexcept {
    AstParamId next = ast_next_param(ast, id);
    if (ast_param_none(next)) return AstParamId{};
    AstParamId begin = ast_sprite_param_begin(ast, sprite);
    U32 off = ast_param_idx(next) - ast_param_idx(begin);
    return off < ast_sprite_param_count(ast, sprite) ? next : AstParamId{};
}
AstArgId ast_stmt_arg_first(const Ast* ast, AstStmtId stmt) noexcept { return ast_stmt_arg_count(ast, stmt) == 0 ? AstArgId{} : ast_stmt_arg_begin(ast, stmt); }
AstArgId ast_stmt_arg_next(const Ast* ast, AstStmtId stmt, AstArgId id) noexcept {
    AstArgId next = ast_next_arg(ast, id);
    if (ast_arg_none(next)) return AstArgId{};
    AstArgId begin = ast_stmt_arg_begin(ast, stmt);
    U32 off = ast_arg_idx(next) - ast_arg_idx(begin);
    return off < ast_stmt_arg_count(ast, stmt) ? next : AstArgId{};
}
Bool ast_routine_too_many(const Ast* ast) noexcept { return ast != nullptr && astore(ast)->routine_count > 256u; }
Bool ast_sprite_too_many(const Ast* ast) noexcept { return ast != nullptr && astore(ast)->sprite_count > 256u; }
Bool ast_param_none(AstParamId id) noexcept { return ast_param_idx(id) == id_none(); }
Bool ast_arg_none(AstArgId id) noexcept { return ast_arg_idx(id) == id_none(); }

AstStmtId ast_last_stmt(const Ast* ast) noexcept { return ast == nullptr || astore(ast)->stmt_count == 0 ? AstStmtId{} : ast_stmt_from_idx(astore(ast)->stmt_count - 1u); }
Void ast_expr_store(Void* table, U32 bytes, AstExprId id, const Void* value) noexcept {
    if (table == nullptr || value == nullptr || ast_expr_none(id)) return;
    mem_copy(static_cast<U8*>(table) + static_cast<Size>(ast_expr_idx(id)) * bytes, value, bytes);
}
Void ast_expr_load(const Void* table, U32 bytes, AstExprId id, Void* value) noexcept {
    if (table == nullptr || value == nullptr || ast_expr_none(id)) return;
    mem_copy(value, static_cast<const U8*>(table) + static_cast<Size>(ast_expr_idx(id)) * bytes, bytes);
}
Void ast_stmt_store(Void* table, U32 bytes, AstStmtId id, const Void* value) noexcept {
    if (table == nullptr || value == nullptr || ast_stmt_none(id)) return;
    mem_copy(static_cast<U8*>(table) + static_cast<Size>(ast_stmt_idx(id)) * bytes, value, bytes);
}
Void ast_stmt_load(const Void* table, U32 bytes, AstStmtId id, Void* value) noexcept {
    if (table == nullptr || value == nullptr || ast_stmt_none(id)) return;
    mem_copy(value, static_cast<const U8*>(table) + static_cast<Size>(ast_stmt_idx(id)) * bytes, bytes);
}
Void ast_reset_slots(Ast* ast) noexcept { if (ast != nullptr) astore(ast)->slot_count = 0; }
Void ast_index_slots(Ast* ast) noexcept { if (ast != nullptr) astore(ast)->slots_indexed = 1; }
Bool ast_slots_indexed(const Ast* ast) noexcept { return ast != nullptr && astore(ast)->slots_indexed != 0; }
U32 ast_prec_count(const Ast* ast) noexcept { return ast == nullptr ? 0 : astore(ast)->prec_count; }
AstOpPrec ast_prec_at(const Ast* ast, U32 i) noexcept { return ast == nullptr || i >= astore(ast)->prec_count ? AstOpPrec{} : astore(ast)->prec[i]; }
U32 ast_keyword_count(const Ast* ast) noexcept { return ast == nullptr ? 0 : astore(ast)->keyword_count; }
AstKeyword ast_keyword_at(const Ast* ast, U32 i) noexcept { return ast == nullptr || i >= astore(ast)->keyword_count ? AstKeyword{} : astore(ast)->keyword[i]; }
Status ast_stmt_bits_init(IdBitSet* set, const Ast* ast) noexcept { return id_bitset_init(set, ast == nullptr ? nullptr : astore(ast)->arena, ast == nullptr ? 0 : astore(ast)->stmt_count); }
Status ast_expr_bits_init(IdBitSet* set, const Ast* ast) noexcept { return id_bitset_init(set, ast == nullptr ? nullptr : astore(ast)->arena, ast == nullptr ? 0 : astore(ast)->expr_count); }
Void ast_stmt_bits_mark(IdBitSet* set, AstStmtId id) noexcept { id_bitset_mark_raw(set, ast_stmt_idx(id)); }
Bool ast_stmt_bits_marked(const IdBitSet* set, AstStmtId id) noexcept { return id_bitset_marked_raw(set, ast_stmt_idx(id)); }
Void ast_expr_bits_mark(IdBitSet* set, AstExprId id) noexcept { id_bitset_mark_raw(set, ast_expr_idx(id)); }
Bool ast_expr_bits_marked(const IdBitSet* set, AstExprId id) noexcept { return id_bitset_marked_raw(set, ast_expr_idx(id)); }
Status ast_stmt_map_init(IdMap* map, const Ast* ast, U32 elem_size) noexcept { return id_map_init(map, ast == nullptr ? nullptr : astore(ast)->arena, elem_size, ast == nullptr ? 0 : astore(ast)->stmt_count); }
Status ast_expr_map_init(IdMap* map, const Ast* ast, U32 elem_size) noexcept { return id_map_init(map, ast == nullptr ? nullptr : astore(ast)->arena, elem_size, ast == nullptr ? 0 : astore(ast)->expr_count); }
Void ast_stmt_map_set(IdMap* map, AstStmtId id, const Void* value) noexcept { id_map_set_raw(map, ast_stmt_idx(id), value); }
Void ast_stmt_map_get(const IdMap* map, AstStmtId id, Void* value) noexcept { id_map_get_raw(map, ast_stmt_idx(id), value); }
Void ast_expr_map_set(IdMap* map, AstExprId id, const Void* value) noexcept { id_map_set_raw(map, ast_expr_idx(id), value); }
Void ast_expr_map_get(const IdMap* map, AstExprId id, Void* value) noexcept { id_map_get_raw(map, ast_expr_idx(id), value); }
AstStmtId ast_unit_stmt_first(const Ast* ast, AstStmtId begin) noexcept { return ast_stmt_live(ast, begin) ? begin : AstStmtId{}; }
AstStmtId ast_unit_stmt_next(const Ast* ast, AstStmtId id) noexcept { return ast_next_stmt(ast, id); }
Arena* ast_arena(const Ast* ast) noexcept { return ast == nullptr ? nullptr : astore(ast)->arena; }
SymTab* ast_syms(const Ast* ast) noexcept { return ast == nullptr ? nullptr : astore(ast)->syms; }
ScopeGraph* ast_names(const Ast* ast) noexcept { return ast == nullptr ? nullptr : astore(ast)->names; }
Void ast_set_names(Ast* ast, ScopeGraph* names) noexcept { if (ast != nullptr) astore(ast)->names = names; }
U32 ast_stmt_count(const Ast* ast) noexcept { return ast == nullptr ? 0 : astore(ast)->stmt_count; }
U32 ast_expr_count(const Ast* ast) noexcept { return ast == nullptr ? 0 : astore(ast)->expr_count; }
U32 ast_routine_count(const Ast* ast) noexcept { return ast == nullptr ? 0 : astore(ast)->routine_count; }
U32 ast_sprite_count(const Ast* ast) noexcept { return ast == nullptr ? 0 : astore(ast)->sprite_count; }
} // namespace pe
