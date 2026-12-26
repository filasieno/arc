#include "ir_store.hpp"
#include "pe/ir.hpp"
#include "id_store.hpp"

namespace pe {

Bool ir_atom_none(IrAtomId id) noexcept { return ir_atom_idx(id) == id_none(); }
Bool ir_stmt_none(IrStmtId id) noexcept { return ir_stmt_idx(id) == id_none(); }
Bool ir_routine_none(IrRoutineId id) noexcept { return ir_routine_idx(id) == id_none(); }
Bool ir_sprite_none(IrSpriteId id) noexcept { return ir_sprite_idx(id) == id_none(); }
Bool ir_class_none(IrClassId id) noexcept { return ir_class_idx(id) == id_none(); }
Bool ir_buf_none(IrBufId id) noexcept { return ir_buf_idx(id) == id_none(); }
Bool ir_param_none(IrParamId id) noexcept { return ir_param_idx(id) == id_none(); }
Bool ir_slot_none(IrSlotId id) noexcept { return ir_slot_idx(id) == id_none(); }
Bool operator==(IrAtomId a, IrAtomId b) noexcept { return ir_atom_idx(a) == ir_atom_idx(b); }
Bool operator!=(IrAtomId a, IrAtomId b) noexcept { return ir_atom_idx(a) != ir_atom_idx(b); }
Bool operator==(IrStmtId a, IrStmtId b) noexcept { return ir_stmt_idx(a) == ir_stmt_idx(b); }
Bool operator!=(IrStmtId a, IrStmtId b) noexcept { return ir_stmt_idx(a) != ir_stmt_idx(b); }
Bool operator==(IrRoutineId a, IrRoutineId b) noexcept { return ir_routine_idx(a) == ir_routine_idx(b); }
Bool operator!=(IrRoutineId a, IrRoutineId b) noexcept { return ir_routine_idx(a) != ir_routine_idx(b); }
Bool operator==(IrSpriteId a, IrSpriteId b) noexcept { return ir_sprite_idx(a) == ir_sprite_idx(b); }
Bool operator!=(IrSpriteId a, IrSpriteId b) noexcept { return ir_sprite_idx(a) != ir_sprite_idx(b); }
Bool operator==(IrClassId a, IrClassId b) noexcept { return ir_class_idx(a) == ir_class_idx(b); }
Bool operator!=(IrClassId a, IrClassId b) noexcept { return ir_class_idx(a) != ir_class_idx(b); }
Bool operator==(IrBufId a, IrBufId b) noexcept { return ir_buf_idx(a) == ir_buf_idx(b); }
Bool operator!=(IrBufId a, IrBufId b) noexcept { return ir_buf_idx(a) != ir_buf_idx(b); }
Bool operator==(IrParamId a, IrParamId b) noexcept { return ir_param_idx(a) == ir_param_idx(b); }
Bool operator!=(IrParamId a, IrParamId b) noexcept { return ir_param_idx(a) != ir_param_idx(b); }
Bool operator==(IrSlotId a, IrSlotId b) noexcept { return ir_slot_idx(a) == ir_slot_idx(b); }
Bool operator!=(IrSlotId a, IrSlotId b) noexcept { return ir_slot_idx(a) != ir_slot_idx(b); }
Bool operator==(IrArgId a, IrArgId b) noexcept { return ir_arg_idx(a) == ir_arg_idx(b); }
Bool operator!=(IrArgId a, IrArgId b) noexcept { return ir_arg_idx(a) != ir_arg_idx(b); }
Bool ir_arg_none(IrArgId id) noexcept { return ir_arg_idx(id) == id_none(); }
Bool ir_atom_live(const Program* program, IrAtomId id) noexcept { return program != nullptr && ir_atom_idx(id) < irstore(program)->atom_count; }
Bool ir_stmt_live(const Program* program, IrStmtId id) noexcept { return program != nullptr && ir_stmt_idx(id) < irstore(program)->stmt_count; }
Bool ir_routine_live(const Program* program, IrRoutineId id) noexcept { return program != nullptr && ir_routine_idx(id) < irstore(program)->routine_count; }
Bool ir_sprite_live(const Program* program, IrSpriteId id) noexcept { return program != nullptr && ir_sprite_idx(id) < irstore(program)->sprite_count; }
Bool ir_class_live(const Program* program, IrClassId id) noexcept { return program != nullptr && ir_class_idx(id) < irstore(program)->class_count; }
Bool ir_buf_live(const Program* program, IrBufId id) noexcept { return program != nullptr && ir_buf_idx(id) < irstore(program)->buf_count; }
Bool ir_param_live(const Program* program, IrParamId id) noexcept { return program != nullptr && ir_param_idx(id) < irstore(program)->param_count; }
Bool ir_slot_live(const Program* program, IrSlotId id) noexcept { return program != nullptr && ir_slot_idx(id) < irstore(program)->slot_count; }
Bool ir_arg_live(const Program* program, IrArgId id) noexcept { return program != nullptr && ir_arg_idx(id) < irstore(program)->arg_count; }
IrParamId ir_last_param(const Program* program) noexcept { return program == nullptr || irstore(program)->param_count == 0 ? IrParamId{} : ir_param_from_idx(irstore(program)->param_count - 1u); }
IrSlotId ir_last_slot(const Program* program) noexcept { return program == nullptr || irstore(program)->slot_count == 0 ? IrSlotId{} : ir_slot_from_idx(irstore(program)->slot_count - 1u); }
U8 ir_atom_op(const Program* program, IrAtomId id) noexcept { return ir_atom_live(program, id) ? irstore(program)->atom_op[ir_atom_idx(id)] : 0; }
U8 ir_atom_kind(const Program* program, IrAtomId id) noexcept { return ir_atom_live(program, id) ? irstore(program)->atom_kind[ir_atom_idx(id)] : 0; }
I64 ir_atom_payload(const Program* program, IrAtomId id) noexcept { return ir_atom_live(program, id) ? irstore(program)->atom_payload[ir_atom_idx(id)] : 0; }
SymId ir_atom_name(const Program* program, IrAtomId id) noexcept { return ir_atom_live(program, id) ? irstore(program)->atom_name[ir_atom_idx(id)] : SymId{}; }
SymId ir_atom_frame(const Program* program, IrAtomId id) noexcept { return ir_atom_live(program, id) ? irstore(program)->atom_frame[ir_atom_idx(id)] : SymId{}; }
IrSlotId ir_atom_slot(const Program* program, IrAtomId id) noexcept { return ir_atom_live(program, id) ? ir_slot_from_idx(static_cast<U32>(irstore(program)->atom_payload[ir_atom_idx(id)])) : IrSlotId{}; }
IrBufId ir_atom_buf(const Program* program, IrAtomId id) noexcept { return ir_atom_live(program, id) ? ir_buf_from_idx(static_cast<U32>(irstore(program)->atom_payload[ir_atom_idx(id)])) : IrBufId{}; }
Void ir_set_atom_op(Program* program, IrAtomId id, U8 op) noexcept { if (ir_atom_live(program, id)) irstore(program)->atom_op[ir_atom_idx(id)] = op; }
Void ir_set_atom_kind(Program* program, IrAtomId id, U8 kind) noexcept { if (ir_atom_live(program, id)) irstore(program)->atom_kind[ir_atom_idx(id)] = kind; }
Void ir_set_atom_payload(Program* program, IrAtomId id, I64 payload) noexcept { if (ir_atom_live(program, id)) irstore(program)->atom_payload[ir_atom_idx(id)] = payload; }
Void ir_set_atom_name(Program* program, IrAtomId id, SymId name) noexcept { if (ir_atom_live(program, id)) irstore(program)->atom_name[ir_atom_idx(id)] = name; }
Void ir_set_atom_slot(Program* program, IrAtomId id, IrSlotId slot) noexcept { if (ir_atom_live(program, id)) irstore(program)->atom_payload[ir_atom_idx(id)] = static_cast<I64>(ir_slot_idx(slot)); }
Void ir_set_atom_buf(Program* program, IrAtomId id, IrBufId buf) noexcept { if (ir_atom_live(program, id)) irstore(program)->atom_payload[ir_atom_idx(id)] = static_cast<I64>(ir_buf_idx(buf)); }
U8 ir_stmt_op(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? irstore(program)->stmt_op[ir_stmt_idx(id)] : 0; }
SymId ir_stmt_dst(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? irstore(program)->stmt_dst[ir_stmt_idx(id)] : SymId{}; }
IrSlotId ir_stmt_slot(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? ir_slot_from_idx(irstore(program)->stmt_slot[ir_stmt_idx(id)]) : IrSlotId{}; }
IrAtomId ir_stmt_a_atom(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? ir_atom_from_idx(irstore(program)->stmt_a[ir_stmt_idx(id)]) : IrAtomId{}; }
IrAtomId ir_stmt_b_atom(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? ir_atom_from_idx(irstore(program)->stmt_b[ir_stmt_idx(id)]) : IrAtomId{}; }
IrAtomId ir_stmt_c_atom(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? ir_atom_from_idx(irstore(program)->stmt_c[ir_stmt_idx(id)]) : IrAtomId{}; }
IrStmtId ir_stmt_b_stmt(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? ir_stmt_from_idx(irstore(program)->stmt_b[ir_stmt_idx(id)]) : IrStmtId{}; }
IrStmtId ir_stmt_c_stmt(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? ir_stmt_from_idx(irstore(program)->stmt_c[ir_stmt_idx(id)]) : IrStmtId{}; }
IrRoutineId ir_stmt_c_routine(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? ir_routine_from_idx(irstore(program)->stmt_c[ir_stmt_idx(id)]) : IrRoutineId{}; }
IrSpriteId ir_stmt_c_sprite(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? ir_sprite_from_idx(irstore(program)->stmt_c[ir_stmt_idx(id)]) : IrSpriteId{}; }
IrClassId ir_stmt_c_class(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? ir_class_from_idx(irstore(program)->stmt_c[ir_stmt_idx(id)]) : IrClassId{}; }
IrBufId ir_stmt_c_buf(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? ir_buf_from_idx(irstore(program)->stmt_c[ir_stmt_idx(id)]) : IrBufId{}; }
U32 ir_stmt_c_size(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? irstore(program)->stmt_c[ir_stmt_idx(id)] : 0; }
SymId ir_stmt_sym(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? irstore(program)->stmt_sym[ir_stmt_idx(id)] : SymId{}; }
IrStmtId ir_stmt_next(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? ir_stmt_from_idx(irstore(program)->stmt_next[ir_stmt_idx(id)]) : IrStmtId{}; }
IrArgId ir_stmt_arg_begin(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? ir_arg_from_idx(irstore(program)->stmt_arg_begin[ir_stmt_idx(id)]) : IrArgId{}; }
U32 ir_stmt_arg_count(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? irstore(program)->stmt_arg_count[ir_stmt_idx(id)] : 0; }
U8 ir_stmt_type(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? irstore(program)->stmt_type[ir_stmt_idx(id)] : 0; }
U8 ir_stmt_bt(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? irstore(program)->stmt_bt[ir_stmt_idx(id)] : 0; }
U32 ir_stmt_flags(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? irstore(program)->stmt_flags[ir_stmt_idx(id)] : 0; }
Void ir_set_stmt_op(Program* program, IrStmtId id, U8 op) noexcept { if (ir_stmt_live(program, id)) irstore(program)->stmt_op[ir_stmt_idx(id)] = op; }
Void ir_set_stmt_dst(Program* program, IrStmtId id, SymId dst) noexcept { if (ir_stmt_live(program, id)) irstore(program)->stmt_dst[ir_stmt_idx(id)] = dst; }
Void ir_set_stmt_slot(Program* program, IrStmtId id, IrSlotId slot) noexcept { if (ir_stmt_live(program, id)) irstore(program)->stmt_slot[ir_stmt_idx(id)] = ir_slot_idx(slot); }
Void ir_set_stmt_a_atom(Program* program, IrStmtId id, IrAtomId atom) noexcept { if (ir_stmt_live(program, id)) irstore(program)->stmt_a[ir_stmt_idx(id)] = ir_atom_idx(atom); }
Void ir_set_stmt_b_atom(Program* program, IrStmtId id, IrAtomId atom) noexcept { if (ir_stmt_live(program, id)) irstore(program)->stmt_b[ir_stmt_idx(id)] = ir_atom_idx(atom); }
Void ir_set_stmt_c_atom(Program* program, IrStmtId id, IrAtomId atom) noexcept { if (ir_stmt_live(program, id)) irstore(program)->stmt_c[ir_stmt_idx(id)] = ir_atom_idx(atom); }
Void ir_set_stmt_b_stmt(Program* program, IrStmtId id, IrStmtId next) noexcept { if (ir_stmt_live(program, id)) irstore(program)->stmt_b[ir_stmt_idx(id)] = ir_stmt_idx(next); }
Void ir_set_stmt_c_stmt(Program* program, IrStmtId id, IrStmtId next) noexcept { if (ir_stmt_live(program, id)) irstore(program)->stmt_c[ir_stmt_idx(id)] = ir_stmt_idx(next); }
Void ir_set_stmt_c_routine(Program* program, IrStmtId id, IrRoutineId routine) noexcept { if (ir_stmt_live(program, id)) irstore(program)->stmt_c[ir_stmt_idx(id)] = ir_routine_idx(routine); }
Void ir_set_stmt_c_sprite(Program* program, IrStmtId id, IrSpriteId sprite) noexcept { if (ir_stmt_live(program, id)) irstore(program)->stmt_c[ir_stmt_idx(id)] = ir_sprite_idx(sprite); }
Void ir_set_stmt_c_class(Program* program, IrStmtId id, IrClassId cls) noexcept { if (ir_stmt_live(program, id)) irstore(program)->stmt_c[ir_stmt_idx(id)] = ir_class_idx(cls); }
Void ir_set_stmt_c_buf(Program* program, IrStmtId id, IrBufId buf) noexcept { if (ir_stmt_live(program, id)) irstore(program)->stmt_c[ir_stmt_idx(id)] = ir_buf_idx(buf); }
Void ir_set_stmt_c_size(Program* program, IrStmtId id, U32 size) noexcept { if (ir_stmt_live(program, id)) irstore(program)->stmt_c[ir_stmt_idx(id)] = size; }
Void ir_set_stmt_sym(Program* program, IrStmtId id, SymId name) noexcept { if (ir_stmt_live(program, id)) irstore(program)->stmt_sym[ir_stmt_idx(id)] = name; }
Void ir_set_stmt_next(Program* program, IrStmtId id, IrStmtId next) noexcept { if (ir_stmt_live(program, id)) irstore(program)->stmt_next[ir_stmt_idx(id)] = ir_stmt_idx(next); }
Void ir_set_stmt_arg_begin(Program* program, IrStmtId id, IrArgId begin) noexcept { if (ir_stmt_live(program, id)) irstore(program)->stmt_arg_begin[ir_stmt_idx(id)] = ir_arg_idx(begin); }
Void ir_set_stmt_arg_count(Program* program, IrStmtId id, U32 count) noexcept { if (ir_stmt_live(program, id)) irstore(program)->stmt_arg_count[ir_stmt_idx(id)] = count; }
Void ir_set_stmt_type(Program* program, IrStmtId id, U8 type) noexcept { if (ir_stmt_live(program, id)) irstore(program)->stmt_type[ir_stmt_idx(id)] = type; }
Void ir_set_stmt_bt(Program* program, IrStmtId id, U8 bt) noexcept { if (ir_stmt_live(program, id)) irstore(program)->stmt_bt[ir_stmt_idx(id)] = bt; }
Void ir_set_stmt_flags(Program* program, IrStmtId id, U32 flags) noexcept { if (ir_stmt_live(program, id)) irstore(program)->stmt_flags[ir_stmt_idx(id)] = flags; }
Void ir_or_stmt_flags(Program* program, IrStmtId id, U32 flags) noexcept { if (ir_stmt_live(program, id)) irstore(program)->stmt_flags[ir_stmt_idx(id)] |= flags; }
IrStmtId ir_arg_pred(const Program* program, IrArgId id) noexcept { return ir_arg_live(program, id) ? ir_stmt_from_idx(irstore(program)->arg_pred[ir_arg_idx(id)]) : IrStmtId{}; }
SymId ir_arg_pred_name(const Program* program, IrArgId id) noexcept { return ir_arg_live(program, id) ? irstore(program)->arg_pred_name[ir_arg_idx(id)] : SymId{}; }
IrAtomId ir_arg_atom(const Program* program, IrArgId id) noexcept { return ir_arg_live(program, id) ? ir_atom_from_idx(irstore(program)->arg_atom[ir_arg_idx(id)]) : IrAtomId{}; }
Void ir_set_arg_pred(Program* program, IrArgId id, IrStmtId pred) noexcept { if (ir_arg_live(program, id)) irstore(program)->arg_pred[ir_arg_idx(id)] = ir_stmt_idx(pred); }
Void ir_set_arg_atom(Program* program, IrArgId id, IrAtomId atom) noexcept { if (ir_arg_live(program, id)) irstore(program)->arg_atom[ir_arg_idx(id)] = ir_atom_idx(atom); }
Void ir_set_arg_pred_name(Program* program, IrArgId id, SymId name) noexcept { if (ir_arg_live(program, id)) irstore(program)->arg_pred_name[ir_arg_idx(id)] = name; }
SymId ir_routine_name(const Program* program, IrRoutineId id) noexcept { return ir_routine_live(program, id) ? irstore(program)->routine_name[ir_routine_idx(id)] : SymId{}; }
IrParamId ir_routine_param_begin(const Program* program, IrRoutineId id) noexcept { return ir_routine_live(program, id) ? ir_param_from_idx(irstore(program)->routine_param_begin[ir_routine_idx(id)]) : IrParamId{}; }
U32 ir_routine_param_count(const Program* program, IrRoutineId id) noexcept { return ir_routine_live(program, id) ? irstore(program)->routine_param_count[ir_routine_idx(id)] : 0; }
IrStmtId ir_routine_entry(const Program* program, IrRoutineId id) noexcept { return ir_routine_live(program, id) ? ir_stmt_from_idx(irstore(program)->routine_entry[ir_routine_idx(id)]) : IrStmtId{}; }
U8 ir_routine_result(const Program* program, IrRoutineId id) noexcept { return ir_routine_live(program, id) ? irstore(program)->routine_result[ir_routine_idx(id)] : 0; }
Void ir_set_routine_entry(Program* program, IrRoutineId id, IrStmtId entry) noexcept { if (ir_routine_live(program, id)) irstore(program)->routine_entry[ir_routine_idx(id)] = ir_stmt_idx(entry); }
Void ir_set_routine_result(Program* program, IrRoutineId id, U8 result) noexcept { if (ir_routine_live(program, id)) irstore(program)->routine_result[ir_routine_idx(id)] = result; }
Void ir_set_routine_param_begin(Program* program, IrRoutineId id, IrParamId begin) noexcept { if (ir_routine_live(program, id)) irstore(program)->routine_param_begin[ir_routine_idx(id)] = ir_param_idx(begin); }
Void ir_set_routine_param_count(Program* program, IrRoutineId id, U32 count) noexcept { if (ir_routine_live(program, id)) irstore(program)->routine_param_count[ir_routine_idx(id)] = count; }
SymId ir_sprite_name(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? irstore(program)->sprite_name[ir_sprite_idx(id)] : SymId{}; }
IrParamId ir_sprite_param_begin(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? ir_param_from_idx(irstore(program)->sprite_param_begin[ir_sprite_idx(id)]) : IrParamId{}; }
U32 ir_sprite_param_count(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? irstore(program)->sprite_param_count[ir_sprite_idx(id)] : 0; }
IrSlotId ir_sprite_slot_begin(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? ir_slot_from_idx(irstore(program)->sprite_slot_begin[ir_sprite_idx(id)]) : IrSlotId{}; }
U32 ir_sprite_slot_count(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? irstore(program)->sprite_slot_count[ir_sprite_idx(id)] : 0; }
IrStmtId ir_sprite_entry(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? ir_stmt_from_idx(irstore(program)->sprite_entry[ir_sprite_idx(id)]) : IrStmtId{}; }
IrSpriteId ir_sprite_origin(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? ir_sprite_from_idx(irstore(program)->sprite_origin[ir_sprite_idx(id)]) : IrSpriteId{}; }
IrClassId ir_sprite_class(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? ir_class_from_idx(irstore(program)->sprite_class[ir_sprite_idx(id)]) : IrClassId{}; }
IrSpriteId ir_main_sprite(const Program* program) noexcept { return program == nullptr ? IrSpriteId{} : ir_sprite_from_idx(irstore(program)->main_sprite); }
Void ir_set_sprite_entry(Program* program, IrSpriteId id, IrStmtId entry) noexcept { if (ir_sprite_live(program, id)) irstore(program)->sprite_entry[ir_sprite_idx(id)] = ir_stmt_idx(entry); }
Void ir_set_sprite_origin(Program* program, IrSpriteId id, IrSpriteId origin) noexcept { if (ir_sprite_live(program, id)) irstore(program)->sprite_origin[ir_sprite_idx(id)] = ir_sprite_idx(origin); }
Void ir_set_sprite_class(Program* program, IrSpriteId id, IrClassId cls) noexcept { if (ir_sprite_live(program, id)) irstore(program)->sprite_class[ir_sprite_idx(id)] = ir_class_idx(cls); }
Void ir_set_sprite_param_begin(Program* program, IrSpriteId id, IrParamId begin) noexcept { if (ir_sprite_live(program, id)) irstore(program)->sprite_param_begin[ir_sprite_idx(id)] = ir_param_idx(begin); }
Void ir_set_sprite_param_count(Program* program, IrSpriteId id, U32 count) noexcept { if (ir_sprite_live(program, id)) irstore(program)->sprite_param_count[ir_sprite_idx(id)] = count; }
Void ir_set_sprite_slot_begin(Program* program, IrSpriteId id, IrSlotId begin) noexcept { if (ir_sprite_live(program, id)) irstore(program)->sprite_slot_begin[ir_sprite_idx(id)] = ir_slot_idx(begin); }
Void ir_set_sprite_slot_count(Program* program, IrSpriteId id, U32 count) noexcept { if (ir_sprite_live(program, id)) irstore(program)->sprite_slot_count[ir_sprite_idx(id)] = count; }
Void ir_set_main_sprite(Program* program, IrSpriteId id) noexcept { if (program != nullptr) irstore(program)->main_sprite = ir_sprite_idx(id); }
SymId ir_class_name(const Program* program, IrClassId id) noexcept { return ir_class_live(program, id) ? irstore(program)->class_name[ir_class_idx(id)] : SymId{}; }
U32 ir_class_slot_count(const Program* program, IrClassId id) noexcept { return ir_class_live(program, id) ? irstore(program)->class_slot_count[ir_class_idx(id)] : 0; }
SymId ir_buf_name(const Program* program, IrBufId id) noexcept { return ir_buf_live(program, id) ? irstore(program)->buf_name[ir_buf_idx(id)] : SymId{}; }
U8 ir_buf_bt(const Program* program, IrBufId id) noexcept { return ir_buf_live(program, id) ? irstore(program)->buf_bt[ir_buf_idx(id)] : 0; }
U8 ir_buf_kind(const Program* program, IrBufId id) noexcept { return ir_buf_live(program, id) ? irstore(program)->buf_kind[ir_buf_idx(id)] : 0; }
U32 ir_buf_size(const Program* program, IrBufId id) noexcept { return ir_buf_live(program, id) ? irstore(program)->buf_size[ir_buf_idx(id)] : 0; }
Void ir_set_buf_bt(Program* program, IrBufId id, U8 bt) noexcept { if (ir_buf_live(program, id)) irstore(program)->buf_bt[ir_buf_idx(id)] = bt; }
Void ir_set_buf_kind(Program* program, IrBufId id, U8 kind) noexcept { if (ir_buf_live(program, id)) irstore(program)->buf_kind[ir_buf_idx(id)] = kind; }
Void ir_set_buf_size(Program* program, IrBufId id, U32 size) noexcept { if (ir_buf_live(program, id)) irstore(program)->buf_size[ir_buf_idx(id)] = size; }
Void ir_set_class_slot_count(Program* program, IrClassId id, U32 count) noexcept { if (ir_class_live(program, id)) irstore(program)->class_slot_count[ir_class_idx(id)] = count; }
Void ir_set_slot_sprite(Program* program, IrSlotId id, IrSpriteId sprite) noexcept { if (ir_slot_live(program, id)) irstore(program)->slot_sprite[ir_slot_idx(id)] = ir_sprite_idx(sprite); }
Void ir_set_slot_owner_name(Program* program, IrSlotId id, SymId name) noexcept { if (ir_slot_live(program, id)) irstore(program)->slot_owner_name[ir_slot_idx(id)] = name; }
Void ir_set_slot_class(Program* program, IrSlotId id, IrClassId cls) noexcept { if (ir_slot_live(program, id)) irstore(program)->slot_class[ir_slot_idx(id)] = ir_class_idx(cls); }
Void ir_set_slot_offset(Program* program, IrSlotId id, U32 offset) noexcept { if (ir_slot_live(program, id)) irstore(program)->slot_offset[ir_slot_idx(id)] = offset; }
SymId ir_param_name(const Program* program, IrParamId id) noexcept { return ir_param_live(program, id) ? irstore(program)->param_name[ir_param_idx(id)] : SymId{}; }
U8 ir_param_type(const Program* program, IrParamId id) noexcept { return ir_param_live(program, id) ? irstore(program)->param_type[ir_param_idx(id)] : 0; }
IrClassId ir_param_class(const Program* program, IrParamId id) noexcept { return ir_param_live(program, id) ? ir_class_from_idx(irstore(program)->param_class[ir_param_idx(id)]) : IrClassId{}; }
U8 ir_param_bt(const Program* program, IrParamId id) noexcept { return ir_param_live(program, id) ? irstore(program)->param_bt[ir_param_idx(id)] : 0; }
Void ir_set_param_type(Program* program, IrParamId id, U8 type) noexcept { if (ir_param_live(program, id)) irstore(program)->param_type[ir_param_idx(id)] = type; }
Void ir_set_param_class(Program* program, IrParamId id, IrClassId cls) noexcept { if (ir_param_live(program, id)) irstore(program)->param_class[ir_param_idx(id)] = ir_class_idx(cls); }
Void ir_set_param_bt(Program* program, IrParamId id, U8 bt) noexcept { if (ir_param_live(program, id)) irstore(program)->param_bt[ir_param_idx(id)] = bt; }
IrSpriteId ir_slot_sprite(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? ir_sprite_from_idx(irstore(program)->slot_sprite[ir_slot_idx(id)]) : IrSpriteId{}; }
SymId ir_slot_owner_name(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? irstore(program)->slot_owner_name[ir_slot_idx(id)] : SymId{}; }
SymId ir_slot_name(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? irstore(program)->slot_name[ir_slot_idx(id)] : SymId{}; }
IrClassId ir_slot_class(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? ir_class_from_idx(irstore(program)->slot_class[ir_slot_idx(id)]) : IrClassId{}; }
U32 ir_slot_offset(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? irstore(program)->slot_offset[ir_slot_idx(id)] : 0; }
U8 ir_slot_type(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? irstore(program)->slot_type[ir_slot_idx(id)] : 0; }
U8 ir_slot_bt(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? irstore(program)->slot_bt[ir_slot_idx(id)] : 0; }
I64 ir_slot_init_data(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? irstore(program)->slot_init_data[ir_slot_idx(id)] : 0; }
U8 ir_slot_init_kind(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? irstore(program)->slot_init_kind[ir_slot_idx(id)] : 0; }
Void ir_set_slot_type(Program* program, IrSlotId id, U8 type) noexcept { if (ir_slot_live(program, id)) irstore(program)->slot_type[ir_slot_idx(id)] = type; }
Void ir_set_slot_bt(Program* program, IrSlotId id, U8 bt) noexcept { if (ir_slot_live(program, id)) irstore(program)->slot_bt[ir_slot_idx(id)] = bt; }
Void ir_set_slot_init_data(Program* program, IrSlotId id, I64 data) noexcept { if (ir_slot_live(program, id)) irstore(program)->slot_init_data[ir_slot_idx(id)] = data; }
Void ir_set_slot_init_kind(Program* program, IrSlotId id, U8 kind) noexcept { if (ir_slot_live(program, id)) irstore(program)->slot_init_kind[ir_slot_idx(id)] = kind; }
IrArgId ir_arg_end(const Program* program) noexcept { return program == nullptr ? IrArgId{} : ir_arg_from_idx(irstore(program)->arg_count); }
IrParamId ir_param_end(const Program* program) noexcept { return program == nullptr ? IrParamId{} : ir_param_from_idx(irstore(program)->param_count); }
Void ir_stmt_mark(U8* seen, IrStmtId id) noexcept { if (seen != nullptr && !ir_stmt_none(id)) seen[ir_stmt_idx(id)] = 1; }
Bool ir_stmt_marked(const U8* seen, IrStmtId id) noexcept { return seen != nullptr && !ir_stmt_none(id) && seen[ir_stmt_idx(id)] != 0; }
Void ir_atom_mark(U8* seen, IrAtomId id) noexcept { if (seen != nullptr && !ir_atom_none(id)) seen[ir_atom_idx(id)] = 1; }
Bool ir_atom_marked(const U8* seen, IrAtomId id) noexcept { return seen != nullptr && !ir_atom_none(id) && seen[ir_atom_idx(id)] != 0; }

IrAtomId ir_atom_first(const Program* program) noexcept { return program != nullptr && irstore(program)->atom_count != 0 ? ir_atom_from_idx(0) : IrAtomId{}; }
IrStmtId ir_stmt_first(const Program* program) noexcept { return program != nullptr && irstore(program)->stmt_count != 0 ? ir_stmt_from_idx(0) : IrStmtId{}; }
IrRoutineId ir_routine_first(const Program* program) noexcept { return program != nullptr && irstore(program)->routine_count != 0 ? ir_routine_from_idx(0) : IrRoutineId{}; }
IrSpriteId ir_sprite_first(const Program* program) noexcept { return program != nullptr && irstore(program)->sprite_count != 0 ? ir_sprite_from_idx(0) : IrSpriteId{}; }
IrClassId ir_class_first(const Program* program) noexcept { return program != nullptr && irstore(program)->class_count != 0 ? ir_class_from_idx(0) : IrClassId{}; }
IrBufId ir_buf_first(const Program* program) noexcept { return program != nullptr && irstore(program)->buf_count != 0 ? ir_buf_from_idx(0) : IrBufId{}; }
IrParamId ir_param_first(const Program* program) noexcept { return program != nullptr && irstore(program)->param_count != 0 ? ir_param_from_idx(0) : IrParamId{}; }
IrSlotId ir_slot_first(const Program* program) noexcept { return program != nullptr && irstore(program)->slot_count != 0 ? ir_slot_from_idx(0) : IrSlotId{}; }
IrArgId ir_arg_first(const Program* program) noexcept { return program != nullptr && irstore(program)->arg_count != 0 ? ir_arg_from_idx(0) : IrArgId{}; }
IrAtomId ir_next_atom(const Program* program, IrAtomId id) noexcept { if (!ir_atom_live(program, id)) return IrAtomId{}; U32 n = ir_atom_idx(id) + 1u; return n < irstore(program)->atom_count ? ir_atom_from_idx(n) : IrAtomId{}; }
IrStmtId ir_next_stmt(const Program* program, IrStmtId id) noexcept { if (!ir_stmt_live(program, id)) return IrStmtId{}; U32 n = ir_stmt_idx(id) + 1u; return n < irstore(program)->stmt_count ? ir_stmt_from_idx(n) : IrStmtId{}; }
IrRoutineId ir_next_routine(const Program* program, IrRoutineId id) noexcept { if (!ir_routine_live(program, id)) return IrRoutineId{}; U32 n = ir_routine_idx(id) + 1u; return n < irstore(program)->routine_count ? ir_routine_from_idx(n) : IrRoutineId{}; }
IrSpriteId ir_next_sprite(const Program* program, IrSpriteId id) noexcept { if (!ir_sprite_live(program, id)) return IrSpriteId{}; U32 n = ir_sprite_idx(id) + 1u; return n < irstore(program)->sprite_count ? ir_sprite_from_idx(n) : IrSpriteId{}; }
IrClassId ir_next_class(const Program* program, IrClassId id) noexcept { if (!ir_class_live(program, id)) return IrClassId{}; U32 n = ir_class_idx(id) + 1u; return n < irstore(program)->class_count ? ir_class_from_idx(n) : IrClassId{}; }
IrBufId ir_next_buf(const Program* program, IrBufId id) noexcept { if (!ir_buf_live(program, id)) return IrBufId{}; U32 n = ir_buf_idx(id) + 1u; return n < irstore(program)->buf_count ? ir_buf_from_idx(n) : IrBufId{}; }
IrParamId ir_next_param(const Program* program, IrParamId id) noexcept { if (!ir_param_live(program, id)) return IrParamId{}; U32 n = ir_param_idx(id) + 1u; return n < irstore(program)->param_count ? ir_param_from_idx(n) : IrParamId{}; }
IrSlotId ir_next_slot(const Program* program, IrSlotId id) noexcept { if (!ir_slot_live(program, id)) return IrSlotId{}; U32 n = ir_slot_idx(id) + 1u; return n < irstore(program)->slot_count ? ir_slot_from_idx(n) : IrSlotId{}; }
IrArgId ir_next_arg(const Program* program, IrArgId id) noexcept { if (!ir_arg_live(program, id)) return IrArgId{}; U32 n = ir_arg_idx(id) + 1u; return n < irstore(program)->arg_count ? ir_arg_from_idx(n) : IrArgId{}; }
IrParamId ir_routine_param_first(const Program* program, IrRoutineId routine) noexcept { return ir_routine_param_count(program, routine) == 0 ? IrParamId{} : ir_routine_param_begin(program, routine); }
IrParamId ir_sprite_param_first(const Program* program, IrSpriteId sprite) noexcept { return ir_sprite_param_count(program, sprite) == 0 ? IrParamId{} : ir_sprite_param_begin(program, sprite); }
IrParamId ir_routine_param_next(const Program* program, IrRoutineId routine, IrParamId id) noexcept {
    IrParamId next = ir_next_param(program, id);
    if (ir_param_none(next)) return IrParamId{};
    IrParamId begin = ir_routine_param_begin(program, routine);
    U32 off = ir_param_idx(next) - ir_param_idx(begin);
    return off < ir_routine_param_count(program, routine) ? next : IrParamId{};
}
IrParamId ir_sprite_param_next(const Program* program, IrSpriteId sprite, IrParamId id) noexcept {
    IrParamId next = ir_next_param(program, id);
    if (ir_param_none(next)) return IrParamId{};
    IrParamId begin = ir_sprite_param_begin(program, sprite);
    U32 off = ir_param_idx(next) - ir_param_idx(begin);
    return off < ir_sprite_param_count(program, sprite) ? next : IrParamId{};
}
IrArgId ir_stmt_arg_first(const Program* program, IrStmtId stmt) noexcept { return ir_stmt_arg_count(program, stmt) == 0 ? IrArgId{} : ir_stmt_arg_begin(program, stmt); }
IrArgId ir_stmt_arg_next(const Program* program, IrStmtId stmt, IrArgId id) noexcept {
    IrArgId next = ir_next_arg(program, id);
    if (ir_arg_none(next)) return IrArgId{};
    IrArgId begin = ir_stmt_arg_begin(program, stmt);
    U32 off = ir_arg_idx(next) - ir_arg_idx(begin);
    return off < ir_stmt_arg_count(program, stmt) ? next : IrArgId{};
}
IrArgId ir_stmt_arg_second(const Program* program, IrStmtId stmt) noexcept { return ir_stmt_arg_next(program, stmt, ir_stmt_arg_first(program, stmt)); }
IrParamId ir_param_cursor(const Program* program) noexcept { return program == nullptr ? IrParamId{} : ir_param_from_idx(irstore(program)->param_count); }
IrSlotId ir_slot_cursor(const Program* program) noexcept { return program == nullptr ? IrSlotId{} : ir_slot_from_idx(irstore(program)->slot_count); }
IrArgId ir_arg_cursor(const Program* program) noexcept { return program == nullptr ? IrArgId{} : ir_arg_from_idx(irstore(program)->arg_count); }
U32 ir_stmt_count(const Program* program) noexcept { return program == nullptr ? 0 : irstore(program)->stmt_count; }
U32 ir_atom_count(const Program* program) noexcept { return program == nullptr ? 0 : irstore(program)->atom_count; }
U32 ir_slot_count(const Program* program) noexcept { return program == nullptr ? 0 : irstore(program)->slot_count; }
U32 ir_param_count(const Program* program) noexcept { return program == nullptr ? 0 : irstore(program)->param_count; }
U32 ir_sprite_count(const Program* program) noexcept { return program == nullptr ? 0 : irstore(program)->sprite_count; }
U32 ir_routine_count(const Program* program) noexcept { return program == nullptr ? 0 : irstore(program)->routine_count; }
U32 ir_class_count(const Program* program) noexcept { return program == nullptr ? 0 : irstore(program)->class_count; }
U32 ir_buf_count(const Program* program) noexcept { return program == nullptr ? 0 : irstore(program)->buf_count; }

static Void ir_store_at(Void* table, U32 bytes, U32 index, const Void* value) noexcept {
    if (table == nullptr || value == nullptr || index == id_none()) return;
    mem_copy(static_cast<U8*>(table) + static_cast<Size>(index) * bytes, value, bytes);
}
static Void ir_load_at(const Void* table, U32 bytes, U32 index, Void* value) noexcept {
    if (table == nullptr || value == nullptr || index == id_none()) return;
    mem_copy(value, static_cast<const U8*>(table) + static_cast<Size>(index) * bytes, bytes);
}
Void ir_stmt_store(Void* table, U32 bytes, IrStmtId id, const Void* value) noexcept { ir_store_at(table, bytes, ir_stmt_idx(id), value); }
Void ir_stmt_load(const Void* table, U32 bytes, IrStmtId id, Void* value) noexcept { ir_load_at(table, bytes, ir_stmt_idx(id), value); }
Void ir_atom_store(Void* table, U32 bytes, IrAtomId id, const Void* value) noexcept { ir_store_at(table, bytes, ir_atom_idx(id), value); }
Void ir_atom_load(const Void* table, U32 bytes, IrAtomId id, Void* value) noexcept { ir_load_at(table, bytes, ir_atom_idx(id), value); }
Void ir_slot_store(Void* table, U32 bytes, IrSlotId id, const Void* value) noexcept { ir_store_at(table, bytes, ir_slot_idx(id), value); }
Void ir_slot_load(const Void* table, U32 bytes, IrSlotId id, Void* value) noexcept { ir_load_at(table, bytes, ir_slot_idx(id), value); }
Void ir_sprite_store(Void* table, U32 bytes, IrSpriteId id, const Void* value) noexcept { ir_store_at(table, bytes, ir_sprite_idx(id), value); }
Void ir_sprite_load(const Void* table, U32 bytes, IrSpriteId id, Void* value) noexcept { ir_load_at(table, bytes, ir_sprite_idx(id), value); }
Void ir_routine_store(Void* table, U32 bytes, IrRoutineId id, const Void* value) noexcept { ir_store_at(table, bytes, ir_routine_idx(id), value); }
Void ir_routine_load(const Void* table, U32 bytes, IrRoutineId id, Void* value) noexcept { ir_load_at(table, bytes, ir_routine_idx(id), value); }
Void ir_param_store(Void* table, U32 bytes, IrParamId id, const Void* value) noexcept { ir_store_at(table, bytes, ir_param_idx(id), value); }
Void ir_param_load(const Void* table, U32 bytes, IrParamId id, Void* value) noexcept { ir_load_at(table, bytes, ir_param_idx(id), value); }
Void ir_buf_store(Void* table, U32 bytes, IrBufId id, const Void* value) noexcept { ir_store_at(table, bytes, ir_buf_idx(id), value); }
Void ir_buf_load(const Void* table, U32 bytes, IrBufId id, Void* value) noexcept { ir_load_at(table, bytes, ir_buf_idx(id), value); }
Void ir_class_store(Void* table, U32 bytes, IrClassId id, const Void* value) noexcept { ir_store_at(table, bytes, ir_class_idx(id), value); }
Void ir_class_load(const Void* table, U32 bytes, IrClassId id, Void* value) noexcept { ir_load_at(table, bytes, ir_class_idx(id), value); }
U32 ir_slot_key(IrSlotId id) noexcept { return ir_slot_none(id) ? id_none() : 0x40000000u + ir_slot_idx(id); }
I64 ir_class_word(IrClassId id) noexcept { return ir_class_none(id) ? static_cast<I64>(id_none()) : static_cast<I64>(ir_class_idx(id)); }
IrClassId ir_class_from_word(I64 word) noexcept { return word < 0 ? IrClassId{} : ir_class_from_idx(static_cast<U32>(word)); }
U8 ir_stmt_byte(const U8* table, IrStmtId id) noexcept { return table == nullptr || ir_stmt_none(id) ? 0 : table[ir_stmt_idx(id)]; }
Void ir_stmt_set_byte(U8* table, IrStmtId id, U8 value) noexcept { if (table != nullptr && !ir_stmt_none(id)) table[ir_stmt_idx(id)] = value; }
U8 ir_slot_byte(const U8* table, IrSlotId id) noexcept { return table == nullptr || ir_slot_none(id) ? 0 : table[ir_slot_idx(id)]; }
U8 ir_param_byte(const U8* table, IrParamId id) noexcept { return table == nullptr || ir_param_none(id) ? 0 : table[ir_param_idx(id)]; }
Void ir_slot_set_byte(U8* table, IrSlotId id, U8 value) noexcept { if (table != nullptr && !ir_slot_none(id)) table[ir_slot_idx(id)] = value; }
Void ir_param_set_byte(U8* table, IrParamId id, U8 value) noexcept { if (table != nullptr && !ir_param_none(id)) table[ir_param_idx(id)] = value; }
U8 ir_buf_byte(const U8* table, IrBufId id) noexcept { return table == nullptr || ir_buf_none(id) ? 0 : table[ir_buf_idx(id)]; }
Void ir_buf_set_byte(U8* table, IrBufId id, U8 value) noexcept { if (table != nullptr && !ir_buf_none(id)) table[ir_buf_idx(id)] = value; }
U8 ir_sprite_byte(const U8* table, IrSpriteId id) noexcept { return table == nullptr || ir_sprite_none(id) ? 0 : table[ir_sprite_idx(id)]; }
Void ir_sprite_set_byte(U8* table, IrSpriteId id, U8 value) noexcept { if (table != nullptr && !ir_sprite_none(id)) table[ir_sprite_idx(id)] = value; }
U8 ir_routine_byte(const U8* table, IrRoutineId id) noexcept { return table == nullptr || ir_routine_none(id) ? 0 : table[ir_routine_idx(id)]; }
Void ir_routine_set_byte(U8* table, IrRoutineId id, U8 value) noexcept { if (table != nullptr && !ir_routine_none(id)) table[ir_routine_idx(id)] = value; }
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
    U32 off = ir_slot_idx(next) - ir_slot_idx(begin);
    return off < ir_sprite_slot_count(program, sprite) ? next : IrSlotId{};
}
Status ir_stmt_bits_init(IdBitSet* set, const Program* program) noexcept { return id_bitset_init(set, program == nullptr ? nullptr : irstore(program)->arena, program == nullptr ? 0 : irstore(program)->stmt_count); }
Status ir_atom_bits_init(IdBitSet* set, const Program* program) noexcept { return id_bitset_init(set, program == nullptr ? nullptr : irstore(program)->arena, program == nullptr ? 0 : irstore(program)->atom_count); }
Status ir_slot_bits_init(IdBitSet* set, const Program* program) noexcept { return id_bitset_init(set, program == nullptr ? nullptr : irstore(program)->arena, program == nullptr ? 0 : irstore(program)->slot_count); }
Status ir_param_bits_init(IdBitSet* set, const Program* program) noexcept { return id_bitset_init(set, program == nullptr ? nullptr : irstore(program)->arena, program == nullptr ? 0 : irstore(program)->param_count); }
Status ir_buf_bits_init(IdBitSet* set, const Program* program) noexcept { return id_bitset_init(set, program == nullptr ? nullptr : irstore(program)->arena, program == nullptr ? 0 : irstore(program)->buf_count); }
Status ir_sprite_bits_init(IdBitSet* set, const Program* program) noexcept { return id_bitset_init(set, program == nullptr ? nullptr : irstore(program)->arena, program == nullptr ? 0 : irstore(program)->sprite_count); }
Status ir_routine_bits_init(IdBitSet* set, const Program* program) noexcept { return id_bitset_init(set, program == nullptr ? nullptr : irstore(program)->arena, program == nullptr ? 0 : irstore(program)->routine_count); }
Void ir_stmt_bits_mark(IdBitSet* set, IrStmtId id) noexcept { id_bitset_mark_raw(set, ir_stmt_idx(id)); }
Bool ir_stmt_bits_marked(const IdBitSet* set, IrStmtId id) noexcept { return id_bitset_marked_raw(set, ir_stmt_idx(id)); }
Void ir_atom_bits_mark(IdBitSet* set, IrAtomId id) noexcept { id_bitset_mark_raw(set, ir_atom_idx(id)); }
Bool ir_atom_bits_marked(const IdBitSet* set, IrAtomId id) noexcept { return id_bitset_marked_raw(set, ir_atom_idx(id)); }
Void ir_slot_bits_mark(IdBitSet* set, IrSlotId id) noexcept { id_bitset_mark_raw(set, ir_slot_idx(id)); }
Bool ir_slot_bits_marked(const IdBitSet* set, IrSlotId id) noexcept { return id_bitset_marked_raw(set, ir_slot_idx(id)); }
Void ir_param_bits_mark(IdBitSet* set, IrParamId id) noexcept { id_bitset_mark_raw(set, ir_param_idx(id)); }
Bool ir_param_bits_marked(const IdBitSet* set, IrParamId id) noexcept { return id_bitset_marked_raw(set, ir_param_idx(id)); }
Void ir_buf_bits_mark(IdBitSet* set, IrBufId id) noexcept { id_bitset_mark_raw(set, ir_buf_idx(id)); }
Bool ir_buf_bits_marked(const IdBitSet* set, IrBufId id) noexcept { return id_bitset_marked_raw(set, ir_buf_idx(id)); }
Void ir_sprite_bits_mark(IdBitSet* set, IrSpriteId id) noexcept { id_bitset_mark_raw(set, ir_sprite_idx(id)); }
Bool ir_sprite_bits_marked(const IdBitSet* set, IrSpriteId id) noexcept { return id_bitset_marked_raw(set, ir_sprite_idx(id)); }
Void ir_routine_bits_mark(IdBitSet* set, IrRoutineId id) noexcept { id_bitset_mark_raw(set, ir_routine_idx(id)); }
Bool ir_routine_bits_marked(const IdBitSet* set, IrRoutineId id) noexcept { return id_bitset_marked_raw(set, ir_routine_idx(id)); }
Status ir_stmt_map_init(IdMap* map, const Program* program, U32 elem_size) noexcept { return id_map_init(map, program == nullptr ? nullptr : irstore(program)->arena, elem_size, program == nullptr ? 0 : irstore(program)->stmt_count); }
Status ir_atom_map_init(IdMap* map, const Program* program, U32 elem_size) noexcept { return id_map_init(map, program == nullptr ? nullptr : irstore(program)->arena, elem_size, program == nullptr ? 0 : irstore(program)->atom_count); }
Status ir_slot_map_init(IdMap* map, const Program* program, U32 elem_size) noexcept { return id_map_init(map, program == nullptr ? nullptr : irstore(program)->arena, elem_size, program == nullptr ? 0 : irstore(program)->slot_count); }
Status ir_param_map_init(IdMap* map, const Program* program, U32 elem_size) noexcept { return id_map_init(map, program == nullptr ? nullptr : irstore(program)->arena, elem_size, program == nullptr ? 0 : irstore(program)->param_count); }
Status ir_buf_map_init(IdMap* map, const Program* program, U32 elem_size) noexcept { return id_map_init(map, program == nullptr ? nullptr : irstore(program)->arena, elem_size, program == nullptr ? 0 : irstore(program)->buf_count); }
Status ir_sprite_map_init(IdMap* map, const Program* program, U32 elem_size) noexcept { return id_map_init(map, program == nullptr ? nullptr : irstore(program)->arena, elem_size, program == nullptr ? 0 : irstore(program)->sprite_count); }
Status ir_routine_map_init(IdMap* map, const Program* program, U32 elem_size) noexcept { return id_map_init(map, program == nullptr ? nullptr : irstore(program)->arena, elem_size, program == nullptr ? 0 : irstore(program)->routine_count); }
Void ir_stmt_map_set(IdMap* map, IrStmtId id, const Void* value) noexcept { id_map_set_raw(map, ir_stmt_idx(id), value); }
Void ir_stmt_map_get(const IdMap* map, IrStmtId id, Void* value) noexcept { id_map_get_raw(map, ir_stmt_idx(id), value); }
Void ir_atom_map_set(IdMap* map, IrAtomId id, const Void* value) noexcept { id_map_set_raw(map, ir_atom_idx(id), value); }
Void ir_atom_map_get(const IdMap* map, IrAtomId id, Void* value) noexcept { id_map_get_raw(map, ir_atom_idx(id), value); }
Void ir_slot_map_set(IdMap* map, IrSlotId id, const Void* value) noexcept { id_map_set_raw(map, ir_slot_idx(id), value); }
Void ir_slot_map_get(const IdMap* map, IrSlotId id, Void* value) noexcept { id_map_get_raw(map, ir_slot_idx(id), value); }
Void ir_param_map_set(IdMap* map, IrParamId id, const Void* value) noexcept { id_map_set_raw(map, ir_param_idx(id), value); }
Void ir_param_map_get(const IdMap* map, IrParamId id, Void* value) noexcept { id_map_get_raw(map, ir_param_idx(id), value); }
Void ir_buf_map_set(IdMap* map, IrBufId id, const Void* value) noexcept { id_map_set_raw(map, ir_buf_idx(id), value); }
Void ir_buf_map_get(const IdMap* map, IrBufId id, Void* value) noexcept { id_map_get_raw(map, ir_buf_idx(id), value); }
Void ir_sprite_map_set(IdMap* map, IrSpriteId id, const Void* value) noexcept { id_map_set_raw(map, ir_sprite_idx(id), value); }
Void ir_sprite_map_get(const IdMap* map, IrSpriteId id, Void* value) noexcept { id_map_get_raw(map, ir_sprite_idx(id), value); }
Void ir_routine_map_set(IdMap* map, IrRoutineId id, const Void* value) noexcept { id_map_set_raw(map, ir_routine_idx(id), value); }
Void ir_routine_map_get(const IdMap* map, IrRoutineId id, Void* value) noexcept { id_map_get_raw(map, ir_routine_idx(id), value); }
Status program_truncate(Program* program, U32 stmt_count, U32 arg_count, U32 atom_count) noexcept {
    if (program == nullptr) return Status::BadArg;
    if (stmt_count > irstore(program)->stmt_count || arg_count > irstore(program)->arg_count || atom_count > irstore(program)->atom_count) return Status::BadArg;
    irstore(program)->stmt_count = stmt_count;
    irstore(program)->arg_count = arg_count;
    irstore(program)->atom_count = atom_count;
    return Status::Ok;
}
Void program_mark_slots_indexed(Program* program) noexcept { if (program != nullptr) irstore(program)->slots_indexed = 1; }
Bool program_slots_indexed(const Program* program) noexcept { return program != nullptr && irstore(program)->slots_indexed != 0; }
SymTab* program_syms(const Program* program) noexcept { return program == nullptr ? nullptr : irstore(program)->syms; }
Arena* program_arena(const Program* program) noexcept { return program == nullptr ? nullptr : irstore(program)->arena; }
U8* program_stmt_bt_col(Program* program) noexcept { return program == nullptr ? nullptr : irstore(program)->stmt_bt; }

} // namespace pe
