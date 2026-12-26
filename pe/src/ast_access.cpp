#include "ast_store.hpp"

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
Bool ast_expr_live(const AstState* ast, AstExprId id) noexcept { return ast != nullptr && AstStore::expr(id) < ast->expr_count; }
Bool ast_stmt_live(const AstState* ast, AstStmtId id) noexcept { return ast != nullptr && AstStore::stmt(id) < ast->stmt_count; }
Bool ast_routine_live(const AstState* ast, AstRoutineId id) noexcept { return ast != nullptr && AstStore::routine(id) < ast->routine_count; }
Bool ast_sprite_live(const AstState* ast, AstSpriteId id) noexcept { return ast != nullptr && AstStore::sprite(id) < ast->sprite_count; }
Bool ast_class_live(const AstState* ast, AstClassId id) noexcept { return ast != nullptr && AstStore::cls(id) < ast->class_count; }
Bool ast_buf_live(const AstState* ast, AstBufId id) noexcept { return ast != nullptr && AstStore::buf(id) < ast->buf_count; }
Bool ast_param_live(const AstState* ast, AstParamId id) noexcept { return ast != nullptr && AstStore::param(id) < ast->param_count; }
Bool ast_slot_live(const AstState* ast, AstSlotId id) noexcept { return ast != nullptr && AstStore::slot(id) < ast->slot_count; }
Bool ast_arg_live(const AstState* ast, AstArgId id) noexcept { return ast != nullptr && AstStore::arg(id) < ast->arg_count; }
AstParamId ast_last_param(const AstState* ast) noexcept { return ast == nullptr || ast->param_count == 0 ? AstParamId{} : AstStore::make_param(ast->param_count - 1u); }
AstSlotId ast_last_slot(const AstState* ast) noexcept { return ast == nullptr || ast->slot_count == 0 ? AstSlotId{} : AstStore::make_slot(ast->slot_count - 1u); }
U8 ast_expr_op(const AstState* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? ast->expr_op[AstStore::expr(id)] : 0; }
U8 ast_expr_kind(const AstState* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? ast->expr_kind[AstStore::expr(id)] : 0; }
U8 ast_expr_type(const AstState* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? ast->expr_type[AstStore::expr(id)] : 0; }
I64 ast_expr_payload(const AstState* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? ast->expr_payload[AstStore::expr(id)] : 0; }
SymId ast_expr_name(const AstState* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? ast->expr_name[AstStore::expr(id)] : SymId{0xffffffffu}; }
AstExprId ast_expr_a(const AstState* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? AstStore::make_expr(ast->expr_a[AstStore::expr(id)]) : AstExprId{}; }
AstExprId ast_expr_b(const AstState* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? AstStore::make_expr(ast->expr_b[AstStore::expr(id)]) : AstExprId{}; }
AstExprId ast_expr_select_alt(const AstState* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? AstStore::make_expr(static_cast<U32>(ast->expr_payload[AstStore::expr(id)])) : AstExprId{}; }
AstSlotId ast_expr_slot(const AstState* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? AstStore::make_slot(static_cast<U32>(ast->expr_payload[AstStore::expr(id)])) : AstSlotId{}; }
AstBufId ast_expr_buf(const AstState* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? AstStore::make_buf(static_cast<U32>(ast->expr_payload[AstStore::expr(id)])) : AstBufId{}; }
Void ast_set_expr_kind(AstState* ast, AstExprId id, U8 kind) noexcept { if (ast_expr_live(ast, id)) ast->expr_kind[AstStore::expr(id)] = kind; }
Void ast_set_expr_type(AstState* ast, AstExprId id, U8 type) noexcept { if (ast_expr_live(ast, id)) ast->expr_type[AstStore::expr(id)] = type; }
Void ast_set_expr_payload(AstState* ast, AstExprId id, I64 payload) noexcept { if (ast_expr_live(ast, id)) ast->expr_payload[AstStore::expr(id)] = payload; }
Void ast_set_expr_name(AstState* ast, AstExprId id, SymId name) noexcept { if (ast_expr_live(ast, id)) ast->expr_name[AstStore::expr(id)] = name; }
Void ast_set_expr_a(AstState* ast, AstExprId id, AstExprId a) noexcept { if (ast_expr_live(ast, id)) ast->expr_a[AstStore::expr(id)] = AstStore::expr(a); }
Void ast_set_expr_b(AstState* ast, AstExprId id, AstExprId b) noexcept { if (ast_expr_live(ast, id)) ast->expr_b[AstStore::expr(id)] = AstStore::expr(b); }
Void ast_set_expr_select_alt(AstState* ast, AstExprId id, AstExprId alt) noexcept { if (ast_expr_live(ast, id)) ast->expr_payload[AstStore::expr(id)] = static_cast<I64>(AstStore::expr(alt)); }
Void ast_set_expr_slot(AstState* ast, AstExprId id, AstSlotId slot) noexcept { if (ast_expr_live(ast, id)) ast->expr_payload[AstStore::expr(id)] = static_cast<I64>(AstStore::slot(slot)); }
Void ast_set_expr_buf(AstState* ast, AstExprId id, AstBufId buf) noexcept { if (ast_expr_live(ast, id)) ast->expr_payload[AstStore::expr(id)] = static_cast<I64>(AstStore::buf(buf)); }
U8 ast_stmt_op(const AstState* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast->stmt_op[AstStore::stmt(id)] : 0; }
SymId ast_stmt_dst(const AstState* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast->stmt_dst[AstStore::stmt(id)] : SymId{0xffffffffu}; }
AstSlotId ast_stmt_slot(const AstState* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstStore::make_slot(ast->stmt_slot[AstStore::stmt(id)]) : AstSlotId{}; }
AstExprId ast_stmt_a_expr(const AstState* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstStore::make_expr(ast->stmt_a[AstStore::stmt(id)]) : AstExprId{}; }
AstExprId ast_stmt_b_expr(const AstState* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstStore::make_expr(ast->stmt_b[AstStore::stmt(id)]) : AstExprId{}; }
AstExprId ast_stmt_c_expr(const AstState* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstStore::make_expr(ast->stmt_c[AstStore::stmt(id)]) : AstExprId{}; }
AstStmtId ast_stmt_b_stmt(const AstState* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstStore::make_stmt(ast->stmt_b[AstStore::stmt(id)]) : AstStmtId{}; }
AstStmtId ast_stmt_c_stmt(const AstState* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstStore::make_stmt(ast->stmt_c[AstStore::stmt(id)]) : AstStmtId{}; }
AstBufId ast_stmt_c_buf(const AstState* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstStore::make_buf(ast->stmt_c[AstStore::stmt(id)]) : AstBufId{}; }
AstClassId ast_stmt_c_class(const AstState* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstStore::make_class(ast->stmt_c[AstStore::stmt(id)]) : AstClassId{}; }
SymId ast_stmt_sym(const AstState* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast->stmt_sym[AstStore::stmt(id)] : SymId{0xffffffffu}; }
AstStmtId ast_stmt_next(const AstState* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstStore::make_stmt(ast->stmt_next[AstStore::stmt(id)]) : AstStmtId{}; }
AstArgId ast_stmt_arg_begin(const AstState* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstStore::make_arg(ast->stmt_arg_begin[AstStore::stmt(id)]) : AstArgId{}; }
U32 ast_stmt_arg_count(const AstState* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast->stmt_arg_count[AstStore::stmt(id)] : 0; }
U8 ast_stmt_type(const AstState* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast->stmt_type[AstStore::stmt(id)] : 0; }
U8 ast_stmt_bt(const AstState* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast->stmt_bt[AstStore::stmt(id)] : 0; }
Void ast_set_stmt_dst(AstState* ast, AstStmtId id, SymId dst) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_dst[AstStore::stmt(id)] = dst; }
Void ast_set_stmt_slot(AstState* ast, AstStmtId id, AstSlotId slot) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_slot[AstStore::stmt(id)] = AstStore::slot(slot); }
Void ast_set_stmt_a_expr(AstState* ast, AstStmtId id, AstExprId expr) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_a[AstStore::stmt(id)] = AstStore::expr(expr); }
Void ast_set_stmt_b_expr(AstState* ast, AstStmtId id, AstExprId expr) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_b[AstStore::stmt(id)] = AstStore::expr(expr); }
Void ast_set_stmt_c_expr(AstState* ast, AstStmtId id, AstExprId expr) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_c[AstStore::stmt(id)] = AstStore::expr(expr); }
Void ast_set_stmt_b_stmt(AstState* ast, AstStmtId id, AstStmtId next) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_b[AstStore::stmt(id)] = AstStore::stmt(next); }
Void ast_set_stmt_c_stmt(AstState* ast, AstStmtId id, AstStmtId next) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_c[AstStore::stmt(id)] = AstStore::stmt(next); }
Void ast_set_stmt_c_buf(AstState* ast, AstStmtId id, AstBufId buf) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_c[AstStore::stmt(id)] = AstStore::buf(buf); }
Void ast_set_stmt_c_class(AstState* ast, AstStmtId id, AstClassId cls) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_c[AstStore::stmt(id)] = AstStore::cls(cls); }
Void ast_set_stmt_sym(AstState* ast, AstStmtId id, SymId name) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_sym[AstStore::stmt(id)] = name; }
Void ast_set_stmt_next(AstState* ast, AstStmtId id, AstStmtId next) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_next[AstStore::stmt(id)] = AstStore::stmt(next); }
Void ast_set_stmt_arg_begin(AstState* ast, AstStmtId id, AstArgId begin) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_arg_begin[AstStore::stmt(id)] = AstStore::arg(begin); }
Void ast_set_stmt_arg_count(AstState* ast, AstStmtId id, U32 count) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_arg_count[AstStore::stmt(id)] = count; }
Void ast_set_stmt_type(AstState* ast, AstStmtId id, U8 type) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_type[AstStore::stmt(id)] = type; }
Void ast_set_stmt_bt(AstState* ast, AstStmtId id, U8 bt) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_bt[AstStore::stmt(id)] = bt; }
AstExprId ast_arg_expr(const AstState* ast, AstArgId id) noexcept { return ast_arg_live(ast, id) ? AstStore::make_expr(ast->arg_expr[AstStore::arg(id)]) : AstExprId{}; }
SymId ast_arg_pred(const AstState* ast, AstArgId id) noexcept { return ast_arg_live(ast, id) ? ast->arg_pred[AstStore::arg(id)] : SymId{0xffffffffu}; }
SymId ast_routine_name(const AstState* ast, AstRoutineId id) noexcept { return ast_routine_live(ast, id) ? ast->routine_name[AstStore::routine(id)] : SymId{0xffffffffu}; }
AstParamId ast_routine_param_begin(const AstState* ast, AstRoutineId id) noexcept { return ast_routine_live(ast, id) ? AstStore::make_param(ast->routine_param_begin[AstStore::routine(id)]) : AstParamId{}; }
U32 ast_routine_param_count(const AstState* ast, AstRoutineId id) noexcept { return ast_routine_live(ast, id) ? ast->routine_param_count[AstStore::routine(id)] : 0; }
AstStmtId ast_routine_entry(const AstState* ast, AstRoutineId id) noexcept { return ast_routine_live(ast, id) ? AstStore::make_stmt(ast->routine_entry[AstStore::routine(id)]) : AstStmtId{}; }
U8 ast_routine_result(const AstState* ast, AstRoutineId id) noexcept { return ast_routine_live(ast, id) ? ast->routine_result[AstStore::routine(id)] : 0; }
Void ast_set_routine_result(AstState* ast, AstRoutineId id, U8 result) noexcept { if (ast_routine_live(ast, id)) ast->routine_result[AstStore::routine(id)] = result; }
Void ast_set_routine_param_begin(AstState* ast, AstRoutineId id, AstParamId begin) noexcept { if (ast_routine_live(ast, id)) ast->routine_param_begin[AstStore::routine(id)] = AstStore::param(begin); }
Void ast_set_routine_entry(AstState* ast, AstRoutineId id, AstStmtId entry) noexcept { if (ast_routine_live(ast, id)) ast->routine_entry[AstStore::routine(id)] = AstStore::stmt(entry); }
SymId ast_sprite_name(const AstState* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? ast->sprite_name[AstStore::sprite(id)] : SymId{0xffffffffu}; }
AstParamId ast_sprite_param_begin(const AstState* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? AstStore::make_param(ast->sprite_param_begin[AstStore::sprite(id)]) : AstParamId{}; }
U32 ast_sprite_param_count(const AstState* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? ast->sprite_param_count[AstStore::sprite(id)] : 0; }
AstSlotId ast_sprite_slot_begin(const AstState* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? AstStore::make_slot(ast->sprite_slot_begin[AstStore::sprite(id)]) : AstSlotId{}; }
U32 ast_sprite_slot_count(const AstState* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? ast->sprite_slot_count[AstStore::sprite(id)] : 0; }
AstStmtId ast_sprite_entry(const AstState* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? AstStore::make_stmt(ast->sprite_entry[AstStore::sprite(id)]) : AstStmtId{}; }
AstClassId ast_sprite_class(const AstState* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? AstStore::make_class(ast->sprite_class[AstStore::sprite(id)]) : AstClassId{}; }
SymId ast_sprite_class_name(const AstState* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? ast->sprite_class_name[AstStore::sprite(id)] : SymId{0xffffffffu}; }
AstSpriteId ast_main_sprite(const AstState* ast) noexcept { return ast == nullptr ? AstSpriteId{} : AstStore::make_sprite(ast->main_sprite); }
Void ast_set_sprite_class_name(AstState* ast, AstSpriteId id, SymId name) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_class_name[AstStore::sprite(id)] = name; }
Void ast_set_sprite_param_begin(AstState* ast, AstSpriteId id, AstParamId begin) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_param_begin[AstStore::sprite(id)] = AstStore::param(begin); }
Void ast_add_sprite_param(AstState* ast, AstSpriteId id) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_param_count[AstStore::sprite(id)] += 1; }
Void ast_add_routine_param(AstState* ast, AstRoutineId id) noexcept { if (ast_routine_live(ast, id)) ast->routine_param_count[AstStore::routine(id)] += 1; }
Void ast_set_sprite_entry(AstState* ast, AstSpriteId id, AstStmtId entry) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_entry[AstStore::sprite(id)] = AstStore::stmt(entry); }
Void ast_set_sprite_class(AstState* ast, AstSpriteId id, AstClassId cls) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_class[AstStore::sprite(id)] = AstStore::cls(cls); }
Void ast_set_sprite_slot_begin(AstState* ast, AstSpriteId id, AstSlotId begin) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_slot_begin[AstStore::sprite(id)] = AstStore::slot(begin); }
Void ast_set_sprite_slot_count(AstState* ast, AstSpriteId id, U32 count) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_slot_count[AstStore::sprite(id)] = count; }
Void ast_add_sprite_slot(AstState* ast, AstSpriteId id) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_slot_count[AstStore::sprite(id)] += 1; }
Void ast_set_main_sprite(AstState* ast, AstSpriteId id) noexcept { if (ast != nullptr) ast->main_sprite = AstStore::sprite(id); }
SymId ast_class_name(const AstState* ast, AstClassId id) noexcept { return ast_class_live(ast, id) ? ast->class_name[AstStore::cls(id)] : SymId{0xffffffffu}; }
U32 ast_class_slot_count(const AstState* ast, AstClassId id) noexcept { return ast_class_live(ast, id) ? ast->class_slot_count[AstStore::cls(id)] : 0; }
SymId ast_buf_name(const AstState* ast, AstBufId id) noexcept { return ast_buf_live(ast, id) ? ast->buf_name[AstStore::buf(id)] : SymId{0xffffffffu}; }
U8 ast_buf_bt(const AstState* ast, AstBufId id) noexcept { return ast_buf_live(ast, id) ? ast->buf_bt[AstStore::buf(id)] : 0; }
U8 ast_buf_kind(const AstState* ast, AstBufId id) noexcept { return ast_buf_live(ast, id) ? ast->buf_kind[AstStore::buf(id)] : 0; }
U32 ast_buf_size(const AstState* ast, AstBufId id) noexcept { return ast_buf_live(ast, id) ? ast->buf_size[AstStore::buf(id)] : 0; }
Void ast_set_buf_bt(AstState* ast, AstBufId id, U8 bt) noexcept { if (ast_buf_live(ast, id)) ast->buf_bt[AstStore::buf(id)] = bt; }
Void ast_set_buf_kind(AstState* ast, AstBufId id, U8 kind) noexcept { if (ast_buf_live(ast, id)) ast->buf_kind[AstStore::buf(id)] = kind; }
Void ast_set_buf_size(AstState* ast, AstBufId id, U32 size) noexcept { if (ast_buf_live(ast, id)) ast->buf_size[AstStore::buf(id)] = size; }
SymId ast_param_name(const AstState* ast, AstParamId id) noexcept { return ast_param_live(ast, id) ? ast->param_name[AstStore::param(id)] : SymId{0xffffffffu}; }
U8 ast_param_type(const AstState* ast, AstParamId id) noexcept { return ast_param_live(ast, id) ? ast->param_type[AstStore::param(id)] : 0; }
AstClassId ast_param_class(const AstState* ast, AstParamId id) noexcept { return ast_param_live(ast, id) ? AstStore::make_class(ast->param_class[AstStore::param(id)]) : AstClassId{}; }
SymId ast_param_class_name(const AstState* ast, AstParamId id) noexcept { return ast_param_live(ast, id) ? ast->param_class_name[AstStore::param(id)] : SymId{0xffffffffu}; }
U8 ast_param_bt(const AstState* ast, AstParamId id) noexcept { return ast_param_live(ast, id) ? ast->param_bt[AstStore::param(id)] : 0; }
Void ast_set_param_type(AstState* ast, AstParamId id, U8 type) noexcept { if (ast_param_live(ast, id)) ast->param_type[AstStore::param(id)] = type; }
Void ast_set_param_class(AstState* ast, AstParamId id, AstClassId cls) noexcept { if (ast_param_live(ast, id)) ast->param_class[AstStore::param(id)] = AstStore::cls(cls); }
Void ast_set_param_class_name(AstState* ast, AstParamId id, SymId name) noexcept { if (ast_param_live(ast, id)) ast->param_class_name[AstStore::param(id)] = name; }
Void ast_set_param_bt(AstState* ast, AstParamId id, U8 bt) noexcept { if (ast_param_live(ast, id)) ast->param_bt[AstStore::param(id)] = bt; }
AstSpriteId ast_slot_sprite(const AstState* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? AstStore::make_sprite(ast->slot_sprite[AstStore::slot(id)]) : AstSpriteId{}; }
SymId ast_slot_owner_name(const AstState* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? ast->slot_owner_name[AstStore::slot(id)] : SymId{0xffffffffu}; }
SymId ast_slot_name(const AstState* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? ast->slot_name[AstStore::slot(id)] : SymId{0xffffffffu}; }
AstClassId ast_slot_class(const AstState* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? AstStore::make_class(ast->slot_class[AstStore::slot(id)]) : AstClassId{}; }
U32 ast_slot_offset(const AstState* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? ast->slot_offset[AstStore::slot(id)] : 0; }
U8 ast_slot_type(const AstState* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? ast->slot_type[AstStore::slot(id)] : 0; }
U8 ast_slot_bt(const AstState* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? ast->slot_bt[AstStore::slot(id)] : 0; }
I64 ast_slot_init_data(const AstState* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? ast->slot_init_data[AstStore::slot(id)] : 0; }
U8 ast_slot_init_kind(const AstState* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? ast->slot_init_kind[AstStore::slot(id)] : 0; }
Void ast_set_slot_sprite(AstState* ast, AstSlotId id, AstSpriteId sprite) noexcept { if (ast_slot_live(ast, id)) ast->slot_sprite[AstStore::slot(id)] = AstStore::sprite(sprite); }
Void ast_set_slot_type(AstState* ast, AstSlotId id, U8 type) noexcept { if (ast_slot_live(ast, id)) ast->slot_type[AstStore::slot(id)] = type; }
Void ast_set_slot_bt(AstState* ast, AstSlotId id, U8 bt) noexcept { if (ast_slot_live(ast, id)) ast->slot_bt[AstStore::slot(id)] = bt; }
Void ast_set_slot_init_data(AstState* ast, AstSlotId id, I64 data) noexcept { if (ast_slot_live(ast, id)) ast->slot_init_data[AstStore::slot(id)] = data; }
Void ast_set_slot_init_kind(AstState* ast, AstSlotId id, U8 kind) noexcept { if (ast_slot_live(ast, id)) ast->slot_init_kind[AstStore::slot(id)] = kind; }
AstArgId ast_arg_end(const AstState* ast) noexcept { return ast == nullptr ? AstArgId{} : AstStore::make_arg(ast->arg_count); }
AstParamId ast_param_end(const AstState* ast) noexcept { return ast == nullptr ? AstParamId{} : AstStore::make_param(ast->param_count); }
Void ast_stmt_mark(U8* seen, AstStmtId id) noexcept { if (seen != nullptr && !ast_stmt_none(id)) seen[AstStore::stmt(id)] = 1; }
Bool ast_stmt_marked(const U8* seen, AstStmtId id) noexcept { return seen != nullptr && !ast_stmt_none(id) && seen[AstStore::stmt(id)] != 0; }
Void ast_expr_mark(U8* seen, AstExprId id) noexcept { if (seen != nullptr && !ast_expr_none(id)) seen[AstStore::expr(id)] = 1; }
Bool ast_expr_marked(const U8* seen, AstExprId id) noexcept { return seen != nullptr && !ast_expr_none(id) && seen[AstStore::expr(id)] != 0; }

