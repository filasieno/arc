#pragma once

#include "pe/mem.hpp"
#include "pe/sym.hpp"
#include "pe/types.hpp"

namespace pe {

enum class StmtOp : U8 {
    Let = 0,
    Add = 1,
    Sub = 2,
    Mul = 3,
    Eq = 4,
    Lt = 5,
    Store = 6,
    If = 7,
    Call = 8,
    Tail = 9,
    Return = 10,
    Halt = 11,
    Frame = 12,
    TailFrame = 13,
    Alloc = 14,
    Label = 15,
    Jmp = 16,
    Br = 17,
    Phi = 18,
    Load = 19,
    AddrStore = 20,
    Div = 21,
    Mod = 22,
    Ne = 23,
    Gt = 24,
    Le = 25,
    Ge = 26,
    Shl = 27,
    Shr = 28,
    BitAnd = 29,
    BitXor = 30,
    BitOr = 31,
    LogAnd = 32,
    LogOr = 33,
    Neg = 34,
    Not = 35,
    BitNot = 36,
    Pos = 37,
    Select = 38,
    Cast = 39,
    Sizeof = 40,
    Comma = 41,
    BufAlloc = 42,
    BufFree = 43,
    BufRealloc = 44,
    Count = 45,
};

inline Bool stmt_is_bin(U8 op) noexcept {
    return op == static_cast<U8>(StmtOp::Add) || op == static_cast<U8>(StmtOp::Sub) || op == static_cast<U8>(StmtOp::Mul) || op == static_cast<U8>(StmtOp::Div) || op == static_cast<U8>(StmtOp::Mod) || op == static_cast<U8>(StmtOp::Eq) || op == static_cast<U8>(StmtOp::Ne) || op == static_cast<U8>(StmtOp::Lt) || op == static_cast<U8>(StmtOp::Gt) || op == static_cast<U8>(StmtOp::Le) || op == static_cast<U8>(StmtOp::Ge) || op == static_cast<U8>(StmtOp::Shl) || op == static_cast<U8>(StmtOp::Shr) || op == static_cast<U8>(StmtOp::BitAnd) || op == static_cast<U8>(StmtOp::BitXor) || op == static_cast<U8>(StmtOp::BitOr) || op == static_cast<U8>(StmtOp::LogAnd) || op == static_cast<U8>(StmtOp::LogOr);
}

inline Bool stmt_is_unary(U8 op) noexcept {
    return op == static_cast<U8>(StmtOp::Neg) || op == static_cast<U8>(StmtOp::Not) || op == static_cast<U8>(StmtOp::BitNot) || op == static_cast<U8>(StmtOp::Pos);
}

inline Bool stmt_is_cmp(U8 op) noexcept {
    return op == static_cast<U8>(StmtOp::Eq) || op == static_cast<U8>(StmtOp::Ne) || op == static_cast<U8>(StmtOp::Lt) || op == static_cast<U8>(StmtOp::Gt) || op == static_cast<U8>(StmtOp::Le) || op == static_cast<U8>(StmtOp::Ge);
}

inline Bool stmt_is_cast(U8 op) noexcept { return op == static_cast<U8>(StmtOp::Cast); }

inline Bool stmt_is_sizeof(U8 op) noexcept { return op == static_cast<U8>(StmtOp::Sizeof); }

inline Bool stmt_is_comma(U8 op) noexcept { return op == static_cast<U8>(StmtOp::Comma); }

inline Bool stmt_is_num_fit(U8 op) noexcept {
    return op == static_cast<U8>(StmtOp::Add) || op == static_cast<U8>(StmtOp::Sub) || op == static_cast<U8>(StmtOp::Mul) || op == static_cast<U8>(StmtOp::Div) || op == static_cast<U8>(StmtOp::Mod) || op == static_cast<U8>(StmtOp::Shl) || op == static_cast<U8>(StmtOp::Shr) || op == static_cast<U8>(StmtOp::BitAnd) || op == static_cast<U8>(StmtOp::BitXor) || op == static_cast<U8>(StmtOp::BitOr) || op == static_cast<U8>(StmtOp::Neg) || op == static_cast<U8>(StmtOp::Pos) || op == static_cast<U8>(StmtOp::BitNot);
}

enum class AtomOp : U8 { Int = 0, Bool = 1, Local = 2, Slot = 3, Float = 4, Buf = 5, Count = 6 };

enum class UnitKind : U8 { Routine = 0, Sprite = 1 };

enum class ValKind : U8 { Int = 0, Bool = 1, Frame = 2, Addr = 3, I8 = 4, I16 = 5, I32 = 6, U8 = 7, U16 = 8, U32 = 9, U64 = 10, F16 = 11, F32 = 12, F64 = 13, BufDesc = 14, I64 = 0 };

enum class Type : U8 { Int = 0, Bool = 1, Frame = 2, Addr = 3, I8 = 4, I16 = 5, I32 = 6, U8 = 7, U16 = 8, U32 = 9, U64 = 10, F16 = 11, F32 = 12, F64 = 13, Buffer = 14, I64 = 0 };

enum class BindTime : U8 { Infer = 0, Static = 1, Dynamic = 2 };

enum class BufKind : U8 { Explicit = 0, Lazy = 1, Fixed = 2 };

enum StmtFlag : U32 {
    DemandStatic = 1u,
    DemandDynamic = 2u,
    FlagStatic = 4u,
    FlagDynamic = 8u,
    FlagLive = 16u,
    FlagUnfold = 32u,
    FlagResidualCall = 64u,
    FlagCompress = 128u,
    FlagSpecialize = 256u,
    FlagGeneralize = 512u,
    FlagLift = 1024u,
};

struct IrAtomId {
    U32 idx;
};

struct IrStmtId {
    U32 idx;
};

struct IrRoutineId {
    U32 idx;
};

struct IrSpriteId {
    U32 idx;
};

struct IrClassId {
    U32 idx;
};

struct IrBufId {
    U32 idx;
};

struct IrParamId {
    U32 idx;
};

struct IrSlotId {
    U32 idx;
};

struct IrArgId {
    U32 idx;
};

struct Atom {
    U8 op;
    U8 pad[7];
    I64 payload;
};

struct Program {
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

struct Bind {
    U32 slot;
    I64 value;
    U8 kind;
    U8 is_static;
};

inline U32 demand_flags(U8 bt) noexcept {
    if (bt == static_cast<U8>(BindTime::Static)) return DemandStatic;
    if (bt == static_cast<U8>(BindTime::Dynamic)) return DemandDynamic;
    return 0;
}

inline Bool stmt_has_flag(U32 flags, U32 bit) noexcept { return (flags & bit) != 0; }

Status program_init(Program* program, Arena* arena, SymTab* syms) noexcept;
IrRoutineId program_find_routine(const Program* program, SymId name) noexcept;
IrSpriteId program_find_sprite(const Program* program, SymId name) noexcept;
IrClassId program_find_class(const Program* program, SymId name) noexcept;
IrBufId program_find_buf(const Program* program, SymId name) noexcept;
IrSlotId program_find_slot(const Program* program, SymId sprite_name, SymId var_name) noexcept;
U32 program_sprite_value_argc(const Program* program, IrSpriteId sprite) noexcept;
IrParamId program_sprite_value_param(const Program* program, IrSpriteId sprite, U32 value_index) noexcept;

IrAtomId program_add_atom(Program* program, AtomOp op, I64 payload) noexcept;
IrAtomId program_add_local(Program* program, SymId name) noexcept;
Void program_set_atom_kind(Program* program, IrAtomId atom, U8 kind) noexcept;
Void program_set_atom_frame(Program* program, IrAtomId atom, SymId frame) noexcept;
IrStmtId program_add_stmt(Program* program, StmtOp op) noexcept;
Status program_add_arg(Program* program, IrAtomId atom) noexcept;
IrRoutineId program_add_routine(Program* program, SymId name) noexcept;
IrSpriteId program_add_sprite(Program* program, SymId name) noexcept;
IrClassId program_add_class(Program* program, SymId name) noexcept;
IrBufId program_add_buf(Program* program, SymId name) noexcept;
Status program_add_param(Program* program, SymId name) noexcept;
Status program_add_slot(Program* program, IrSpriteId sprite, SymId var_name) noexcept;
Status program_layout_classes(Program* program) noexcept;
Status program_add_phi_arg(Program* program, IrAtomId atom, IrStmtId pred) noexcept;
Status program_add_phi_pred(Program* program, IrAtomId atom, SymId pred) noexcept;
Status program_set_br(Program* program, IrStmtId br, SymId then_name, SymId else_name) noexcept;

Status program_validate(const Program* program) noexcept;
Status program_check(Program* program) noexcept;
inline constexpr IrAtomId kNoIrAtom{kNone};
inline constexpr IrStmtId kNoIrStmt{kNone};
inline constexpr IrRoutineId kNoIrRoutine{kNone};
inline constexpr IrSpriteId kNoIrSprite{kNone};
inline constexpr IrClassId kNoIrClass{kNone};
inline constexpr IrBufId kNoIrBuf{kNone};
inline constexpr IrParamId kNoIrParam{kNone};
inline constexpr IrSlotId kNoIrSlot{kNone};
inline constexpr IrArgId kNoIrArg{kNone};
inline Bool ir_atom_none(IrAtomId id) noexcept { return id.idx == kNone; }
inline Bool ir_stmt_none(IrStmtId id) noexcept { return id.idx == kNone; }
inline Bool ir_routine_none(IrRoutineId id) noexcept { return id.idx == kNone; }
inline Bool ir_sprite_none(IrSpriteId id) noexcept { return id.idx == kNone; }
inline Bool ir_class_none(IrClassId id) noexcept { return id.idx == kNone; }
inline Bool ir_buf_none(IrBufId id) noexcept { return id.idx == kNone; }
inline Bool ir_param_none(IrParamId id) noexcept { return id.idx == kNone; }
inline Bool ir_slot_none(IrSlotId id) noexcept { return id.idx == kNone; }
inline Bool operator==(IrAtomId a, IrAtomId b) noexcept { return a.idx == b.idx; }
inline Bool operator!=(IrAtomId a, IrAtomId b) noexcept { return a.idx != b.idx; }
inline Bool operator==(IrStmtId a, IrStmtId b) noexcept { return a.idx == b.idx; }
inline Bool operator!=(IrStmtId a, IrStmtId b) noexcept { return a.idx != b.idx; }
inline Bool operator==(IrRoutineId a, IrRoutineId b) noexcept { return a.idx == b.idx; }
inline Bool operator!=(IrRoutineId a, IrRoutineId b) noexcept { return a.idx != b.idx; }
inline Bool operator==(IrSpriteId a, IrSpriteId b) noexcept { return a.idx == b.idx; }
inline Bool operator!=(IrSpriteId a, IrSpriteId b) noexcept { return a.idx != b.idx; }
inline Bool operator==(IrClassId a, IrClassId b) noexcept { return a.idx == b.idx; }
inline Bool operator!=(IrClassId a, IrClassId b) noexcept { return a.idx != b.idx; }
inline Bool operator==(IrBufId a, IrBufId b) noexcept { return a.idx == b.idx; }
inline Bool operator!=(IrBufId a, IrBufId b) noexcept { return a.idx != b.idx; }
inline Bool operator==(IrParamId a, IrParamId b) noexcept { return a.idx == b.idx; }
inline Bool operator!=(IrParamId a, IrParamId b) noexcept { return a.idx != b.idx; }
inline Bool operator==(IrSlotId a, IrSlotId b) noexcept { return a.idx == b.idx; }
inline Bool operator!=(IrSlotId a, IrSlotId b) noexcept { return a.idx != b.idx; }
inline IrAtomId ir_atom_id(U32 idx) noexcept { return IrAtomId{idx}; }
inline IrStmtId ir_stmt_id(U32 idx) noexcept { return IrStmtId{idx}; }
inline IrRoutineId ir_routine_id(U32 idx) noexcept { return IrRoutineId{idx}; }
inline IrSpriteId ir_sprite_id(U32 idx) noexcept { return IrSpriteId{idx}; }
inline IrClassId ir_class_id(U32 idx) noexcept { return IrClassId{idx}; }
inline IrBufId ir_buf_id(U32 idx) noexcept { return IrBufId{idx}; }
inline IrParamId ir_param_id(U32 idx) noexcept { return IrParamId{idx}; }
inline IrSlotId ir_slot_id(U32 idx) noexcept { return IrSlotId{idx}; }

} // namespace pe
