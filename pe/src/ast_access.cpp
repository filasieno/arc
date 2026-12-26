#include "ast_store.hpp"
#include "id_store.hpp"

namespace pe {

Bool ast_expr_none(AstExprId id) noexcept { return AstStore::expr(id) == id_none(); }
Bool ast_stmt_none(AstStmtId id) noexcept { return AstStore::stmt(id) == id_none(); }
Bool ast_routine_none(AstRoutineId id) noexcept { return AstStore::routine(id) == id_none(); }
Bool ast_sprite_none(AstSpriteId id) noexcept { return AstStore::sprite(id) == id_none(); }
Bool ast_class_none(AstClassId id) noexcept { return AstStore::cls(id) == id_none(); }
Bool ast_buf_none(AstBufId id) noexcept { return AstStore::buf(id) == id_none(); }
Bool ast_slot_none(AstSlotId id) noexcept { return AstStore::slot(id) == id_none(); }
Bool operator==(AstExprId a, AstExprId b) noexcept { return AstStore::expr(a) == AstStore::expr(b); }
Bool operator!=(AstExprId a, AstExprId b) noexcept { return AstStore::expr(a) != AstStore::expr(b); }
Bool operator==(AstStmtId a, AstStmtId b) noexcept { return AstStore::stmt(a) == AstStore::stmt(b); }
Bool operator!=(AstStmtId a, AstStmtId b) noexcept { return AstStore::stmt(a) != AstStore::stmt(b); }
Bool operator==(AstRoutineId a, AstRoutineId b) noexcept { return AstStore::routine(a) == AstStore::routine(b); }
Bool operator!=(AstRoutineId a, AstRoutineId b) noexcept { return AstStore::routine(a) != AstStore::routine(b); }
Bool operator==(AstSpriteId a, AstSpriteId b) noexcept { return AstStore::sprite(a) == AstStore::sprite(b); }
Bool operator!=(AstSpriteId a, AstSpriteId b) noexcept { return AstStore::sprite(a) != AstStore::sprite(b); }
Bool operator==(AstClassId a, AstClassId b) noexcept { return AstStore::cls(a) == AstStore::cls(b); }
Bool operator!=(AstClassId a, AstClassId b) noexcept { return AstStore::cls(a) != AstStore::cls(b); }
Bool operator==(AstBufId a, AstBufId b) noexcept { return AstStore::buf(a) == AstStore::buf(b); }
Bool operator!=(AstBufId a, AstBufId b) noexcept { return AstStore::buf(a) != AstStore::buf(b); }
Bool operator==(AstSlotId a, AstSlotId b) noexcept { return AstStore::slot(a) == AstStore::slot(b); }
Bool operator!=(AstSlotId a, AstSlotId b) noexcept { return AstStore::slot(a) != AstStore::slot(b); }
Bool operator==(AstParamId a, AstParamId b) noexcept { return AstStore::param(a) == AstStore::param(b); }
Bool operator!=(AstParamId a, AstParamId b) noexcept { return AstStore::param(a) != AstStore::param(b); }
Bool operator==(AstArgId a, AstArgId b) noexcept { return AstStore::arg(a) == AstStore::arg(b); }
Bool operator!=(AstArgId a, AstArgId b) noexcept { return AstStore::arg(a) != AstStore::arg(b); }
Bool ast_expr_live(const Ast* ast, AstExprId id) noexcept { return ast != nullptr && AstStore::expr(id) < ast->expr_count; }
Bool ast_stmt_live(const Ast* ast, AstStmtId id) noexcept { return ast != nullptr && AstStore::stmt(id) < ast->stmt_count; }
Bool ast_routine_live(const Ast* ast, AstRoutineId id) noexcept { return ast != nullptr && AstStore::routine(id) < ast->routine_count; }
Bool ast_sprite_live(const Ast* ast, AstSpriteId id) noexcept { return ast != nullptr && AstStore::sprite(id) < ast->sprite_count; }
Bool ast_class_live(const Ast* ast, AstClassId id) noexcept { return ast != nullptr && AstStore::cls(id) < ast->class_count; }
Bool ast_buf_live(const Ast* ast, AstBufId id) noexcept { return ast != nullptr && AstStore::buf(id) < ast->buf_count; }
Bool ast_param_live(const Ast* ast, AstParamId id) noexcept { return ast != nullptr && AstStore::param(id) < ast->param_count; }
Bool ast_slot_live(const Ast* ast, AstSlotId id) noexcept { return ast != nullptr && AstStore::slot(id) < ast->slot_count; }
Bool ast_arg_live(const Ast* ast, AstArgId id) noexcept { return ast != nullptr && AstStore::arg(id) < ast->arg_count; }
AstParamId ast_last_param(const Ast* ast) noexcept { return ast == nullptr || ast->param_count == 0 ? AstParamId{} : AstStore::make_param(ast->param_count - 1u); }
AstSlotId ast_last_slot(const Ast* ast) noexcept { return ast == nullptr || ast->slot_count == 0 ? AstSlotId{} : AstStore::make_slot(ast->slot_count - 1u); }
U8 ast_expr_op(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? ast->expr_op[AstStore::expr(id)] : 0; }
U8 ast_expr_kind(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? ast->expr_kind[AstStore::expr(id)] : 0; }
U8 ast_expr_type(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? ast->expr_type[AstStore::expr(id)] : 0; }
I64 ast_expr_payload(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? ast->expr_payload[AstStore::expr(id)] : 0; }
SymId ast_expr_name(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? ast->expr_name[AstStore::expr(id)] : SymId{0xffffffffu}; }
AstExprId ast_expr_a(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? AstStore::make_expr(ast->expr_a[AstStore::expr(id)]) : AstExprId{}; }
AstExprId ast_expr_b(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? AstStore::make_expr(ast->expr_b[AstStore::expr(id)]) : AstExprId{}; }
AstExprId ast_expr_select_alt(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? AstStore::make_expr(static_cast<U32>(ast->expr_payload[AstStore::expr(id)])) : AstExprId{}; }
AstSlotId ast_expr_slot(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? AstStore::make_slot(static_cast<U32>(ast->expr_payload[AstStore::expr(id)])) : AstSlotId{}; }
AstBufId ast_expr_buf(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? AstStore::make_buf(static_cast<U32>(ast->expr_payload[AstStore::expr(id)])) : AstBufId{}; }
Void ast_set_expr_kind(Ast* ast, AstExprId id, U8 kind) noexcept { if (ast_expr_live(ast, id)) ast->expr_kind[AstStore::expr(id)] = kind; }
Void ast_set_expr_type(Ast* ast, AstExprId id, U8 type) noexcept { if (ast_expr_live(ast, id)) ast->expr_type[AstStore::expr(id)] = type; }
Void ast_set_expr_payload(Ast* ast, AstExprId id, I64 payload) noexcept { if (ast_expr_live(ast, id)) ast->expr_payload[AstStore::expr(id)] = payload; }
Void ast_set_expr_name(Ast* ast, AstExprId id, SymId name) noexcept { if (ast_expr_live(ast, id)) ast->expr_name[AstStore::expr(id)] = name; }
Void ast_set_expr_a(Ast* ast, AstExprId id, AstExprId a) noexcept { if (ast_expr_live(ast, id)) ast->expr_a[AstStore::expr(id)] = AstStore::expr(a); }
Void ast_set_expr_b(Ast* ast, AstExprId id, AstExprId b) noexcept { if (ast_expr_live(ast, id)) ast->expr_b[AstStore::expr(id)] = AstStore::expr(b); }
Void ast_set_expr_select_alt(Ast* ast, AstExprId id, AstExprId alt) noexcept { if (ast_expr_live(ast, id)) ast->expr_payload[AstStore::expr(id)] = static_cast<I64>(AstStore::expr(alt)); }
Void ast_set_expr_slot(Ast* ast, AstExprId id, AstSlotId slot) noexcept { if (ast_expr_live(ast, id)) ast->expr_payload[AstStore::expr(id)] = static_cast<I64>(AstStore::slot(slot)); }
Void ast_set_expr_buf(Ast* ast, AstExprId id, AstBufId buf) noexcept { if (ast_expr_live(ast, id)) ast->expr_payload[AstStore::expr(id)] = static_cast<I64>(AstStore::buf(buf)); }
U8 ast_stmt_op(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast->stmt_op[AstStore::stmt(id)] : 0; }
SymId ast_stmt_dst(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast->stmt_dst[AstStore::stmt(id)] : SymId{0xffffffffu}; }
AstSlotId ast_stmt_slot(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstStore::make_slot(ast->stmt_slot[AstStore::stmt(id)]) : AstSlotId{}; }
AstExprId ast_stmt_a_expr(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstStore::make_expr(ast->stmt_a[AstStore::stmt(id)]) : AstExprId{}; }
AstExprId ast_stmt_b_expr(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstStore::make_expr(ast->stmt_b[AstStore::stmt(id)]) : AstExprId{}; }
AstExprId ast_stmt_c_expr(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstStore::make_expr(ast->stmt_c[AstStore::stmt(id)]) : AstExprId{}; }
AstStmtId ast_stmt_b_stmt(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstStore::make_stmt(ast->stmt_b[AstStore::stmt(id)]) : AstStmtId{}; }
AstStmtId ast_stmt_c_stmt(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstStore::make_stmt(ast->stmt_c[AstStore::stmt(id)]) : AstStmtId{}; }
AstBufId ast_stmt_c_buf(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstStore::make_buf(ast->stmt_c[AstStore::stmt(id)]) : AstBufId{}; }
AstClassId ast_stmt_c_class(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstStore::make_class(ast->stmt_c[AstStore::stmt(id)]) : AstClassId{}; }
SymId ast_stmt_sym(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast->stmt_sym[AstStore::stmt(id)] : SymId{0xffffffffu}; }
AstStmtId ast_stmt_next(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstStore::make_stmt(ast->stmt_next[AstStore::stmt(id)]) : AstStmtId{}; }
AstArgId ast_stmt_arg_begin(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstStore::make_arg(ast->stmt_arg_begin[AstStore::stmt(id)]) : AstArgId{}; }
U32 ast_stmt_arg_count(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast->stmt_arg_count[AstStore::stmt(id)] : 0; }
U8 ast_stmt_type(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast->stmt_type[AstStore::stmt(id)] : 0; }
U8 ast_stmt_bt(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast->stmt_bt[AstStore::stmt(id)] : 0; }
Void ast_set_stmt_dst(Ast* ast, AstStmtId id, SymId dst) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_dst[AstStore::stmt(id)] = dst; }
Void ast_set_stmt_slot(Ast* ast, AstStmtId id, AstSlotId slot) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_slot[AstStore::stmt(id)] = AstStore::slot(slot); }
Void ast_set_stmt_a_expr(Ast* ast, AstStmtId id, AstExprId expr) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_a[AstStore::stmt(id)] = AstStore::expr(expr); }
Void ast_set_stmt_b_expr(Ast* ast, AstStmtId id, AstExprId expr) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_b[AstStore::stmt(id)] = AstStore::expr(expr); }
Void ast_set_stmt_c_expr(Ast* ast, AstStmtId id, AstExprId expr) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_c[AstStore::stmt(id)] = AstStore::expr(expr); }
Void ast_set_stmt_b_stmt(Ast* ast, AstStmtId id, AstStmtId next) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_b[AstStore::stmt(id)] = AstStore::stmt(next); }
Void ast_set_stmt_c_stmt(Ast* ast, AstStmtId id, AstStmtId next) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_c[AstStore::stmt(id)] = AstStore::stmt(next); }
Void ast_set_stmt_c_buf(Ast* ast, AstStmtId id, AstBufId buf) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_c[AstStore::stmt(id)] = AstStore::buf(buf); }
Void ast_set_stmt_c_class(Ast* ast, AstStmtId id, AstClassId cls) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_c[AstStore::stmt(id)] = AstStore::cls(cls); }
Void ast_set_stmt_sym(Ast* ast, AstStmtId id, SymId name) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_sym[AstStore::stmt(id)] = name; }
Void ast_set_stmt_next(Ast* ast, AstStmtId id, AstStmtId next) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_next[AstStore::stmt(id)] = AstStore::stmt(next); }
Void ast_set_stmt_arg_begin(Ast* ast, AstStmtId id, AstArgId begin) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_arg_begin[AstStore::stmt(id)] = AstStore::arg(begin); }
Void ast_set_stmt_arg_count(Ast* ast, AstStmtId id, U32 count) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_arg_count[AstStore::stmt(id)] = count; }
Void ast_set_stmt_type(Ast* ast, AstStmtId id, U8 type) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_type[AstStore::stmt(id)] = type; }
Void ast_set_stmt_bt(Ast* ast, AstStmtId id, U8 bt) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_bt[AstStore::stmt(id)] = bt; }
AstExprId ast_arg_expr(const Ast* ast, AstArgId id) noexcept { return ast_arg_live(ast, id) ? AstStore::make_expr(ast->arg_expr[AstStore::arg(id)]) : AstExprId{}; }
SymId ast_arg_pred(const Ast* ast, AstArgId id) noexcept { return ast_arg_live(ast, id) ? ast->arg_pred[AstStore::arg(id)] : SymId{0xffffffffu}; }
SymId ast_routine_name(const Ast* ast, AstRoutineId id) noexcept { return ast_routine_live(ast, id) ? ast->routine_name[AstStore::routine(id)] : SymId{0xffffffffu}; }
AstParamId ast_routine_param_begin(const Ast* ast, AstRoutineId id) noexcept { return ast_routine_live(ast, id) ? AstStore::make_param(ast->routine_param_begin[AstStore::routine(id)]) : AstParamId{}; }
U32 ast_routine_param_count(const Ast* ast, AstRoutineId id) noexcept { return ast_routine_live(ast, id) ? ast->routine_param_count[AstStore::routine(id)] : 0; }
AstStmtId ast_routine_entry(const Ast* ast, AstRoutineId id) noexcept { return ast_routine_live(ast, id) ? AstStore::make_stmt(ast->routine_entry[AstStore::routine(id)]) : AstStmtId{}; }
U8 ast_routine_result(const Ast* ast, AstRoutineId id) noexcept { return ast_routine_live(ast, id) ? ast->routine_result[AstStore::routine(id)] : 0; }
Void ast_set_routine_result(Ast* ast, AstRoutineId id, U8 result) noexcept { if (ast_routine_live(ast, id)) ast->routine_result[AstStore::routine(id)] = result; }
Void ast_set_routine_param_begin(Ast* ast, AstRoutineId id, AstParamId begin) noexcept { if (ast_routine_live(ast, id)) ast->routine_param_begin[AstStore::routine(id)] = AstStore::param(begin); }
Void ast_set_routine_entry(Ast* ast, AstRoutineId id, AstStmtId entry) noexcept { if (ast_routine_live(ast, id)) ast->routine_entry[AstStore::routine(id)] = AstStore::stmt(entry); }
SymId ast_sprite_name(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? ast->sprite_name[AstStore::sprite(id)] : SymId{0xffffffffu}; }
AstParamId ast_sprite_param_begin(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? AstStore::make_param(ast->sprite_param_begin[AstStore::sprite(id)]) : AstParamId{}; }
U32 ast_sprite_param_count(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? ast->sprite_param_count[AstStore::sprite(id)] : 0; }
AstSlotId ast_sprite_slot_begin(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? AstStore::make_slot(ast->sprite_slot_begin[AstStore::sprite(id)]) : AstSlotId{}; }
U32 ast_sprite_slot_count(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? ast->sprite_slot_count[AstStore::sprite(id)] : 0; }
AstStmtId ast_sprite_entry(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? AstStore::make_stmt(ast->sprite_entry[AstStore::sprite(id)]) : AstStmtId{}; }
AstClassId ast_sprite_class(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? AstStore::make_class(ast->sprite_class[AstStore::sprite(id)]) : AstClassId{}; }
SymId ast_sprite_class_name(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? ast->sprite_class_name[AstStore::sprite(id)] : SymId{0xffffffffu}; }
AstSpriteId ast_main_sprite(const Ast* ast) noexcept { return ast == nullptr ? AstSpriteId{} : AstStore::make_sprite(ast->main_sprite); }
Void ast_set_sprite_class_name(Ast* ast, AstSpriteId id, SymId name) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_class_name[AstStore::sprite(id)] = name; }
Void ast_set_sprite_param_begin(Ast* ast, AstSpriteId id, AstParamId begin) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_param_begin[AstStore::sprite(id)] = AstStore::param(begin); }
Void ast_add_sprite_param(Ast* ast, AstSpriteId id) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_param_count[AstStore::sprite(id)] += 1; }
Void ast_add_routine_param(Ast* ast, AstRoutineId id) noexcept { if (ast_routine_live(ast, id)) ast->routine_param_count[AstStore::routine(id)] += 1; }
Void ast_set_sprite_entry(Ast* ast, AstSpriteId id, AstStmtId entry) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_entry[AstStore::sprite(id)] = AstStore::stmt(entry); }
Void ast_set_sprite_class(Ast* ast, AstSpriteId id, AstClassId cls) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_class[AstStore::sprite(id)] = AstStore::cls(cls); }
Void ast_set_sprite_slot_begin(Ast* ast, AstSpriteId id, AstSlotId begin) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_slot_begin[AstStore::sprite(id)] = AstStore::slot(begin); }
Void ast_set_sprite_slot_count(Ast* ast, AstSpriteId id, U32 count) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_slot_count[AstStore::sprite(id)] = count; }
Void ast_add_sprite_slot(Ast* ast, AstSpriteId id) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_slot_count[AstStore::sprite(id)] += 1; }
Void ast_set_main_sprite(Ast* ast, AstSpriteId id) noexcept { if (ast != nullptr) ast->main_sprite = AstStore::sprite(id); }
SymId ast_class_name(const Ast* ast, AstClassId id) noexcept { return ast_class_live(ast, id) ? ast->class_name[AstStore::cls(id)] : SymId{0xffffffffu}; }
U32 ast_class_slot_count(const Ast* ast, AstClassId id) noexcept { return ast_class_live(ast, id) ? ast->class_slot_count[AstStore::cls(id)] : 0; }
SymId ast_buf_name(const Ast* ast, AstBufId id) noexcept { return ast_buf_live(ast, id) ? ast->buf_name[AstStore::buf(id)] : SymId{0xffffffffu}; }
U8 ast_buf_bt(const Ast* ast, AstBufId id) noexcept { return ast_buf_live(ast, id) ? ast->buf_bt[AstStore::buf(id)] : 0; }
U8 ast_buf_kind(const Ast* ast, AstBufId id) noexcept { return ast_buf_live(ast, id) ? ast->buf_kind[AstStore::buf(id)] : 0; }
U32 ast_buf_size(const Ast* ast, AstBufId id) noexcept { return ast_buf_live(ast, id) ? ast->buf_size[AstStore::buf(id)] : 0; }
Void ast_set_buf_bt(Ast* ast, AstBufId id, U8 bt) noexcept { if (ast_buf_live(ast, id)) ast->buf_bt[AstStore::buf(id)] = bt; }
Void ast_set_buf_kind(Ast* ast, AstBufId id, U8 kind) noexcept { if (ast_buf_live(ast, id)) ast->buf_kind[AstStore::buf(id)] = kind; }
Void ast_set_buf_size(Ast* ast, AstBufId id, U32 size) noexcept { if (ast_buf_live(ast, id)) ast->buf_size[AstStore::buf(id)] = size; }
SymId ast_param_name(const Ast* ast, AstParamId id) noexcept { return ast_param_live(ast, id) ? ast->param_name[AstStore::param(id)] : SymId{0xffffffffu}; }
U8 ast_param_type(const Ast* ast, AstParamId id) noexcept { return ast_param_live(ast, id) ? ast->param_type[AstStore::param(id)] : 0; }
AstClassId ast_param_class(const Ast* ast, AstParamId id) noexcept { return ast_param_live(ast, id) ? AstStore::make_class(ast->param_class[AstStore::param(id)]) : AstClassId{}; }
SymId ast_param_class_name(const Ast* ast, AstParamId id) noexcept { return ast_param_live(ast, id) ? ast->param_class_name[AstStore::param(id)] : SymId{0xffffffffu}; }
U8 ast_param_bt(const Ast* ast, AstParamId id) noexcept { return ast_param_live(ast, id) ? ast->param_bt[AstStore::param(id)] : 0; }
Void ast_set_param_type(Ast* ast, AstParamId id, U8 type) noexcept { if (ast_param_live(ast, id)) ast->param_type[AstStore::param(id)] = type; }
Void ast_set_param_class(Ast* ast, AstParamId id, AstClassId cls) noexcept { if (ast_param_live(ast, id)) ast->param_class[AstStore::param(id)] = AstStore::cls(cls); }
Void ast_set_param_class_name(Ast* ast, AstParamId id, SymId name) noexcept { if (ast_param_live(ast, id)) ast->param_class_name[AstStore::param(id)] = name; }
Void ast_set_param_bt(Ast* ast, AstParamId id, U8 bt) noexcept { if (ast_param_live(ast, id)) ast->param_bt[AstStore::param(id)] = bt; }
AstSpriteId ast_slot_sprite(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? AstStore::make_sprite(ast->slot_sprite[AstStore::slot(id)]) : AstSpriteId{}; }
SymId ast_slot_owner_name(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? ast->slot_owner_name[AstStore::slot(id)] : SymId{0xffffffffu}; }
SymId ast_slot_name(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? ast->slot_name[AstStore::slot(id)] : SymId{0xffffffffu}; }
AstClassId ast_slot_class(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? AstStore::make_class(ast->slot_class[AstStore::slot(id)]) : AstClassId{}; }
U32 ast_slot_offset(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? ast->slot_offset[AstStore::slot(id)] : 0; }
U8 ast_slot_type(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? ast->slot_type[AstStore::slot(id)] : 0; }
U8 ast_slot_bt(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? ast->slot_bt[AstStore::slot(id)] : 0; }
I64 ast_slot_init_data(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? ast->slot_init_data[AstStore::slot(id)] : 0; }
U8 ast_slot_init_kind(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? ast->slot_init_kind[AstStore::slot(id)] : 0; }
Void ast_set_slot_sprite(Ast* ast, AstSlotId id, AstSpriteId sprite) noexcept { if (ast_slot_live(ast, id)) ast->slot_sprite[AstStore::slot(id)] = AstStore::sprite(sprite); }
Void ast_set_slot_type(Ast* ast, AstSlotId id, U8 type) noexcept { if (ast_slot_live(ast, id)) ast->slot_type[AstStore::slot(id)] = type; }
Void ast_set_slot_bt(Ast* ast, AstSlotId id, U8 bt) noexcept { if (ast_slot_live(ast, id)) ast->slot_bt[AstStore::slot(id)] = bt; }
Void ast_set_slot_init_data(Ast* ast, AstSlotId id, I64 data) noexcept { if (ast_slot_live(ast, id)) ast->slot_init_data[AstStore::slot(id)] = data; }
Void ast_set_slot_init_kind(Ast* ast, AstSlotId id, U8 kind) noexcept { if (ast_slot_live(ast, id)) ast->slot_init_kind[AstStore::slot(id)] = kind; }
AstArgId ast_arg_end(const Ast* ast) noexcept { return ast == nullptr ? AstArgId{} : AstStore::make_arg(ast->arg_count); }
AstParamId ast_param_end(const Ast* ast) noexcept { return ast == nullptr ? AstParamId{} : AstStore::make_param(ast->param_count); }
Void ast_stmt_mark(U8* seen, AstStmtId id) noexcept { if (seen != nullptr && !ast_stmt_none(id)) seen[AstStore::stmt(id)] = 1; }
Bool ast_stmt_marked(const U8* seen, AstStmtId id) noexcept { return seen != nullptr && !ast_stmt_none(id) && seen[AstStore::stmt(id)] != 0; }
Void ast_expr_mark(U8* seen, AstExprId id) noexcept { if (seen != nullptr && !ast_expr_none(id)) seen[AstStore::expr(id)] = 1; }
Bool ast_expr_marked(const U8* seen, AstExprId id) noexcept { return seen != nullptr && !ast_expr_none(id) && seen[AstStore::expr(id)] != 0; }

