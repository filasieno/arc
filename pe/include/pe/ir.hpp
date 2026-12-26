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
inline Bool operator==(IrArgId a, IrArgId b) noexcept { return a.idx == b.idx; }
inline Bool operator!=(IrArgId a, IrArgId b) noexcept { return a.idx != b.idx; }
inline Bool ir_arg_none(IrArgId id) noexcept { return id.idx == kNone; }
inline IrAtomId ir_atom_id(U32 idx) noexcept { return IrAtomId{idx}; }
inline IrStmtId ir_stmt_id(U32 idx) noexcept { return IrStmtId{idx}; }
inline IrRoutineId ir_routine_id(U32 idx) noexcept { return IrRoutineId{idx}; }
inline IrSpriteId ir_sprite_id(U32 idx) noexcept { return IrSpriteId{idx}; }
inline IrClassId ir_class_id(U32 idx) noexcept { return IrClassId{idx}; }
inline IrBufId ir_buf_id(U32 idx) noexcept { return IrBufId{idx}; }
inline IrParamId ir_param_id(U32 idx) noexcept { return IrParamId{idx}; }
inline IrSlotId ir_slot_id(U32 idx) noexcept { return IrSlotId{idx}; }
inline IrArgId ir_arg_id(U32 idx) noexcept { return IrArgId{idx}; }
inline Bool ir_atom_live(const Program* program, IrAtomId id) noexcept { return program != nullptr && id.idx < program->atom_count; }
inline Bool ir_stmt_live(const Program* program, IrStmtId id) noexcept { return program != nullptr && id.idx < program->stmt_count; }
inline Bool ir_routine_live(const Program* program, IrRoutineId id) noexcept { return program != nullptr && id.idx < program->routine_count; }
inline Bool ir_sprite_live(const Program* program, IrSpriteId id) noexcept { return program != nullptr && id.idx < program->sprite_count; }
inline Bool ir_class_live(const Program* program, IrClassId id) noexcept { return program != nullptr && id.idx < program->class_count; }
inline Bool ir_buf_live(const Program* program, IrBufId id) noexcept { return program != nullptr && id.idx < program->buf_count; }
inline Bool ir_param_live(const Program* program, IrParamId id) noexcept { return program != nullptr && id.idx < program->param_count; }
inline Bool ir_slot_live(const Program* program, IrSlotId id) noexcept { return program != nullptr && id.idx < program->slot_count; }
inline Bool ir_arg_live(const Program* program, IrArgId id) noexcept { return program != nullptr && id.idx < program->arg_count; }
inline IrAtomId ir_atom_first() noexcept { return IrAtomId{0}; }
inline IrStmtId ir_stmt_first() noexcept { return IrStmtId{0}; }
inline IrRoutineId ir_routine_first() noexcept { return IrRoutineId{0}; }
inline IrSpriteId ir_sprite_first() noexcept { return IrSpriteId{0}; }
inline IrClassId ir_class_first() noexcept { return IrClassId{0}; }
inline IrBufId ir_buf_first() noexcept { return IrBufId{0}; }
inline IrParamId ir_param_first() noexcept { return IrParamId{0}; }
inline IrSlotId ir_slot_first() noexcept { return IrSlotId{0}; }
inline IrArgId ir_arg_first() noexcept { return IrArgId{0}; }
inline IrAtomId ir_atom_succ(IrAtomId id) noexcept { return IrAtomId{id.idx + 1u}; }
inline IrStmtId ir_stmt_succ(IrStmtId id) noexcept { return IrStmtId{id.idx + 1u}; }
inline IrRoutineId ir_routine_succ(IrRoutineId id) noexcept { return IrRoutineId{id.idx + 1u}; }
inline IrSpriteId ir_sprite_succ(IrSpriteId id) noexcept { return IrSpriteId{id.idx + 1u}; }
inline IrClassId ir_class_succ(IrClassId id) noexcept { return IrClassId{id.idx + 1u}; }
inline IrBufId ir_buf_succ(IrBufId id) noexcept { return IrBufId{id.idx + 1u}; }
inline IrParamId ir_param_succ(IrParamId id) noexcept { return IrParamId{id.idx + 1u}; }
inline IrSlotId ir_slot_succ(IrSlotId id) noexcept { return IrSlotId{id.idx + 1u}; }
inline IrArgId ir_arg_succ(IrArgId id) noexcept { return IrArgId{id.idx + 1u}; }
inline IrParamId ir_last_param(const Program* program) noexcept { return program == nullptr || program->param_count == 0 ? kNoIrParam : IrParamId{program->param_count - 1u}; }
inline IrSlotId ir_last_slot(const Program* program) noexcept { return program == nullptr || program->slot_count == 0 ? kNoIrSlot : IrSlotId{program->slot_count - 1u}; }
inline U8 ir_atom_op(const Program* program, IrAtomId id) noexcept { return ir_atom_live(program, id) ? program->atom_op[id.idx] : 0; }
inline U8 ir_atom_kind(const Program* program, IrAtomId id) noexcept { return ir_atom_live(program, id) ? program->atom_kind[id.idx] : 0; }
inline I64 ir_atom_payload(const Program* program, IrAtomId id) noexcept { return ir_atom_live(program, id) ? program->atom_payload[id.idx] : 0; }
inline SymId ir_atom_name(const Program* program, IrAtomId id) noexcept { return ir_atom_live(program, id) ? program->atom_name[id.idx] : kNoSym; }
inline SymId ir_atom_frame(const Program* program, IrAtomId id) noexcept { return ir_atom_live(program, id) ? program->atom_frame[id.idx] : kNoSym; }
inline IrSlotId ir_atom_slot(const Program* program, IrAtomId id) noexcept { return ir_atom_live(program, id) ? IrSlotId{static_cast<U32>(program->atom_payload[id.idx])} : kNoIrSlot; }
inline IrBufId ir_atom_buf(const Program* program, IrAtomId id) noexcept { return ir_atom_live(program, id) ? IrBufId{static_cast<U32>(program->atom_payload[id.idx])} : kNoIrBuf; }
inline Void ir_set_atom_op(Program* program, IrAtomId id, U8 op) noexcept { if (ir_atom_live(program, id)) program->atom_op[id.idx] = op; }
inline Void ir_set_atom_kind(Program* program, IrAtomId id, U8 kind) noexcept { if (ir_atom_live(program, id)) program->atom_kind[id.idx] = kind; }
inline Void ir_set_atom_payload(Program* program, IrAtomId id, I64 payload) noexcept { if (ir_atom_live(program, id)) program->atom_payload[id.idx] = payload; }
inline Void ir_set_atom_name(Program* program, IrAtomId id, SymId name) noexcept { if (ir_atom_live(program, id)) program->atom_name[id.idx] = name; }
inline Void ir_set_atom_slot(Program* program, IrAtomId id, IrSlotId slot) noexcept { if (ir_atom_live(program, id)) program->atom_payload[id.idx] = static_cast<I64>(slot.idx); }
inline Void ir_set_atom_buf(Program* program, IrAtomId id, IrBufId buf) noexcept { if (ir_atom_live(program, id)) program->atom_payload[id.idx] = static_cast<I64>(buf.idx); }
inline U8 ir_stmt_op(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? program->stmt_op[id.idx] : 0; }
inline SymId ir_stmt_dst(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? program->stmt_dst[id.idx] : kNoSym; }
inline IrSlotId ir_stmt_slot(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrSlotId{program->stmt_slot[id.idx]} : kNoIrSlot; }
inline IrAtomId ir_stmt_a_atom(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrAtomId{program->stmt_a[id.idx]} : kNoIrAtom; }
inline IrAtomId ir_stmt_b_atom(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrAtomId{program->stmt_b[id.idx]} : kNoIrAtom; }
inline IrAtomId ir_stmt_c_atom(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrAtomId{program->stmt_c[id.idx]} : kNoIrAtom; }
inline IrStmtId ir_stmt_b_stmt(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrStmtId{program->stmt_b[id.idx]} : kNoIrStmt; }
inline IrStmtId ir_stmt_c_stmt(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrStmtId{program->stmt_c[id.idx]} : kNoIrStmt; }
inline IrRoutineId ir_stmt_c_routine(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrRoutineId{program->stmt_c[id.idx]} : kNoIrRoutine; }
inline IrSpriteId ir_stmt_c_sprite(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrSpriteId{program->stmt_c[id.idx]} : kNoIrSprite; }
inline IrClassId ir_stmt_c_class(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrClassId{program->stmt_c[id.idx]} : kNoIrClass; }
inline IrBufId ir_stmt_c_buf(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrBufId{program->stmt_c[id.idx]} : kNoIrBuf; }
inline U32 ir_stmt_c_size(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? program->stmt_c[id.idx] : 0; }
inline SymId ir_stmt_sym(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? program->stmt_sym[id.idx] : kNoSym; }
inline IrStmtId ir_stmt_next(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrStmtId{program->stmt_next[id.idx]} : kNoIrStmt; }
inline IrArgId ir_stmt_arg_begin(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? IrArgId{program->stmt_arg_begin[id.idx]} : kNoIrArg; }
inline U32 ir_stmt_arg_count(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? program->stmt_arg_count[id.idx] : 0; }
inline U8 ir_stmt_type(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? program->stmt_type[id.idx] : 0; }
inline U8 ir_stmt_bt(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? program->stmt_bt[id.idx] : 0; }
inline U32 ir_stmt_flags(const Program* program, IrStmtId id) noexcept { return ir_stmt_live(program, id) ? program->stmt_flags[id.idx] : 0; }
inline Void ir_set_stmt_op(Program* program, IrStmtId id, U8 op) noexcept { if (ir_stmt_live(program, id)) program->stmt_op[id.idx] = op; }
inline Void ir_set_stmt_dst(Program* program, IrStmtId id, SymId dst) noexcept { if (ir_stmt_live(program, id)) program->stmt_dst[id.idx] = dst; }
inline Void ir_set_stmt_slot(Program* program, IrStmtId id, IrSlotId slot) noexcept { if (ir_stmt_live(program, id)) program->stmt_slot[id.idx] = slot.idx; }
inline Void ir_set_stmt_a_atom(Program* program, IrStmtId id, IrAtomId atom) noexcept { if (ir_stmt_live(program, id)) program->stmt_a[id.idx] = atom.idx; }
inline Void ir_set_stmt_b_atom(Program* program, IrStmtId id, IrAtomId atom) noexcept { if (ir_stmt_live(program, id)) program->stmt_b[id.idx] = atom.idx; }
inline Void ir_set_stmt_c_atom(Program* program, IrStmtId id, IrAtomId atom) noexcept { if (ir_stmt_live(program, id)) program->stmt_c[id.idx] = atom.idx; }
inline Void ir_set_stmt_b_stmt(Program* program, IrStmtId id, IrStmtId next) noexcept { if (ir_stmt_live(program, id)) program->stmt_b[id.idx] = next.idx; }
inline Void ir_set_stmt_c_stmt(Program* program, IrStmtId id, IrStmtId next) noexcept { if (ir_stmt_live(program, id)) program->stmt_c[id.idx] = next.idx; }
inline Void ir_set_stmt_c_routine(Program* program, IrStmtId id, IrRoutineId routine) noexcept { if (ir_stmt_live(program, id)) program->stmt_c[id.idx] = routine.idx; }
inline Void ir_set_stmt_c_sprite(Program* program, IrStmtId id, IrSpriteId sprite) noexcept { if (ir_stmt_live(program, id)) program->stmt_c[id.idx] = sprite.idx; }
inline Void ir_set_stmt_c_class(Program* program, IrStmtId id, IrClassId cls) noexcept { if (ir_stmt_live(program, id)) program->stmt_c[id.idx] = cls.idx; }
inline Void ir_set_stmt_c_buf(Program* program, IrStmtId id, IrBufId buf) noexcept { if (ir_stmt_live(program, id)) program->stmt_c[id.idx] = buf.idx; }
inline Void ir_set_stmt_c_size(Program* program, IrStmtId id, U32 size) noexcept { if (ir_stmt_live(program, id)) program->stmt_c[id.idx] = size; }
inline Void ir_set_stmt_sym(Program* program, IrStmtId id, SymId name) noexcept { if (ir_stmt_live(program, id)) program->stmt_sym[id.idx] = name; }
inline Void ir_set_stmt_next(Program* program, IrStmtId id, IrStmtId next) noexcept { if (ir_stmt_live(program, id)) program->stmt_next[id.idx] = next.idx; }
inline Void ir_set_stmt_arg_begin(Program* program, IrStmtId id, IrArgId begin) noexcept { if (ir_stmt_live(program, id)) program->stmt_arg_begin[id.idx] = begin.idx; }
inline Void ir_set_stmt_arg_count(Program* program, IrStmtId id, U32 count) noexcept { if (ir_stmt_live(program, id)) program->stmt_arg_count[id.idx] = count; }
inline Void ir_set_stmt_type(Program* program, IrStmtId id, U8 type) noexcept { if (ir_stmt_live(program, id)) program->stmt_type[id.idx] = type; }
inline Void ir_set_stmt_bt(Program* program, IrStmtId id, U8 bt) noexcept { if (ir_stmt_live(program, id)) program->stmt_bt[id.idx] = bt; }
inline Void ir_set_stmt_flags(Program* program, IrStmtId id, U32 flags) noexcept { if (ir_stmt_live(program, id)) program->stmt_flags[id.idx] = flags; }
inline Void ir_or_stmt_flags(Program* program, IrStmtId id, U32 flags) noexcept { if (ir_stmt_live(program, id)) program->stmt_flags[id.idx] |= flags; }
inline IrAtomId ir_arg_atom(const Program* program, IrArgId id) noexcept { return ir_arg_live(program, id) ? IrAtomId{program->arg_atom[id.idx]} : kNoIrAtom; }
inline IrStmtId ir_arg_pred(const Program* program, IrArgId id) noexcept { return ir_arg_live(program, id) ? IrStmtId{program->arg_pred[id.idx]} : kNoIrStmt; }
inline SymId ir_arg_pred_name(const Program* program, IrArgId id) noexcept { return ir_arg_live(program, id) ? program->arg_pred_name[id.idx] : kNoSym; }
inline IrArgId ir_arg_at(IrArgId begin, U32 i) noexcept { return IrArgId{begin.idx + i}; }
inline Void ir_set_arg_pred(Program* program, IrArgId id, IrStmtId pred) noexcept { if (ir_arg_live(program, id)) program->arg_pred[id.idx] = pred.idx; }
inline SymId ir_routine_name(const Program* program, IrRoutineId id) noexcept { return ir_routine_live(program, id) ? program->routine_name[id.idx] : kNoSym; }
inline IrParamId ir_routine_param_begin(const Program* program, IrRoutineId id) noexcept { return ir_routine_live(program, id) ? IrParamId{program->routine_param_begin[id.idx]} : kNoIrParam; }
inline U32 ir_routine_param_count(const Program* program, IrRoutineId id) noexcept { return ir_routine_live(program, id) ? program->routine_param_count[id.idx] : 0; }
inline IrStmtId ir_routine_entry(const Program* program, IrRoutineId id) noexcept { return ir_routine_live(program, id) ? IrStmtId{program->routine_entry[id.idx]} : kNoIrStmt; }
inline U8 ir_routine_result(const Program* program, IrRoutineId id) noexcept { return ir_routine_live(program, id) ? program->routine_result[id.idx] : 0; }
inline Void ir_set_routine_entry(Program* program, IrRoutineId id, IrStmtId entry) noexcept { if (ir_routine_live(program, id)) program->routine_entry[id.idx] = entry.idx; }
inline Void ir_set_routine_result(Program* program, IrRoutineId id, U8 result) noexcept { if (ir_routine_live(program, id)) program->routine_result[id.idx] = result; }
inline Void ir_set_routine_param_begin(Program* program, IrRoutineId id, IrParamId begin) noexcept { if (ir_routine_live(program, id)) program->routine_param_begin[id.idx] = begin.idx; }
inline Void ir_set_routine_param_count(Program* program, IrRoutineId id, U32 count) noexcept { if (ir_routine_live(program, id)) program->routine_param_count[id.idx] = count; }
inline SymId ir_sprite_name(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? program->sprite_name[id.idx] : kNoSym; }
inline IrParamId ir_sprite_param_begin(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? IrParamId{program->sprite_param_begin[id.idx]} : kNoIrParam; }
inline U32 ir_sprite_param_count(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? program->sprite_param_count[id.idx] : 0; }
inline IrSlotId ir_sprite_slot_begin(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? IrSlotId{program->sprite_slot_begin[id.idx]} : kNoIrSlot; }
inline U32 ir_sprite_slot_count(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? program->sprite_slot_count[id.idx] : 0; }
inline IrStmtId ir_sprite_entry(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? IrStmtId{program->sprite_entry[id.idx]} : kNoIrStmt; }
inline IrSpriteId ir_sprite_origin(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? IrSpriteId{program->sprite_origin[id.idx]} : kNoIrSprite; }
inline IrClassId ir_sprite_class(const Program* program, IrSpriteId id) noexcept { return ir_sprite_live(program, id) ? IrClassId{program->sprite_class[id.idx]} : kNoIrClass; }
inline IrSpriteId ir_main_sprite(const Program* program) noexcept { return program == nullptr ? kNoIrSprite : IrSpriteId{program->main_sprite}; }
inline Void ir_set_sprite_entry(Program* program, IrSpriteId id, IrStmtId entry) noexcept { if (ir_sprite_live(program, id)) program->sprite_entry[id.idx] = entry.idx; }
inline Void ir_set_sprite_origin(Program* program, IrSpriteId id, IrSpriteId origin) noexcept { if (ir_sprite_live(program, id)) program->sprite_origin[id.idx] = origin.idx; }
inline Void ir_set_sprite_class(Program* program, IrSpriteId id, IrClassId cls) noexcept { if (ir_sprite_live(program, id)) program->sprite_class[id.idx] = cls.idx; }
inline Void ir_set_sprite_param_begin(Program* program, IrSpriteId id, IrParamId begin) noexcept { if (ir_sprite_live(program, id)) program->sprite_param_begin[id.idx] = begin.idx; }
inline Void ir_set_sprite_param_count(Program* program, IrSpriteId id, U32 count) noexcept { if (ir_sprite_live(program, id)) program->sprite_param_count[id.idx] = count; }
inline Void ir_set_sprite_slot_begin(Program* program, IrSpriteId id, IrSlotId begin) noexcept { if (ir_sprite_live(program, id)) program->sprite_slot_begin[id.idx] = begin.idx; }
inline Void ir_set_sprite_slot_count(Program* program, IrSpriteId id, U32 count) noexcept { if (ir_sprite_live(program, id)) program->sprite_slot_count[id.idx] = count; }
inline Void ir_set_main_sprite(Program* program, IrSpriteId id) noexcept { if (program != nullptr) program->main_sprite = id.idx; }
inline SymId ir_class_name(const Program* program, IrClassId id) noexcept { return ir_class_live(program, id) ? program->class_name[id.idx] : kNoSym; }
inline U32 ir_class_slot_count(const Program* program, IrClassId id) noexcept { return ir_class_live(program, id) ? program->class_slot_count[id.idx] : 0; }
inline SymId ir_buf_name(const Program* program, IrBufId id) noexcept { return ir_buf_live(program, id) ? program->buf_name[id.idx] : kNoSym; }
inline U8 ir_buf_bt(const Program* program, IrBufId id) noexcept { return ir_buf_live(program, id) ? program->buf_bt[id.idx] : 0; }
inline U8 ir_buf_kind(const Program* program, IrBufId id) noexcept { return ir_buf_live(program, id) ? program->buf_kind[id.idx] : 0; }
inline U32 ir_buf_size(const Program* program, IrBufId id) noexcept { return ir_buf_live(program, id) ? program->buf_size[id.idx] : 0; }
inline Void ir_set_buf_bt(Program* program, IrBufId id, U8 bt) noexcept { if (ir_buf_live(program, id)) program->buf_bt[id.idx] = bt; }
inline Void ir_set_buf_kind(Program* program, IrBufId id, U8 kind) noexcept { if (ir_buf_live(program, id)) program->buf_kind[id.idx] = kind; }
inline Void ir_set_buf_size(Program* program, IrBufId id, U32 size) noexcept { if (ir_buf_live(program, id)) program->buf_size[id.idx] = size; }
inline Void ir_set_class_slot_count(Program* program, IrClassId id, U32 count) noexcept { if (ir_class_live(program, id)) program->class_slot_count[id.idx] = count; }
inline Void ir_set_slot_sprite(Program* program, IrSlotId id, IrSpriteId sprite) noexcept { if (ir_slot_live(program, id)) program->slot_sprite[id.idx] = sprite.idx; }
inline Void ir_set_slot_owner_name(Program* program, IrSlotId id, SymId name) noexcept { if (ir_slot_live(program, id)) program->slot_owner_name[id.idx] = name; }
inline Void ir_set_slot_class(Program* program, IrSlotId id, IrClassId cls) noexcept { if (ir_slot_live(program, id)) program->slot_class[id.idx] = cls.idx; }
inline Void ir_set_slot_offset(Program* program, IrSlotId id, U32 offset) noexcept { if (ir_slot_live(program, id)) program->slot_offset[id.idx] = offset; }
inline SymId ir_param_name(const Program* program, IrParamId id) noexcept { return ir_param_live(program, id) ? program->param_name[id.idx] : kNoSym; }
inline U8 ir_param_type(const Program* program, IrParamId id) noexcept { return ir_param_live(program, id) ? program->param_type[id.idx] : 0; }
inline IrClassId ir_param_class(const Program* program, IrParamId id) noexcept { return ir_param_live(program, id) ? IrClassId{program->param_class[id.idx]} : kNoIrClass; }
inline U8 ir_param_bt(const Program* program, IrParamId id) noexcept { return ir_param_live(program, id) ? program->param_bt[id.idx] : 0; }
inline IrParamId ir_param_at(IrParamId begin, U32 i) noexcept { return IrParamId{begin.idx + i}; }
inline Void ir_set_param_type(Program* program, IrParamId id, U8 type) noexcept { if (ir_param_live(program, id)) program->param_type[id.idx] = type; }
inline Void ir_set_param_class(Program* program, IrParamId id, IrClassId cls) noexcept { if (ir_param_live(program, id)) program->param_class[id.idx] = cls.idx; }
inline Void ir_set_param_bt(Program* program, IrParamId id, U8 bt) noexcept { if (ir_param_live(program, id)) program->param_bt[id.idx] = bt; }
inline IrSpriteId ir_slot_sprite(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? IrSpriteId{program->slot_sprite[id.idx]} : kNoIrSprite; }
inline SymId ir_slot_owner_name(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? program->slot_owner_name[id.idx] : kNoSym; }
inline SymId ir_slot_name(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? program->slot_name[id.idx] : kNoSym; }
inline IrClassId ir_slot_class(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? IrClassId{program->slot_class[id.idx]} : kNoIrClass; }
inline U32 ir_slot_offset(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? program->slot_offset[id.idx] : 0; }
inline U8 ir_slot_type(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? program->slot_type[id.idx] : 0; }
inline U8 ir_slot_bt(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? program->slot_bt[id.idx] : 0; }
inline I64 ir_slot_init_data(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? program->slot_init_data[id.idx] : 0; }
inline U8 ir_slot_init_kind(const Program* program, IrSlotId id) noexcept { return ir_slot_live(program, id) ? program->slot_init_kind[id.idx] : 0; }
inline Void ir_set_slot_type(Program* program, IrSlotId id, U8 type) noexcept { if (ir_slot_live(program, id)) program->slot_type[id.idx] = type; }
inline Void ir_set_slot_bt(Program* program, IrSlotId id, U8 bt) noexcept { if (ir_slot_live(program, id)) program->slot_bt[id.idx] = bt; }
inline Void ir_set_slot_init_data(Program* program, IrSlotId id, I64 data) noexcept { if (ir_slot_live(program, id)) program->slot_init_data[id.idx] = data; }
inline Void ir_set_slot_init_kind(Program* program, IrSlotId id, U8 kind) noexcept { if (ir_slot_live(program, id)) program->slot_init_kind[id.idx] = kind; }
inline IrArgId ir_arg_end(const Program* program) noexcept { return program == nullptr ? kNoIrArg : IrArgId{program->arg_count}; }
inline IrParamId ir_param_end(const Program* program) noexcept { return program == nullptr ? kNoIrParam : IrParamId{program->param_count}; }
inline Void ir_stmt_mark(U8* seen, IrStmtId id) noexcept { if (seen != nullptr && !ir_stmt_none(id)) seen[id.idx] = 1; }
inline Bool ir_stmt_marked(const U8* seen, IrStmtId id) noexcept { return seen != nullptr && !ir_stmt_none(id) && seen[id.idx] != 0; }
inline Void ir_atom_mark(U8* seen, IrAtomId id) noexcept { if (seen != nullptr && !ir_atom_none(id)) seen[id.idx] = 1; }
inline Bool ir_atom_marked(const U8* seen, IrAtomId id) noexcept { return seen != nullptr && !ir_atom_none(id) && seen[id.idx] != 0; }
} // namespace pe