AstExprId ast_expr_first(const AstState* ast) noexcept { return ast != nullptr && ast->expr_count != 0 ? AstStore::make_expr(0) : AstExprId{}; }
AstStmtId ast_stmt_first(const AstState* ast) noexcept { return ast != nullptr && ast->stmt_count != 0 ? AstStore::make_stmt(0) : AstStmtId{}; }
AstRoutineId ast_routine_first(const AstState* ast) noexcept { return ast != nullptr && ast->routine_count != 0 ? AstStore::make_routine(0) : AstRoutineId{}; }
AstSpriteId ast_sprite_first(const AstState* ast) noexcept { return ast != nullptr && ast->sprite_count != 0 ? AstStore::make_sprite(0) : AstSpriteId{}; }
AstClassId ast_class_first(const AstState* ast) noexcept { return ast != nullptr && ast->class_count != 0 ? AstStore::make_class(0) : AstClassId{}; }
AstBufId ast_buf_first(const AstState* ast) noexcept { return ast != nullptr && ast->buf_count != 0 ? AstStore::make_buf(0) : AstBufId{}; }
AstParamId ast_param_first(const AstState* ast) noexcept { return ast != nullptr && ast->param_count != 0 ? AstStore::make_param(0) : AstParamId{}; }
AstSlotId ast_slot_first(const AstState* ast) noexcept { return ast != nullptr && ast->slot_count != 0 ? AstStore::make_slot(0) : AstSlotId{}; }
AstArgId ast_arg_first(const AstState* ast) noexcept { return ast != nullptr && ast->arg_count != 0 ? AstStore::make_arg(0) : AstArgId{}; }
AstExprId ast_next_expr(const AstState* ast, AstExprId id) noexcept { if (!ast_expr_live(ast, id)) return AstExprId{}; U32 n = AstStore::expr(id) + 1u; return n < ast->expr_count ? AstStore::make_expr(n) : AstExprId{}; }
AstStmtId ast_next_stmt(const AstState* ast, AstStmtId id) noexcept { if (!ast_stmt_live(ast, id)) return AstStmtId{}; U32 n = AstStore::stmt(id) + 1u; return n < ast->stmt_count ? AstStore::make_stmt(n) : AstStmtId{}; }
AstRoutineId ast_next_routine(const AstState* ast, AstRoutineId id) noexcept { if (!ast_routine_live(ast, id)) return AstRoutineId{}; U32 n = AstStore::routine(id) + 1u; return n < ast->routine_count ? AstStore::make_routine(n) : AstRoutineId{}; }
AstSpriteId ast_next_sprite(const AstState* ast, AstSpriteId id) noexcept { if (!ast_sprite_live(ast, id)) return AstSpriteId{}; U32 n = AstStore::sprite(id) + 1u; return n < ast->sprite_count ? AstStore::make_sprite(n) : AstSpriteId{}; }
AstClassId ast_next_class(const AstState* ast, AstClassId id) noexcept { if (!ast_class_live(ast, id)) return AstClassId{}; U32 n = AstStore::cls(id) + 1u; return n < ast->class_count ? AstStore::make_class(n) : AstClassId{}; }
AstBufId ast_next_buf(const AstState* ast, AstBufId id) noexcept { if (!ast_buf_live(ast, id)) return AstBufId{}; U32 n = AstStore::buf(id) + 1u; return n < ast->buf_count ? AstStore::make_buf(n) : AstBufId{}; }
AstParamId ast_next_param(const AstState* ast, AstParamId id) noexcept { if (!ast_param_live(ast, id)) return AstParamId{}; U32 n = AstStore::param(id) + 1u; return n < ast->param_count ? AstStore::make_param(n) : AstParamId{}; }
AstSlotId ast_next_slot(const AstState* ast, AstSlotId id) noexcept { if (!ast_slot_live(ast, id)) return AstSlotId{}; U32 n = AstStore::slot(id) + 1u; return n < ast->slot_count ? AstStore::make_slot(n) : AstSlotId{}; }
AstArgId ast_next_arg(const AstState* ast, AstArgId id) noexcept { if (!ast_arg_live(ast, id)) return AstArgId{}; U32 n = AstStore::arg(id) + 1u; return n < ast->arg_count ? AstStore::make_arg(n) : AstArgId{}; }
AstParamId ast_routine_param_first(const AstState* ast, AstRoutineId routine) noexcept { return ast_routine_param_count(ast, routine) == 0 ? AstParamId{} : ast_routine_param_begin(ast, routine); }
AstParamId ast_sprite_param_first(const AstState* ast, AstSpriteId sprite) noexcept { return ast_sprite_param_count(ast, sprite) == 0 ? AstParamId{} : ast_sprite_param_begin(ast, sprite); }
AstParamId ast_routine_param_next(const AstState* ast, AstRoutineId routine, AstParamId id) noexcept {
    AstParamId next = ast_next_param(ast, id);
    if (ast_param_none(next)) return AstParamId{};
    AstParamId begin = ast_routine_param_begin(ast, routine);
    U32 off = AstStore::param(next) - AstStore::param(begin);
    return off < ast_routine_param_count(ast, routine) ? next : AstParamId{};
}
AstParamId ast_sprite_param_next(const AstState* ast, AstSpriteId sprite, AstParamId id) noexcept {
    AstParamId next = ast_next_param(ast, id);
    if (ast_param_none(next)) return AstParamId{};
    AstParamId begin = ast_sprite_param_begin(ast, sprite);
    U32 off = AstStore::param(next) - AstStore::param(begin);
    return off < ast_sprite_param_count(ast, sprite) ? next : AstParamId{};
}
AstArgId ast_stmt_arg_first(const AstState* ast, AstStmtId stmt) noexcept { return ast_stmt_arg_count(ast, stmt) == 0 ? AstArgId{} : ast_stmt_arg_begin(ast, stmt); }
AstArgId ast_stmt_arg_next(const AstState* ast, AstStmtId stmt, AstArgId id) noexcept {
    AstArgId next = ast_next_arg(ast, id);
    if (ast_arg_none(next)) return AstArgId{};
    AstArgId begin = ast_stmt_arg_begin(ast, stmt);
    U32 off = AstStore::arg(next) - AstStore::arg(begin);
    return off < ast_stmt_arg_count(ast, stmt) ? next : AstArgId{};
}
Bool ast_routine_too_many(const AstState* ast) noexcept { return ast != nullptr && ast->routine_count > 256u; }
Bool ast_sprite_too_many(const AstState* ast) noexcept { return ast != nullptr && ast->sprite_count > 256u; }
Bool ast_param_none(AstParamId id) noexcept { return AstStore::param(id) == id_none(); }
Bool ast_arg_none(AstArgId id) noexcept { return AstStore::arg(id) == id_none(); }

AstStmtId ast_stmt_cursor(const AstState* ast) noexcept { return ast == nullptr ? AstStmtId{} : AstStore::make_stmt(ast->stmt_count); }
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
} // namespace pe