AstExprId ast_expr_first(const Ast* ast) noexcept { return ast != nullptr && ast->expr_count != 0 ? AstStore::make_expr(0) : AstExprId{}; }
AstStmtId ast_stmt_first(const Ast* ast) noexcept { return ast != nullptr && ast->stmt_count != 0 ? AstStore::make_stmt(0) : AstStmtId{}; }
AstRoutineId ast_routine_first(const Ast* ast) noexcept { return ast != nullptr && ast->routine_count != 0 ? AstStore::make_routine(0) : AstRoutineId{}; }
AstSpriteId ast_sprite_first(const Ast* ast) noexcept { return ast != nullptr && ast->sprite_count != 0 ? AstStore::make_sprite(0) : AstSpriteId{}; }
AstClassId ast_class_first(const Ast* ast) noexcept { return ast != nullptr && ast->class_count != 0 ? AstStore::make_class(0) : AstClassId{}; }
AstBufId ast_buf_first(const Ast* ast) noexcept { return ast != nullptr && ast->buf_count != 0 ? AstStore::make_buf(0) : AstBufId{}; }
AstParamId ast_param_first(const Ast* ast) noexcept { return ast != nullptr && ast->param_count != 0 ? AstStore::make_param(0) : AstParamId{}; }
AstSlotId ast_slot_first(const Ast* ast) noexcept { return ast != nullptr && ast->slot_count != 0 ? AstStore::make_slot(0) : AstSlotId{}; }
AstArgId ast_arg_first(const Ast* ast) noexcept { return ast != nullptr && ast->arg_count != 0 ? AstStore::make_arg(0) : AstArgId{}; }
AstExprId ast_next_expr(const Ast* ast, AstExprId id) noexcept { if (!ast_expr_live(ast, id)) return AstExprId{}; U32 n = AstStore::expr(id) + 1u; return n < ast->expr_count ? AstStore::make_expr(n) : AstExprId{}; }
AstStmtId ast_next_stmt(const Ast* ast, AstStmtId id) noexcept { if (!ast_stmt_live(ast, id)) return AstStmtId{}; U32 n = AstStore::stmt(id) + 1u; return n < ast->stmt_count ? AstStore::make_stmt(n) : AstStmtId{}; }
AstRoutineId ast_next_routine(const Ast* ast, AstRoutineId id) noexcept { if (!ast_routine_live(ast, id)) return AstRoutineId{}; U32 n = AstStore::routine(id) + 1u; return n < ast->routine_count ? AstStore::make_routine(n) : AstRoutineId{}; }
AstSpriteId ast_next_sprite(const Ast* ast, AstSpriteId id) noexcept { if (!ast_sprite_live(ast, id)) return AstSpriteId{}; U32 n = AstStore::sprite(id) + 1u; return n < ast->sprite_count ? AstStore::make_sprite(n) : AstSpriteId{}; }
AstClassId ast_next_class(const Ast* ast, AstClassId id) noexcept { if (!ast_class_live(ast, id)) return AstClassId{}; U32 n = AstStore::cls(id) + 1u; return n < ast->class_count ? AstStore::make_class(n) : AstClassId{}; }
AstBufId ast_next_buf(const Ast* ast, AstBufId id) noexcept { if (!ast_buf_live(ast, id)) return AstBufId{}; U32 n = AstStore::buf(id) + 1u; return n < ast->buf_count ? AstStore::make_buf(n) : AstBufId{}; }
AstParamId ast_next_param(const Ast* ast, AstParamId id) noexcept { if (!ast_param_live(ast, id)) return AstParamId{}; U32 n = AstStore::param(id) + 1u; return n < ast->param_count ? AstStore::make_param(n) : AstParamId{}; }
AstSlotId ast_next_slot(const Ast* ast, AstSlotId id) noexcept { if (!ast_slot_live(ast, id)) return AstSlotId{}; U32 n = AstStore::slot(id) + 1u; return n < ast->slot_count ? AstStore::make_slot(n) : AstSlotId{}; }
AstArgId ast_next_arg(const Ast* ast, AstArgId id) noexcept { if (!ast_arg_live(ast, id)) return AstArgId{}; U32 n = AstStore::arg(id) + 1u; return n < ast->arg_count ? AstStore::make_arg(n) : AstArgId{}; }
AstParamId ast_routine_param_first(const Ast* ast, AstRoutineId routine) noexcept { return ast_routine_param_count(ast, routine) == 0 ? AstParamId{} : ast_routine_param_begin(ast, routine); }
AstParamId ast_sprite_param_first(const Ast* ast, AstSpriteId sprite) noexcept { return ast_sprite_param_count(ast, sprite) == 0 ? AstParamId{} : ast_sprite_param_begin(ast, sprite); }
AstParamId ast_routine_param_next(const Ast* ast, AstRoutineId routine, AstParamId id) noexcept {
    AstParamId next = ast_next_param(ast, id);
    if (ast_param_none(next)) return AstParamId{};
    AstParamId begin = ast_routine_param_begin(ast, routine);
    U32 off = AstStore::param(next) - AstStore::param(begin);
    return off < ast_routine_param_count(ast, routine) ? next : AstParamId{};
}
AstParamId ast_sprite_param_next(const Ast* ast, AstSpriteId sprite, AstParamId id) noexcept {
    AstParamId next = ast_next_param(ast, id);
    if (ast_param_none(next)) return AstParamId{};
    AstParamId begin = ast_sprite_param_begin(ast, sprite);
    U32 off = AstStore::param(next) - AstStore::param(begin);
    return off < ast_sprite_param_count(ast, sprite) ? next : AstParamId{};
}
AstArgId ast_stmt_arg_first(const Ast* ast, AstStmtId stmt) noexcept { return ast_stmt_arg_count(ast, stmt) == 0 ? AstArgId{} : ast_stmt_arg_begin(ast, stmt); }
AstArgId ast_stmt_arg_next(const Ast* ast, AstStmtId stmt, AstArgId id) noexcept {
    AstArgId next = ast_next_arg(ast, id);
    if (ast_arg_none(next)) return AstArgId{};
    AstArgId begin = ast_stmt_arg_begin(ast, stmt);
    U32 off = AstStore::arg(next) - AstStore::arg(begin);
    return off < ast_stmt_arg_count(ast, stmt) ? next : AstArgId{};
}
Bool ast_routine_too_many(const Ast* ast) noexcept { return ast != nullptr && ast->routine_count > 256u; }
Bool ast_sprite_too_many(const Ast* ast) noexcept { return ast != nullptr && ast->sprite_count > 256u; }
Bool ast_param_none(AstParamId id) noexcept { return AstStore::param(id) == id_none(); }
Bool ast_arg_none(AstArgId id) noexcept { return AstStore::arg(id) == id_none(); }

