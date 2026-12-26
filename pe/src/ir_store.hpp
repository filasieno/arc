#pragma once
#include "pe/ir.hpp"

namespace pe {

U32 ir_atom_idx(IrAtomId id) noexcept;
U32 ir_stmt_idx(IrStmtId id) noexcept;
U32 ir_routine_idx(IrRoutineId id) noexcept;
U32 ir_sprite_idx(IrSpriteId id) noexcept;
U32 ir_class_idx(IrClassId id) noexcept;
U32 ir_buf_idx(IrBufId id) noexcept;
U32 ir_param_idx(IrParamId id) noexcept;
U32 ir_slot_idx(IrSlotId id) noexcept;
U32 ir_arg_idx(IrArgId id) noexcept;
IrAtomId ir_atom_from_idx(U32 idx) noexcept;
IrStmtId ir_stmt_from_idx(U32 idx) noexcept;
IrRoutineId ir_routine_from_idx(U32 idx) noexcept;
IrSpriteId ir_sprite_from_idx(U32 idx) noexcept;
IrClassId ir_class_from_idx(U32 idx) noexcept;
IrBufId ir_buf_from_idx(U32 idx) noexcept;
IrParamId ir_param_from_idx(U32 idx) noexcept;
IrSlotId ir_slot_from_idx(U32 idx) noexcept;
IrArgId ir_arg_from_idx(U32 idx) noexcept;

inline U32 ir_atom_idx(IrAtomId id) noexcept { return id.idx; }
inline U32 ir_stmt_idx(IrStmtId id) noexcept { return id.idx; }
inline U32 ir_routine_idx(IrRoutineId id) noexcept { return id.idx; }
inline U32 ir_sprite_idx(IrSpriteId id) noexcept { return id.idx; }
inline U32 ir_class_idx(IrClassId id) noexcept { return id.idx; }
inline U32 ir_buf_idx(IrBufId id) noexcept { return id.idx; }
inline U32 ir_param_idx(IrParamId id) noexcept { return id.idx; }
inline U32 ir_slot_idx(IrSlotId id) noexcept { return id.idx; }
inline U32 ir_arg_idx(IrArgId id) noexcept { return id.idx; }
inline IrAtomId ir_atom_from_idx(U32 idx) noexcept { return IrAtomId(idx); }
inline IrStmtId ir_stmt_from_idx(U32 idx) noexcept { return IrStmtId(idx); }
inline IrRoutineId ir_routine_from_idx(U32 idx) noexcept { return IrRoutineId(idx); }
inline IrSpriteId ir_sprite_from_idx(U32 idx) noexcept { return IrSpriteId(idx); }
inline IrClassId ir_class_from_idx(U32 idx) noexcept { return IrClassId(idx); }
inline IrBufId ir_buf_from_idx(U32 idx) noexcept { return IrBufId(idx); }
inline IrParamId ir_param_from_idx(U32 idx) noexcept { return IrParamId(idx); }
inline IrSlotId ir_slot_from_idx(U32 idx) noexcept { return IrSlotId(idx); }
inline IrArgId ir_arg_from_idx(U32 idx) noexcept { return IrArgId(idx); }

} // namespace pe
