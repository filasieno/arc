#include "ir_store.hpp"
#include "id_store.hpp"

namespace pe {

Bool ir_atom_none(IrAtomId id) noexcept { return IrStore::atom(id) == id_none(); }
Bool ir_stmt_none(IrStmtId id) noexcept { return IrStore::stmt(id) == id_none(); }
Bool ir_routine_none(IrRoutineId id) noexcept { return IrStore::routine(id) == id_none(); }
Bool ir_sprite_none(IrSpriteId id) noexcept { return IrStore::sprite(id) == id_none(); }
Bool ir_class_none(IrClassId id) noexcept { return IrStore::cls(id) == id_none(); }
Bool ir_buf_none(IrBufId id) noexcept { return IrStore::buf(id) == id_none(); }
Bool ir_param_none(IrParamId id) noexcept { return IrStore::param(id) == id_none(); }
Bool ir_slot_none(IrSlotId id) noexcept { return IrStore::slot(id) == id_none(); }
Bool operator==(IrAtomId a, IrAtomId b) noexcept { return IrStore::atom(a) == IrStore::atom(b); }
Bool operator!=(IrAtomId a, IrAtomId b) noexcept { return IrStore::atom(a) != IrStore::atom(b); }
Bool operator==(IrStmtId a, IrStmtId b) noexcept { return IrStore::stmt(a) == IrStore::stmt(b); }
Bool operator!=(IrStmtId a, IrStmtId b) noexcept { return IrStore::stmt(a) != IrStore::stmt(b); }
Bool operator==(IrRoutineId a, IrRoutineId b) noexcept { return IrStore::routine(a) == IrStore::routine(b); }
Bool operator!=(IrRoutineId a, IrRoutineId b) noexcept { return IrStore::routine(a) != IrStore::routine(b); }
Bool operator==(IrSpriteId a, IrSpriteId b) noexcept { return IrStore::sprite(a) == IrStore::sprite(b); }
Bool operator!=(IrSpriteId a, IrSpriteId b) noexcept { return IrStore::sprite(a) != IrStore::sprite(b); }
Bool operator==(IrClassId a, IrClassId b) noexcept { return IrStore::cls(a) == IrStore::cls(b); }
Bool operator!=(IrClassId a, IrClassId b) noexcept { return IrStore::cls(a) != IrStore::cls(b); }
Bool operator==(IrBufId a, IrBufId b) noexcept { return IrStore::buf(a) == IrStore::buf(b); }
Bool operator!=(IrBufId a, IrBufId b) noexcept { return IrStore::buf(a) != IrStore::buf(b); }
Bool operator==(IrParamId a, IrParamId b) noexcept { return IrStore::param(a) == IrStore::param(b); }
Bool operator!=(IrParamId a, IrParamId b) noexcept { return IrStore::param(a) != IrStore::param(b); }
Bool operator==(IrSlotId a, IrSlotId b) noexcept { return IrStore::slot(a) == IrStore::slot(b); }
Bool operator!=(IrSlotId a, IrSlotId b) noexcept { return IrStore::slot(a) != IrStore::slot(b); }
Bool operator==(IrArgId a, IrArgId b) noexcept { return IrStore::arg(a) == IrStore::arg(b); }
Bool operator!=(IrArgId a, IrArgId b) noexcept { return IrStore::arg(a) != IrStore::arg(b); }
Bool ir_arg_none(IrArgId id) noexcept { return IrStore::arg(id) == id_none(); }
Bool ir_atom_live(const Program* program, IrAtomId id) noexcept { return program != nullptr && IrStore::atom(id) < program->atom_count; }
Bool ir_stmt_live(const Program* program, IrStmtId id) noexcept { return program != nullptr && IrStore::stmt(id) < program->stmt_count; }
Bool ir_routine_live(const Program* program, IrRoutineId id) noexcept { return program != nullptr && IrStore::routine(id) < program->routine_count; }
Bool ir_sprite_live(const Program* program, IrSpriteId id) noexcept { return program != nullptr && IrStore::sprite(id) < program->sprite_count; }
Bool ir_class_live(const Program* program, IrClassId id) noexcept { return program != nullptr && IrStore::cls(id) < program->class_count; }
Bool ir_buf_live(const Program* program, IrBufId id) noexcept { return program != nullptr && IrStore::buf(id) < program->buf_count; }
Bool ir_param_live(const Program* program, IrParamId id) noexcept { return program != nullptr && IrStore::param(id) < program->param_count; }
Bool ir_slot_live(const Program* program, IrSlotId id) noexcept { return program != nullptr && IrStore::slot(id) < program->slot_count; }
Bool ir_arg_live(const Program* program, IrArgId id) noexcept { return program != nullptr && IrStore::arg(id) < program->arg_count; }
IrParamId ir_last_param(const Program* program) noexcept { return program == nullptr || program->param_count == 0 ? IrParamId{} : IrStore::make_param(program->param_count - 1u); }
IrSlotId ir_last_slot(const Program* program) noexcept { return program == nullptr || program->slot_count == 0 ? IrSlotId{} : IrStore::make_slot(program->slot_count - 1u); }
U8 ir_atom_op(const Program* program, IrAtomId id) noexcept { return ir_atom_live(program, id) ? program->atom_op[IrStore::atom(id)] : 0; }
U8 ir_atom_kind(const Program* program, IrAtomId id) noexcept { return ir_atom_live(program, id) ? program->atom_kind[IrStore::atom(id)] : 0; }
I64 ir_atom_payload(const Program* program, IrAtomId id) noexcept { return ir_atom_live(program, id) ? program->atom_payload[IrStore::atom(id)] : 0; }
SymId ir_atom_name(const Program* program, IrAtomId id) noexcept { return ir_atom_live(program, id) ? program->atom_name[IrStore::atom(id)] : SymId{0xffffffffu}; }
SymId ir_atom_frame(const Program* program, IrAtomId id) noexcept { return ir_atom_live(program, id) ? program->atom_frame[IrStore::atom(id)] : SymId{0xffffffffu}; }
IrSlotId ir_atom_slot(const Program* program, IrAtomId id) noexcept { return ir_atom_live(program, id) ? IrStore::make_slot(static_cast<U32>(program->atom_payload[IrStore::atom(id)])) : IrSlotId{}; }
IrBufId ir_atom_buf(const Program* program, IrAtomId id) noexcept { return ir_atom_live(program, id) ? IrStore::make_buf(static_cast<U32>(program->atom_payload[IrStore::atom(id)])) : IrBufId{}; }
Void ir_set_atom_op(Program* program, IrAtomId id, U8 op) noexcept { if (ir_atom_live(program, id)) program->atom_op[IrStore::atom(id)] = op; }
Void ir_set_atom_kind(Program* program, IrAtomId id, U8 kind) noexcept { if (ir_atom_live(program, id)) program->atom_kind[IrStore::atom(id)] = kind; }
Void ir_set_atom_payload(Program* program, IrAtomId id, I64 payload) noexcept { if (ir_atom_live(program, id)) program->atom_payload[IrStore::atom(id)] = payload; }
Void ir_set_atom_name(Program* program, IrAtomId id, SymId name) noexcept { if (ir_atom_live(program, id)) program->atom_name[IrStore::atom(id)] = name; }
Void ir_set_atom_slot(Program* program, IrAtomId id, IrSlotId slot) noexcept { if (ir_atom_live(program, id)) program->atom_payload[IrStore::atom(id)] = static_cast<I64>(IrStore::slot(slot)); }
Void ir_set_atom_buf(Program* program, IrAtomId id, IrBufId buf) noexcept { if (ir_atom_live(program, id)) program->atom_payload[IrStore::atom(id)] = static_cast<I64>(IrStore::buf(buf)); }
U8 ir_stmt_op(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? program->stmt_op[IrStore::stmt(id)] : 0; }
SymId ir_stmt_dst(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? program->stmt_dst[IrStore::stmt(id)] : SymId{0xffffffffu}; }
IrSlotId ir_stmt_slot(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrStore::make_slot(program->stmt_slot[IrStore::stmt(id)]) : IrSlotId{}; }
IrAtomId ir_stmt_a_atom(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrStore::make_atom(program->stmt_a[IrStore::stmt(id)]) : IrAtomId{}; }
IrAtomId ir_stmt_b_atom(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrStore::make_atom(program->stmt_b[IrStore::stmt(id)]) : IrAtomId{}; }
IrAtomId ir_stmt_c_atom(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrStore::make_atom(program->stmt_c[IrStore::stmt(id)]) : IrAtomId{}; }
IrStmtId ir_stmt_b_stmt(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrStore::make_stmt(program->stmt_b[IrStore::stmt(id)]) : IrStmtId{}; }
IrStmtId ir_stmt_c_stmt(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrStore::make_stmt(program->stmt_c[IrStore::stmt(id)]) : IrStmtId{}; }
IrRoutineId ir_stmt_c_routine(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrStore::make_routine(program->stmt_c[IrStore::stmt(id)]) : IrRoutineId{}; }
IrSpriteId ir_stmt_c_sprite(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrStore::make_sprite(program->stmt_c[IrStore::stmt(id)]) : IrSpriteId{}; }
IrClassId ir_stmt_c_class(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrStore::make_class(program->stmt_c[IrStore::stmt(id)]) : IrClassId{}; }
IrBufId ir_stmt_c_buf(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrStore::make_buf(program->stmt_c[IrStore::stmt(id)]) : IrBufId{}; }
U32 ir_stmt_c_size(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? program->stmt_c[IrStore::stmt(id)] : 0; }
SymId ir_stmt_sym(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? program->stmt_sym[IrStore::stmt(id)] : SymId{0xffffffffu}; }
IrStmtId ir_stmt_next(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrStore::make_stmt(program->stmt_next[IrStore::stmt(id)]) : IrStmtId{}; }
IrArgId ir_stmt_arg_begin(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrStore::make_arg(program->stmt_arg_begin[IrStore::stmt(id)]) : IrArgId{}; }
U32 ir_stmt_arg_count(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? program->stmt_arg_count[IrStore::stmt(id)] : 0; }
U8 ir_stmt_type(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? program->stmt_type[IrStore::stmt(id)] : 0; }
U8 ir_stmt_bt(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? program->stmt_bt[IrStore::stmt(id)] : 0; }
U32 ir_stmt_flags(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? program->stmt_flags[IrStore::stmt(id)] : 0; }
Void ir_set_stmt_op(Program* program, IrStmtId id, U8 op) noexcept { if (ir_stmt_live(program, id)) program->stmt_op[IrStore::stmt(id)] = op; }
Void ir_set_stmt_dst(Program* program, IrStmtId id, SymId dst) noexcept { if (ir_stmt_live(program, id)) program->stmt_dst[IrStore::stmt(id)] = dst; }
Void ir_set_stmt_slot(Program* program, IrStmtId id, IrSlotId slot) noexcept { if (ir_stmt_live(program, id)) program->stmt_slot[IrStore::stmt(id)] = IrStore::slot(slot); }
Void ir_set_stmt_a_atom(Program* program, IrStmtId id, IrAtomId atom) noexcept { if (ir_stmt_live(program, id)) program->stmt_a[IrStore::stmt(id)] = IrStore::atom(atom); }
Void ir_set_stmt_b_atom(Program* program, IrStmtId id, IrAtomId atom) noexcept { if (ir_stmt_live(program, id)) program->stmt_b[IrStore::stmt(id)] = IrStore::atom(atom); }
Void ir_set_stmt_c_atom(Program* program, IrStmtId id, IrAtomId atom) noexcept { if (ir_stmt_live(program, id)) program->stmt_c[IrStore::stmt(id)] = IrStore::atom(atom); }
Void ir_set_stmt_b_stmt(Program* program, IrStmtId id, IrStmtId next) noexcept { if (ir_stmt_live(program, id)) program->stmt_b[IrStore::stmt(id)] = IrStore::stmt(next); }
Void ir_set_stmt_c_stmt(Program* program, IrStmtId id, IrStmtId next) noexcept { if (ir_stmt_live(program, id)) program->stmt_c[IrStore::stmt(id)] = IrStore::stmt(next); }
Void ir_set_stmt_c_routine(Program* program, IrStmtId id, IrRoutineId routine) noexcept { if (ir_stmt_live(program, id)) program->stmt_c[IrStore::stmt(id)] = IrStore::routine(routine); }
Void ir_set_stmt_c_sprite(Program* program, IrStmtId id, IrSpriteId sprite) noexcept { if (ir_stmt_live(program, id)) program->stmt_c[IrStore::stmt(id)] = IrStore::sprite(sprite); }
Void ir_set_stmt_c_class(Program* program, IrStmtId id, IrClassId cls) noexcept { if (ir_stmt_live(program, id)) program->stmt_c[IrStore::stmt(id)] = IrStore::cls(cls); }
Void ir_set_stmt_c_buf(Program* program, IrStmtId id, IrBufId buf) noexcept { if (ir_stmt_live(program, id)) program->stmt_c[IrStore::stmt(id)] = IrStore::buf(buf); }
Void ir_set_stmt_c_size(Program* program, IrStmtId id, U32 size) noexcept { if (ir_stmt_live(program, id)) program->stmt_c[IrStore::stmt(id)] = size; }
Void ir_set_stmt_sym(Program* program, IrStmtId id, SymId name) noexcept { if (ir_stmt_live(program, id)) program->stmt_sym[IrStore::stmt(id)] = name; }
Void ir_set_stmt_next(Program* program, IrStmtId id, IrStmtId next) noexcept { if (ir_stmt_live(program, id)) program->stmt_next[IrStore::stmt(id)] = IrStore::stmt(next); }
Void ir_set_stmt_arg_begin(Program* program, IrStmtId id, IrArgId begin) noexcept { if (ir_stmt_live(program, id)) program->stmt_arg_begin[IrStore::stmt(id)] = IrStore::arg(begin); }
Void ir_set_stmt_arg_count(Program* program, IrStmtId id, U32 count) noexcept { if (ir_stmt_live(program, id)) program->stmt_arg_count[IrStore::stmt(id)] = count; }
Void ir_set_stmt_type(Program* program, IrStmtId id, U8 type) noexcept { if (ir_stmt_live(program, id)) program->stmt_type[IrStore::stmt(id)] = type; }
Void ir_set_stmt_bt(Program* program, IrStmtId id, U8 bt) noexcept { if (ir_stmt_live(program, id)) program->stmt_bt[IrStore::stmt(id)] = bt; }
Void ir_set_stmt_flags(Program* program, IrStmtId id, U32 flags) noexcept { if (ir_stmt_live(program, id)) program->stmt_flags[IrStore::stmt(id)] = flags; }
Void ir_or_stmt_flags(Program* program, IrStmtId id, U32 flags) noexcept { if (ir_stmt_live(program, id)) program->stmt_flags[IrStore::stmt(id)] |= flags; }
IrStmtId ir_arg_pred(const Program* program, IrArgId id) noexcept { return ir_arg_live(program, id) ? IrStore::make_stmt(program->arg_pred[IrStore::arg(id)]) : IrStmtId{}; }
SymId ir_arg_pred_name(const Program* program, IrArgId id) noexcept { return ir_arg_live(program, id) ? program->arg_pred_name[IrStore::arg(id)] : SymId{0xffffffffu}; }
IrAtomId ir_arg_atom(const Program* program, IrArgId id) noexcept { return ir_arg_live(program, id) ? IrStore::make_atom(program->arg_atom[IrStore::arg(id)]) : IrAtomId{}; }
Void ir_set_arg_pred(Program* program, IrArgId id, IrStmtId pred) noexcept { if (ir_arg_live(program, id)) program->arg_pred[IrStore::arg(id)] = IrStore::stmt(pred); }
Void ir_set_arg_atom(Program* program, IrArgId id, IrAtomId atom) noexcept { if (ir_arg_live(program, id)) program->arg_atom[IrStore::arg(id)] = IrStore::atom(atom); }
Void ir_set_arg_pred_name(Program* program, IrArgId id, SymId name) noexcept { if (ir_arg_live(program, id)) program->arg_pred_name[IrStore::arg(id)] = name; }
SymId ir_routine_name(const Program* program, IrRoutineId id) noexcept { return ir_routine_live(program, id) ? program->routine_name[IrStore::routine(id)] : SymId{0xffffffffu}; }
IrParamId ir_routine_param_begin(const Program* program, IrRoutineId id) noexcept { return ir_routine_live(program, id) ? IrStore::make_param(program->routine_param_begin[IrStore::routine(id)]) : IrParamId{}; }
U32 ir_routine_param_count(const Program* program, IrRoutineId id) noexcept { return ir_routine_live(program, id) ? program->routine_param_count[IrStore::routine(id)] : 0; }
IrStmtId ir_routine_entry(const Program* program, IrRoutineId id) noexcept { return ir_routine_live(program, id) ? IrStore::make_stmt(program->routine_entry[IrStore::routine(id)]) : IrStmtId{}; }
U8 ir_routine_result(const Program* program, IrRoutineId id) noexcept { return ir_routine_live(program, id) ? program->routine_result[IrStore::routine(id)] : 0; }
Void ir_set_routine_entry(Program* program, IrRoutineId id, IrStmtId entry) noexcept { if (ir_routine_live(program, id)) program->routine_entry[IrStore::routine(id)] = IrStore::stmt(entry); }
Void ir_set_routine_result(Program* program, IrRoutineId id, U8 result) noexcept { if (ir_routine_live(program, id)) program->routine_result[IrStore::routine(id)] = result; }
Void ir_set_routine_param_begin(Program* program, IrRoutineId id, IrParamId begin) noexcept { if (ir_routine_live(program, id)) program->routine_param_begin[IrStore::routine(id)] = IrStore::param(begin); }
Void ir_set_routine_param_count(Program* program, IrRoutineId id, U32 count) noexcept { if (ir_routine_live(program, id)) program->routine_param_count[IrStore::routine(id)] = count; }
SymId ir_sprite_name(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? program->sprite_name[IrStore::sprite(id)] : SymId{0xffffffffu}; }
IrParamId ir_sprite_param_begin(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? IrStore::make_param(program->sprite_param_begin[IrStore::sprite(id)]) : IrParamId{}; }
U32 ir_sprite_param_count(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? program->sprite_param_count[IrStore::sprite(id)] : 0; }
IrSlotId ir_sprite_slot_begin(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? IrStore::make_slot(program->sprite_slot_begin[IrStore::sprite(id)]) : IrSlotId{}; }
U32 ir_sprite_slot_count(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? program->sprite_slot_count[IrStore::sprite(id)] : 0; }
IrStmtId ir_sprite_entry(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? IrStore::make_stmt(program->sprite_entry[IrStore::sprite(id)]) : IrStmtId{}; }
IrSpriteId ir_sprite_origin(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? IrStore::make_sprite(program->sprite_origin[IrStore::sprite(id)]) : IrSpriteId{}; }
IrClassId ir_sprite_class(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? IrStore::make_class(program->sprite_class[IrStore::sprite(id)]) : IrClassId{}; }
IrSpriteId ir_main_sprite(const Program* program) noexcept { return program == nullptr ? IrSpriteId{} : IrStore::make_sprite(program->main_sprite); }
Void ir_set_sprite_entry(Program* program, IrSpriteId id, IrStmtId entry) noexcept { if (ir_sprite_live(program, id)) program->sprite_entry[IrStore::sprite(id)] = IrStore::stmt(entry); }
Void ir_set_sprite_origin(Program* program, IrSpriteId id, IrSpriteId origin) noexcept { if (ir_sprite_live(program, id)) program->sprite_origin[IrStore::sprite(id)] = IrStore::sprite(origin); }
Void ir_set_sprite_class(Program* program, IrSpriteId id, IrClassId cls) noexcept { if (ir_sprite_live(program, id)) program->sprite_class[IrStore::sprite(id)] = IrStore::cls(cls); }
Void ir_set_sprite_param_begin(Program* program, IrSpriteId id, IrParamId begin) noexcept { if (ir_sprite_live(program, id)) program->sprite_param_begin[IrStore::sprite(id)] = IrStore::param(begin); }
Void ir_set_sprite_param_count(Program* program, IrSpriteId id, U32 count) noexcept { if (ir_sprite_live(program, id)) program->sprite_param_count[IrStore::sprite(id)] = count; }
Void ir_set_sprite_slot_begin(Program* program, IrSpriteId id, IrSlotId begin) noexcept { if (ir_sprite_live(program, id)) program->sprite_slot_begin[IrStore::sprite(id)] = IrStore::slot(begin); }
Void ir_set_sprite_slot_count(Program* program, IrSpriteId id, U32 count) noexcept { if (ir_sprite_live(program, id)) program->sprite_slot_count[IrStore::sprite(id)] = count; }
Void ir_set_main_sprite(Program* program, IrSpriteId id) noexcept { if (program != nullptr) program->main_sprite = IrStore::sprite(id); }
SymId ir_class_name(const Program* program, IrClassId id) noexcept { return ir_class_live(program, id) ? program->class_name[IrStore::cls(id)] : SymId{0xffffffffu}; }
U32 ir_class_slot_count(const Program* program, IrClassId id) noexcept { return ir_class_live(program, id) ? program->class_slot_count[IrStore::cls(id)] : 0; }
SymId ir_buf_name(const Program* program, IrBufId id) noexcept { return ir_buf_live(program, id) ? program->buf_name[IrStore::buf(id)] : SymId{0xffffffffu}; }
U8 ir_buf_bt(const Program* program, IrBufId id) noexcept { return ir_buf_live(program, id) ? program->buf_bt[IrStore::buf(id)] : 0; }
U8 ir_buf_kind(const Program* program, IrBufId id) noexcept { return ir_buf_live(program, id) ? program->buf_kind[IrStore::buf(id)] : 0; }
U32 ir_buf_size(const Program* program, IrBufId id) noexcept { return ir_buf_live(program, id) ? program->buf_size[IrStore::buf(id)] : 0; }
Void ir_set_buf_bt(Program* program, IrBufId id, U8 bt) noexcept { if (ir_buf_live(program, id)) program->buf_bt[IrStore::buf(id)] = bt; }
Void ir_set_buf_kind(Program* program, IrBufId id, U8 kind) noexcept { if (ir_buf_live(program, id)) program->buf_kind[IrStore::buf(id)] = kind; }
Void ir_set_buf_size(Program* program, IrBufId id, U32 size) noexcept { if (ir_buf_live(program, id)) program->buf_size[IrStore::buf(id)] = size; }
Void ir_set_class_slot_count(Program* program, IrClassId id, U32 count) noexcept { if (ir_class_live(program, id)) program->class_slot_count[IrStore::cls(id)] = count; }
Void ir_set_slot_sprite(Program* program, IrSlotId id, IrSpriteId sprite) noexcept { if (ir_slot_live(program, id)) program->slot_sprite[IrStore::slot(id)] = IrStore::sprite(sprite); }
Void ir_set_slot_owner_name(Program* program, IrSlotId id, SymId name) noexcept { if (ir_slot_live(program, id)) program->slot_owner_name[IrStore::slot(id)] = name; }
Void ir_set_slot_class(Program* program, IrSlotId id, IrClassId cls) noexcept { if (ir_slot_live(program, id)) program->slot_class[IrStore::slot(id)] = IrStore::cls(cls); }
Void ir_set_slot_offset(Program* program, IrSlotId id, U32 offset) noexcept { if (ir_slot_live(program, id)) program->slot_offset[IrStore::slot(id)] = offset; }
SymId ir_param_name(const Program* program, IrParamId id) noexcept { return ir_param_live(program, id) ? program->param_name[IrStore::param(id)] : SymId{0xffffffffu}; }
U8 ir_param_type(const Program* program, IrParamId id) noexcept { return ir_param_live(program, id) ? program->param_type[IrStore::param(id)] : 0; }
IrClassId ir_param_class(const Program* program, IrParamId id) noexcept { return ir_param_live(program, id) ? IrStore::make_class(program->param_class[IrStore::param(id)]) : IrClassId{}; }
U8 ir_param_bt(const Program* program, IrParamId id) noexcept { return ir_param_live(program, id) ? program->param_bt[IrStore::param(id)] : 0; }
Void ir_set_param_type(Program* program, IrParamId id, U8 type) noexcept { if (ir_param_live(program, id)) program->param_type[IrStore::param(id)] = type; }
Void ir_set_param_class(Program* program, IrParamId id, IrClassId cls) noexcept { if (ir_param_live(program, id)) program->param_class[IrStore::param(id)] = IrStore::cls(cls); }
Void ir_set_param_bt(Program* program, IrParamId id, U8 bt) noexcept { if (ir_param_live(program, id)) program->param_bt[IrStore::param(id)] = bt; }
IrSpriteId ir_slot_sprite(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? IrStore::make_sprite(program->slot_sprite[IrStore::slot(id)]) : IrSpriteId{}; }
SymId ir_slot_owner_name(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? program->slot_owner_name[IrStore::slot(id)] : SymId{0xffffffffu}; }
SymId ir_slot_name(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? program->slot_name[IrStore::slot(id)] : SymId{0xffffffffu}; }
IrClassId ir_slot_class(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? IrStore::make_class(program->slot_class[IrStore::slot(id)]) : IrClassId{}; }
U32 ir_slot_offset(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? program->slot_offset[IrStore::slot(id)] : 0; }
U8 ir_slot_type(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? program->slot_type[IrStore::slot(id)] : 0; }
U8 ir_slot_bt(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? program->slot_bt[IrStore::slot(id)] : 0; }
I64 ir_slot_init_data(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? program->slot_init_data[IrStore::slot(id)] : 0; }
U8 ir_slot_init_kind(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? program->slot_init_kind[IrStore::slot(id)] : 0; }
Void ir_set_slot_type(Program* program, IrSlotId id, U8 type) noexcept { if (ir_slot_live(program, id)) program->slot_type[IrStore::slot(id)] = type; }
Void ir_set_slot_bt(Program* program, IrSlotId id, U8 bt) noexcept { if (ir_slot_live(program, id)) program->slot_bt[IrStore::slot(id)] = bt; }
Void ir_set_slot_init_data(Program* program, IrSlotId id, I64 data) noexcept { if (ir_slot_live(program, id)) program->slot_init_data[IrStore::slot(id)] = data; }
Void ir_set_slot_init_kind(Program* program, IrSlotId id, U8 kind) noexcept { if (ir_slot_live(program, id)) program->slot_init_kind[IrStore::slot(id)] = kind; }
IrArgId ir_arg_end(const Program* program) noexcept { return program == nullptr ? IrArgId{} : IrStore::make_arg(program->arg_count); }
IrParamId ir_param_end(const Program* program) noexcept { return program == nullptr ? IrParamId{} : IrStore::make_param(program->param_count); }
Void ir_stmt_mark(U8* seen, IrStmtId id) noexcept { if (seen != nullptr && !ir_stmt_none(id)) seen[IrStore::stmt(id)] = 1; }
Bool ir_stmt_marked(const U8* seen, IrStmtId id) noexcept { return seen != nullptr && !ir_stmt_none(id) && seen[IrStore::stmt(id)] != 0; }
Void ir_atom_mark(U8* seen, IrAtomId id) noexcept { if (seen != nullptr && !ir_atom_none(id)) seen[IrStore::atom(id)] = 1; }
Bool ir_atom_marked(const U8* seen, IrAtomId id) noexcept { return seen != nullptr && !ir_atom_none(id) && seen[IrStore::atom(id)] != 0; }

IrAtomId ir_atom_first(const Program* program) noexcept { return program != nullptr && program->atom_count != 0 ? IrStore::make_atom(0) : IrAtomId{}; }
IrStmtId ir_stmt_first(const Program* program) noexcept { return program != nullptr && program->stmt_count != 0 ? IrStore::make_stmt(0) : IrStmtId{}; }
IrRoutineId ir_routine_first(const Program* program) noexcept { return program != nullptr && program->routine_count != 0 ? IrStore::make_routine(0) : IrRoutineId{}; }
IrSpriteId ir_sprite_first(const Program* program) noexcept { return program != nullptr && program->sprite_count != 0 ? IrStore::make_sprite(0) : IrSpriteId{}; }
IrClassId ir_class_first(const Program* program) noexcept { return program != nullptr && program->class_count != 0 ? IrStore::make_class(0) : IrClassId{}; }
IrBufId ir_buf_first(const Program* program) noexcept { return program != nullptr && program->buf_count != 0 ? IrStore::make_buf(0) : IrBufId{}; }
IrParamId ir_param_first(const Program* program) noexcept { return program != nullptr && program->param_count != 0 ? IrStore::make_param(0) : IrParamId{}; }
IrSlotId ir_slot_first(const Program* program) noexcept { return program != nullptr && program->slot_count != 0 ? IrStore::make_slot(0) : IrSlotId{}; }
IrArgId ir_arg_first(const Program* program) noexcept { return program != nullptr && program->arg_count != 0 ? IrStore::make_arg(0) : IrArgId{}; }
IrAtomId ir_next_atom(const Program* program, IrAtomId id) noexcept { if (!ir_atom_live(program, id)) return IrAtomId{}; U32 n = IrStore::atom(id) + 1u; return n < program->atom_count ? IrStore::make_atom(n) : IrAtomId{}; }
IrStmtId ir_next_stmt(const Program* program, IrStmtId id) noexcept { if (!ir_stmt_live(program, id)) return IrStmtId{}; U32 n = IrStore::stmt(id) + 1u; return n < program->stmt_count ? IrStore::make_stmt(n) : IrStmtId{}; }
IrRoutineId ir_next_routine(const Program* program, IrRoutineId id) noexcept { if (!ir_routine_live(program, id)) return IrRoutineId{}; U32 n = IrStore::routine(id) + 1u; return n < program->routine_count ? IrStore::make_routine(n) : IrRoutineId{}; }
IrSpriteId ir_next_sprite(const Program* program, IrSpriteId id) noexcept { if (!ir_sprite_live(program, id)) return IrSpriteId{}; U32 n = IrStore::sprite(id) + 1u; return n < program->sprite_count ? IrStore::make_sprite(n) : IrSpriteId{}; }
IrClassId ir_next_class(const Program* program, IrClassId id) noexcept { if (!ir_class_live(program, id)) return IrClassId{}; U32 n = IrStore::cls(id) + 1u; return n < program->class_count ? IrStore::make_class(n) : IrClassId{}; }
IrBufId ir_next_buf(const Program* program, IrBufId id) noexcept { if (!ir_buf_live(program, id)) return IrBufId{}; U32 n = IrStore::buf(id) + 1u; return n < program->buf_count ? IrStore::make_buf(n) : IrBufId{}; }
IrParamId ir_next_param(const Program* program, IrParamId id) noexcept { if (!ir_param_live(program, id)) return IrParamId{}; U32 n = IrStore::param(id) + 1u; return n < program->param_count ? IrStore::make_param(n) : IrParamId{}; }
IrSlotId ir_next_slot(const Program* program, IrSlotId id) noexcept { if (!ir_slot_live(program, id)) return IrSlotId{}; U32 n = IrStore::slot(id) + 1u; return n < program->slot_count ? IrStore::make_slot(n) : IrSlotId{}; }
IrArgId ir_next_arg(const Program* program, IrArgId id) noexcept { if (!ir_arg_live(program, id)) return IrArgId{}; U32 n = IrStore::arg(id) + 1u; return n < program->arg_count ? IrStore::make_arg(n) : IrArgId{}; }
IrParamId ir_routine_param_first(const Program* program, IrRoutineId routine) noexcept { return ir_routine_param_count(program, routine) == 0 ? IrParamId{} : ir_routine_param_begin(program, routine); }
IrParamId ir_sprite_param_first(const Program* program, IrSpriteId sprite) noexcept { return ir_sprite_param_count(program, sprite) == 0 ? IrParamId{} : ir_sprite_param_begin(program, sprite); }
IrParamId ir_routine_param_next(const Program* program, IrRoutineId routine, IrParamId id) noexcept {
    IrParamId next = ir_next_param(program, id);
    if (ir_param_none(next)) return IrParamId{};
    IrParamId begin = ir_routine_param_begin(program, routine);
    U32 off = IrStore::param(next) - IrStore::param(begin);
    return off < ir_routine_param_count(program, routine) ? next : IrParamId{};
}
IrParamId ir_sprite_param_next(const Program* program, IrSpriteId sprite, IrParamId id) noexcept {
    IrParamId next = ir_next_param(program, id);
    if (ir_param_none(next)) return IrParamId{};
    IrParamId begin = ir_sprite_param_begin(program, sprite);
    U32 off = IrStore::param(next) - IrStore::param(begin);
    return off < ir_sprite_param_count(program, sprite) ? next : IrParamId{};
}
IrArgId ir_stmt_arg_first(const Program* program, IrStmtId stmt) noexcept { return ir_stmt_arg_count(program, stmt) == 0 ? IrArgId{} : ir_stmt_arg_begin(program, stmt); }
IrArgId ir_stmt_arg_next(const Program* program, IrStmtId stmt, IrArgId id) noexcept {
    IrArgId next = ir_next_arg(program, id);
    if (ir_arg_none(next)) return IrArgId{};
    IrArgId begin = ir_stmt_arg_begin(program, stmt);
    U32 off = IrStore::arg(next) - IrStore::arg(begin);
    return off < ir_stmt_arg_count(program, stmt) ? next : IrArgId{};
}
IrArgId ir_stmt_arg_second(const Program* program, IrStmtId stmt) noexcept { return ir_stmt_arg_next(program, stmt, ir_stmt_arg_first(program, stmt)); }
IrParamId ir_param_cursor(const Program* program) noexcept { return program == nullptr ? IrParamId{} : IrStore::make_param(program->param_count); }
IrSlotId ir_slot_cursor(const Program* program) noexcept { return program == nullptr ? IrSlotId{} : IrStore::make_slot(program->slot_count); }
IrArgId ir_arg_cursor(const Program* program) noexcept { return program == nullptr ? IrArgId{} : IrStore::make_arg(program->arg_count); }
U32 ir_stmt_count(const Program* program) noexcept { return program == nullptr ? 0 : program->stmt_count; }
U32 ir_atom_count(const Program* program) noexcept { return program == nullptr ? 0 : program->atom_count; }
U32 ir_slot_count(const Program* program) noexcept { return program == nullptr ? 0 : program->slot_count; }
U32 ir_param_count(const Program* program) noexcept { return program == nullptr ? 0 : program->param_count; }
U32 ir_sprite_count(const Program* program) noexcept { return program == nullptr ? 0 : program->sprite_count; }
U32 ir_routine_count(const Program* program) noexcept { return program == nullptr ? 0 : program->routine_count; }
U32 ir_class_count(const Program* program) noexcept { return program == nullptr ? 0 : program->class_count; }
U32 ir_buf_count(const Program* program) noexcept { return program == nullptr ? 0 : program->buf_count; }

static Void ir_store_at(Void* table, U32 bytes, U32 index, const Void* value) noexcept {
    if (table == nullptr || value == nullptr || index == id_none()) return;
    mem_copy(static_cast<U8*>(table) + static_cast<Size>(index) * bytes, value, bytes);
}
static Void ir_load_at(const Void* table, U32 bytes, U32 index, Void* value) noexcept {
    if (table == nullptr || value == nullptr || index == id_none()) return;
    mem_copy(value, static_cast<const U8*>(table) + static_cast<Size>(index) * bytes, bytes);
}
Void ir_stmt_store(Void* table, U32 bytes, IrStmtId id, const Void* value) noexcept { ir_store_at(table, bytes, IrStore::stmt(id), value); }
Void ir_stmt_load(const Void* table, U32 bytes, IrStmtId id, Void* value) noexcept { ir_load_at(table, bytes, IrStore::stmt(id), value); }
Void ir_atom_store(Void* table, U32 bytes, IrAtomId id, const Void* value) noexcept { ir_store_at(table, bytes, IrStore::atom(id), value); }
Void ir_atom_load(const Void* table, U32 bytes, IrAtomId id, Void* value) noexcept { ir_load_at(table, bytes, IrStore::atom(id), value); }
Void ir_slot_store(Void* table, U32 bytes, IrSlotId id, const Void* value) noexcept { ir_store_at(table, bytes, IrStore::slot(id), value); }
Void ir_slot_load(const Void* table, U32 bytes, IrSlotId id, Void* value) noexcept { ir_load_at(table, bytes, IrStore::slot(id), value); }
Void ir_sprite_store(Void* table, U32 bytes, IrSpriteId id, const Void* value) noexcept { ir_store_at(table, bytes, IrStore::sprite(id), value); }
Void ir_sprite_load(const Void* table, U32 bytes, IrSpriteId id, Void* value) noexcept { ir_load_at(table, bytes, IrStore::sprite(id), value); }
Void ir_routine_store(Void* table, U32 bytes, IrRoutineId id, const Void* value) noexcept { ir_store_at(table, bytes, IrStore::routine(id), value); }
Void ir_routine_load(const Void* table, U32 bytes, IrRoutineId id, Void* value) noexcept { ir_load_at(table, bytes, IrStore::routine(id), value); }
Void ir_param_store(Void* table, U32 bytes, IrParamId id, const Void* value) noexcept { ir_store_at(table, bytes, IrStore::param(id), value); }
Void ir_param_load(const Void* table, U32 bytes, IrParamId id, Void* value) noexcept { ir_load_at(table, bytes, IrStore::param(id), value); }
Void ir_buf_store(Void* table, U32 bytes, IrBufId id, const Void* value) noexcept { ir_store_at(table, bytes, IrStore::buf(id), value); }
Void ir_buf_load(const Void* table, U32 bytes, IrBufId id, Void* value) noexcept { ir_load_at(table, bytes, IrStore::buf(id), value); }
Void ir_class_store(Void* table, U32 bytes, IrClassId id, const Void* value) noexcept { ir_store_at(table, bytes, IrStore::cls(id), value); }
Void ir_class_load(const Void* table, U32 bytes, IrClassId id, Void* value) noexcept { ir_load_at(table, bytes, IrStore::cls(id), value); }
U32 ir_slot_key(IrSlotId id) noexcept { return ir_slot_none(id) ? id_none() : 0x40000000u + IrStore::slot(id); }
I64 ir_class_word(IrClassId id) noexcept { return ir_class_none(id) ? static_cast<I64>(id_none()) : static_cast<I64>(IrStore::cls(id)); }
IrClassId ir_class_from_word(I64 word) noexcept { return word < 0 ? IrClassId{} : IrStore::make_class(static_cast<U32>(word)); }
U8 ir_stmt_byte(const U8* table, IrStmtId id) noexcept { return table == nullptr || ir_stmt_none(id) ? 0 : table[IrStore::stmt(id)]; }
Void ir_stmt_set_byte(U8* table, IrStmtId id, U8 value) noexcept { if (table != nullptr && !ir_stmt_none(id)) table[IrStore::stmt(id)] = value; }
U8 ir_slot_byte(const U8* table, IrSlotId id) noexcept { return table == nullptr || ir_slot_none(id) ? 0 : table[IrStore::slot(id)]; }
U8 ir_param_byte(const U8* table, IrParamId id) noexcept { return table == nullptr || ir_param_none(id) ? 0 : table[IrStore::param(id)]; }
Void ir_slot_set_byte(U8* table, IrSlotId id, U8 value) noexcept { if (table != nullptr && !ir_slot_none(id)) table[IrStore::slot(id)] = value; }
Void ir_param_set_byte(U8* table, IrParamId id, U8 value) noexcept { if (table != nullptr && !ir_param_none(id)) table[IrStore::param(id)] = value; }
U8 ir_buf_byte(const U8* table, IrBufId id) noexcept { return table == nullptr || ir_buf_none(id) ? 0 : table[IrStore::buf(id)]; }
Void ir_buf_set_byte(U8* table, IrBufId id, U8 value) noexcept { if (table != nullptr && !ir_buf_none(id)) table[IrStore::buf(id)] = value; }
U8 ir_sprite_byte(const U8* table, IrSpriteId id) noexcept { return table == nullptr || ir_sprite_none(id) ? 0 : table[IrStore::sprite(id)]; }
Void ir_sprite_set_byte(U8* table, IrSpriteId id, U8 value) noexcept { if (table != nullptr && !ir_sprite_none(id)) table[IrStore::sprite(id)] = value; }
U8 ir_routine_byte(const U8* table, IrRoutineId id) noexcept { return table == nullptr || ir_routine_none(id) ? 0 : table[IrStore::routine(id)]; }
Void ir_routine_set_byte(U8* table, IrRoutineId id, U8 value) noexcept { if (table != nullptr && !ir_routine_none(id)) table[IrStore::routine(id)] = value; }
Void ir_trace_stmt(IrStmtId* trace, U32 at, IrStmtId id) noexcept { if (trace != nullptr) trace[at] = id; }
Bool ir_stmt_has_flag(const Program* program, IrStmtId id, U32 bit) noexcept { return stmt_has_flag(ir_stmt_flags(program, id), bit); }
IrParamId ir_sprite_value_param_first(const Program* program, IrSpriteId sprite) noexcept {
    for (IrParamId p = ir_sprite_param_first(program, sprite); !ir_param_none(p); p = ir_sprite_param_next(program, sprite, p)) {
        if (ir_param_type(program, p) != static_cast<U8>(Type::Frame)) return p;
    }
    return IrParamId{};
}
IrParamId ir_sprite_value_param_next(const Program* program, IrSpriteId sprite, IrParamId id) noexcept {
    for (IrParamId p = ir_sprite_param_next(program, sprite, id); !ir_param_none(p); p = ir_sprite_param_next(program, sprite, p)) {
        if (ir_param_type(program, p) != static_cast<U8>(Type::Frame)) return p;
    }
    return IrParamId{};
}
IrSlotId ir_sprite_slot_first(const Program* program, IrSpriteId sprite) noexcept { return ir_sprite_slot_count(program, sprite) == 0 ? IrSlotId{} : ir_sprite_slot_begin(program, sprite); }
IrSlotId ir_sprite_slot_next(const Program* program, IrSpriteId sprite, IrSlotId id) noexcept {
    IrSlotId next = ir_next_slot(program, id);
    if (ir_slot_none(next)) return IrSlotId{};
    IrSlotId begin = ir_sprite_slot_begin(program, sprite);
    U32 off = IrStore::slot(next) - IrStore::slot(begin);
    return off < ir_sprite_slot_count(program, sprite) ? next : IrSlotId{};
}
Status ir_stmt_bits_init(IdBitSet* set, const Program* program) noexcept { return id_bitset_init(set, program == nullptr ? nullptr : program->arena, program == nullptr ? 0 : program->stmt_count); }
Status ir_atom_bits_init(IdBitSet* set, const Program* program) noexcept { return id_bitset_init(set, program == nullptr ? nullptr : program->arena, program == nullptr ? 0 : program->atom_count); }
Status ir_slot_bits_init(IdBitSet* set, const Program* program) noexcept { return id_bitset_init(set, program == nullptr ? nullptr : program->arena, program == nullptr ? 0 : program->slot_count); }
Status ir_param_bits_init(IdBitSet* set, const Program* program) noexcept { return id_bitset_init(set, program == nullptr ? nullptr : program->arena, program == nullptr ? 0 : program->param_count); }
Status ir_buf_bits_init(IdBitSet* set, const Program* program) noexcept { return id_bitset_init(set, program == nullptr ? nullptr : program->arena, program == nullptr ? 0 : program->buf_count); }
Status ir_sprite_bits_init(IdBitSet* set, const Program* program) noexcept { return id_bitset_init(set, program == nullptr ? nullptr : program->arena, program == nullptr ? 0 : program->sprite_count); }
Status ir_routine_bits_init(IdBitSet* set, const Program* program) noexcept { return id_bitset_init(set, program == nullptr ? nullptr : program->arena, program == nullptr ? 0 : program->routine_count); }
Void ir_stmt_bits_mark(IdBitSet* set, IrStmtId id) noexcept { id_bitset_mark_raw(set, IrStore::stmt(id)); }
Bool ir_stmt_bits_marked(const IdBitSet* set, IrStmtId id) noexcept { return id_bitset_marked_raw(set, IrStore::stmt(id)); }
Void ir_atom_bits_mark(IdBitSet* set, IrAtomId id) noexcept { id_bitset_mark_raw(set, IrStore::atom(id)); }
Bool ir_atom_bits_marked(const IdBitSet* set, IrAtomId id) noexcept { return id_bitset_marked_raw(set, IrStore::atom(id)); }
Void ir_slot_bits_mark(IdBitSet* set, IrSlotId id) noexcept { id_bitset_mark_raw(set, IrStore::slot(id)); }
Bool ir_slot_bits_marked(const IdBitSet* set, IrSlotId id) noexcept { return id_bitset_marked_raw(set, IrStore::slot(id)); }
Void ir_param_bits_mark(IdBitSet* set, IrParamId id) noexcept { id_bitset_mark_raw(set, IrStore::param(id)); }
Bool ir_param_bits_marked(const IdBitSet* set, IrParamId id) noexcept { return id_bitset_marked_raw(set, IrStore::param(id)); }
Void ir_buf_bits_mark(IdBitSet* set, IrBufId id) noexcept { id_bitset_mark_raw(set, IrStore::buf(id)); }
Bool ir_buf_bits_marked(const IdBitSet* set, IrBufId id) noexcept { return id_bitset_marked_raw(set, IrStore::buf(id)); }
Void ir_sprite_bits_mark(IdBitSet* set, IrSpriteId id) noexcept { id_bitset_mark_raw(set, IrStore::sprite(id)); }
Bool ir_sprite_bits_marked(const IdBitSet* set, IrSpriteId id) noexcept { return id_bitset_marked_raw(set, IrStore::sprite(id)); }
Void ir_routine_bits_mark(IdBitSet* set, IrRoutineId id) noexcept { id_bitset_mark_raw(set, IrStore::routine(id)); }
Bool ir_routine_bits_marked(const IdBitSet* set, IrRoutineId id) noexcept { return id_bitset_marked_raw(set, IrStore::routine(id)); }
Status ir_stmt_map_init(IdMap* map, const Program* program, U32 elem_size) noexcept { return id_map_init(map, program == nullptr ? nullptr : program->arena, elem_size, program == nullptr ? 0 : program->stmt_count); }
Status ir_atom_map_init(IdMap* map, const Program* program, U32 elem_size) noexcept { return id_map_init(map, program == nullptr ? nullptr : program->arena, elem_size, program == nullptr ? 0 : program->atom_count); }
Status ir_slot_map_init(IdMap* map, const Program* program, U32 elem_size) noexcept { return id_map_init(map, program == nullptr ? nullptr : program->arena, elem_size, program == nullptr ? 0 : program->slot_count); }
Status ir_param_map_init(IdMap* map, const Program* program, U32 elem_size) noexcept { return id_map_init(map, program == nullptr ? nullptr : program->arena, elem_size, program == nullptr ? 0 : program->param_count); }
Status ir_buf_map_init(IdMap* map, const Program* program, U32 elem_size) noexcept { return id_map_init(map, program == nullptr ? nullptr : program->arena, elem_size, program == nullptr ? 0 : program->buf_count); }
Status ir_sprite_map_init(IdMap* map, const Program* program, U32 elem_size) noexcept { return id_map_init(map, program == nullptr ? nullptr : program->arena, elem_size, program == nullptr ? 0 : program->sprite_count); }
Status ir_routine_map_init(IdMap* map, const Program* program, U32 elem_size) noexcept { return id_map_init(map, program == nullptr ? nullptr : program->arena, elem_size, program == nullptr ? 0 : program->routine_count); }
Void ir_stmt_map_set(IdMap* map, IrStmtId id, const Void* value) noexcept { id_map_set_raw(map, IrStore::stmt(id), value); }
Void ir_stmt_map_get(const IdMap* map, IrStmtId id, Void* value) noexcept { id_map_get_raw(map, IrStore::stmt(id), value); }
Void ir_atom_map_set(IdMap* map, IrAtomId id, const Void* value) noexcept { id_map_set_raw(map, IrStore::atom(id), value); }
Void ir_atom_map_get(const IdMap* map, IrAtomId id, Void* value) noexcept { id_map_get_raw(map, IrStore::atom(id), value); }
Void ir_slot_map_set(IdMap* map, IrSlotId id, const Void* value) noexcept { id_map_set_raw(map, IrStore::slot(id), value); }
Void ir_slot_map_get(const IdMap* map, IrSlotId id, Void* value) noexcept { id_map_get_raw(map, IrStore::slot(id), value); }
Void ir_param_map_set(IdMap* map, IrParamId id, const Void* value) noexcept { id_map_set_raw(map, IrStore::param(id), value); }
Void ir_param_map_get(const IdMap* map, IrParamId id, Void* value) noexcept { id_map_get_raw(map, IrStore::param(id), value); }
Void ir_buf_map_set(IdMap* map, IrBufId id, const Void* value) noexcept { id_map_set_raw(map, IrStore::buf(id), value); }
Void ir_buf_map_get(const IdMap* map, IrBufId id, Void* value) noexcept { id_map_get_raw(map, IrStore::buf(id), value); }
Void ir_sprite_map_set(IdMap* map, IrSpriteId id, const Void* value) noexcept { id_map_set_raw(map, IrStore::sprite(id), value); }
Void ir_sprite_map_get(const IdMap* map, IrSpriteId id, Void* value) noexcept { id_map_get_raw(map, IrStore::sprite(id), value); }
Void ir_routine_map_set(IdMap* map, IrRoutineId id, const Void* value) noexcept { id_map_set_raw(map, IrStore::routine(id), value); }
Void ir_routine_map_get(const IdMap* map, IrRoutineId id, Void* value) noexcept { id_map_get_raw(map, IrStore::routine(id), value); }
Status program_truncate(Program* program, U32 stmt_count, U32 arg_count, U32 atom_count) noexcept {
    if (program == nullptr) return Status::BadArg;
    if (stmt_count > program->stmt_count || arg_count > program->arg_count || atom_count > program->atom_count) return Status::BadArg;
    program->stmt_count = stmt_count;
    program->arg_count = arg_count;
    program->atom_count = atom_count;
    return Status::Ok;
}
Void program_mark_slots_indexed(Program* program) noexcept { if (program != nullptr) program->slots_indexed = 1; }
Bool program_slots_indexed(const Program* program) noexcept { return program != nullptr && program->slots_indexed != 0; }
SymTab* program_syms(const Program* program) noexcept { return program == nullptr ? nullptr : program->syms; }
Arena* program_arena(const Program* program) noexcept { return program == nullptr ? nullptr : program->arena; }
U8* program_stmt_bt_col(Program* program) noexcept { return program == nullptr ? nullptr : program->stmt_bt; }

} // namespace pe