AstStmtId ast_stmt_cursor(const Ast* ast) noexcept { return ast == nullptr ? AstStmtId{} : AstStore::make_stmt(ast->stmt_count); }
Void ast_expr_store(Void* table, U32 bytes, AstExprId id, const Void* value) noexcept {
    if (table == nullptr || value == nullptr || ast_expr_none(id)) return;
    mem_copy(static_cast<U8*>(table) + static_cast<Size>(AstStore::expr(id)) * bytes, value, bytes);
}
Void ast_expr_load(const Void* table, U32 bytes, AstExprId id, Void* value) noexcept {
    if (table == nullptr || value == nullptr || ast_expr_none(id)) return;
    mem_copy(value, static_cast<const U8*>(table) + static_cast<Size>(AstStore::expr(id)) * bytes, bytes);
}
Void ast_stmt_store(Void* table, U32 bytes, AstStmtId id, const Void* value) noexcept {
    if (table == nullptr || value == nullptr || ast_stmt_none(id)) return;
    mem_copy(static_cast<U8*>(table) + static_cast<Size>(AstStore::stmt(id)) * bytes, value, bytes);
}
Void ast_stmt_load(const Void* table, U32 bytes, AstStmtId id, Void* value) noexcept {
    if (table == nullptr || value == nullptr || ast_stmt_none(id)) return;
    mem_copy(value, static_cast<const U8*>(table) + static_cast<Size>(AstStore::stmt(id)) * bytes, bytes);
}
Void ast_reset_slots(Ast* ast) noexcept { if (ast != nullptr) ast->slot_count = 0; }
Void ast_index_slots(Ast* ast) noexcept { if (ast != nullptr) ast->slots_indexed = 1; }
Bool ast_slots_indexed(const Ast* ast) noexcept { return ast != nullptr && ast->slots_indexed != 0; }
U32 ast_prec_count(const Ast* ast) noexcept { return ast == nullptr ? 0 : ast->prec_count; }
AstOpPrec ast_prec_at(const Ast* ast, U32 i) noexcept { return ast == nullptr || i >= ast->prec_count ? AstOpPrec{} : ast->prec[i]; }
U32 ast_keyword_count(const Ast* ast) noexcept { return ast == nullptr ? 0 : ast->keyword_count; }
AstKeyword ast_keyword_at(const Ast* ast, U32 i) noexcept { return ast == nullptr || i >= ast->keyword_count ? AstKeyword{} : ast->keyword[i]; }
Status ast_stmt_bits_init(IdBitSet* set, const Ast* ast) noexcept { return id_bitset_init(set, ast == nullptr ? nullptr : ast->arena, ast == nullptr ? 0 : ast->stmt_count); }
Status ast_expr_bits_init(IdBitSet* set, const Ast* ast) noexcept { return id_bitset_init(set, ast == nullptr ? nullptr : ast->arena, ast == nullptr ? 0 : ast->expr_count); }
Void ast_stmt_bits_mark(IdBitSet* set, AstStmtId id) noexcept { id_bitset_mark_raw(set, AstStore::stmt(id)); }
Bool ast_stmt_bits_marked(const IdBitSet* set, AstStmtId id) noexcept { return id_bitset_marked_raw(set, AstStore::stmt(id)); }
Void ast_expr_bits_mark(IdBitSet* set, AstExprId id) noexcept { id_bitset_mark_raw(set, AstStore::expr(id)); }
Bool ast_expr_bits_marked(const IdBitSet* set, AstExprId id) noexcept { return id_bitset_marked_raw(set, AstStore::expr(id)); }
Status ast_stmt_map_init(IdMap* map, const Ast* ast, U32 elem_size) noexcept { return id_map_init(map, ast == nullptr ? nullptr : ast->arena, elem_size, ast == nullptr ? 0 : ast->stmt_count); }
Status ast_expr_map_init(IdMap* map, const Ast* ast, U32 elem_size) noexcept { return id_map_init(map, ast == nullptr ? nullptr : ast->arena, elem_size, ast == nullptr ? 0 : ast->expr_count); }
Void ast_stmt_map_set(IdMap* map, AstStmtId id, const Void* value) noexcept { id_map_set_raw(map, AstStore::stmt(id), value); }
Void ast_stmt_map_get(const IdMap* map, AstStmtId id, Void* value) noexcept { id_map_get_raw(map, AstStore::stmt(id), value); }
Void ast_expr_map_set(IdMap* map, AstExprId id, const Void* value) noexcept { id_map_set_raw(map, AstStore::expr(id), value); }
Void ast_expr_map_get(const IdMap* map, AstExprId id, Void* value) noexcept { id_map_get_raw(map, AstStore::expr(id), value); }
AstStmtId ast_unit_stmt_first(const Ast* ast, AstStmtId begin) noexcept { return ast_stmt_live(ast, begin) ? begin : AstStmtId{}; }
AstStmtId ast_unit_stmt_next(const Ast* ast, AstStmtId id) noexcept { return ast_next_stmt(ast, id); }
Arena* ast_arena(const Ast* ast) noexcept { return ast == nullptr ? nullptr : ast->arena; }
SymTab* ast_syms(const Ast* ast) noexcept { return ast == nullptr ? nullptr : ast->syms; }
ScopeGraph* ast_names(const Ast* ast) noexcept { return ast == nullptr ? nullptr : ast->names; }
Void ast_set_names(Ast* ast, ScopeGraph* names) noexcept { if (ast != nullptr) ast->names = names; }
U32 ast_stmt_count(const Ast* ast) noexcept { return ast == nullptr ? 0 : ast->stmt_count; }
U32 ast_expr_count(const Ast* ast) noexcept { return ast == nullptr ? 0 : ast->expr_count; }
U32 ast_routine_count(const Ast* ast) noexcept { return ast == nullptr ? 0 : ast->routine_count; }
U32 ast_sprite_count(const Ast* ast) noexcept { return ast == nullptr ? 0 : ast->sprite_count; }
} // namespace pe
