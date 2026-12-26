#pragma once
#include "pe/ir.hpp"

namespace pe {

struct ProgramLayout {
    Arena* arena;
    SymTab* syms;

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
    U32* sprite_origin;
    U32* sprite_class;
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
    U32* stmt_flags;

    U32 atom_count;
    U32 atom_cap;
    U8* atom_op;
    U8* atom_kind;
    I64* atom_payload;
    SymId* atom_name;
    SymId* atom_frame;

    U32 arg_count;
    U32 arg_cap;
    U32* arg_atom;
    U32* arg_pred;
    SymId* arg_pred_name;
};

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

inline ProgramLayout* irstore(Program* program) noexcept { return reinterpret_cast<ProgramLayout*>(program); }
inline const ProgramLayout* irstore(const Program* program) noexcept { return reinterpret_cast<const ProgramLayout*>(program); }

} // namespace pe
