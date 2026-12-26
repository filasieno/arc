#pragma once

#include "pe/id.hpp"
#include "pe/mem.hpp"
#include "pe/sym.hpp"
#include "pe/types.hpp"

namespace pe {

struct ArcState;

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
private:
    U32 idx;
    constexpr explicit IrAtomId(U32 v) : idx(v) {}
    friend U32 ir_atom_idx(IrAtomId id) noexcept;
    friend IrAtomId ir_atom_from_idx(U32 idx) noexcept;
public:
    constexpr IrAtomId() : idx(id_none()) {}
};

struct IrStmtId {
private:
    U32 idx;
    constexpr explicit IrStmtId(U32 v) : idx(v) {}
    friend U32 ir_stmt_idx(IrStmtId id) noexcept;
    friend IrStmtId ir_stmt_from_idx(U32 idx) noexcept;
public:
    constexpr IrStmtId() : idx(id_none()) {}
};

struct IrRoutineId {
private:
    U32 idx;
    constexpr explicit IrRoutineId(U32 v) : idx(v) {}
    friend U32 ir_routine_idx(IrRoutineId id) noexcept;
    friend IrRoutineId ir_routine_from_idx(U32 idx) noexcept;
public:
    constexpr IrRoutineId() : idx(id_none()) {}
};

struct IrSpriteId {
private:
    U32 idx;
    constexpr explicit IrSpriteId(U32 v) : idx(v) {}
    friend U32 ir_sprite_idx(IrSpriteId id) noexcept;
    friend IrSpriteId ir_sprite_from_idx(U32 idx) noexcept;
public:
    constexpr IrSpriteId() : idx(id_none()) {}
};

struct IrClassId {
private:
    U32 idx;
    constexpr explicit IrClassId(U32 v) : idx(v) {}
    friend U32 ir_class_idx(IrClassId id) noexcept;
    friend IrClassId ir_class_from_idx(U32 idx) noexcept;
public:
    constexpr IrClassId() : idx(id_none()) {}
};

struct IrBufId {
private:
    U32 idx;
    constexpr explicit IrBufId(U32 v) : idx(v) {}
    friend U32 ir_buf_idx(IrBufId id) noexcept;
    friend IrBufId ir_buf_from_idx(U32 idx) noexcept;
public:
    constexpr IrBufId() : idx(id_none()) {}
};

struct IrParamId {
private:
    U32 idx;
    constexpr explicit IrParamId(U32 v) : idx(v) {}
    friend U32 ir_param_idx(IrParamId id) noexcept;
    friend IrParamId ir_param_from_idx(U32 idx) noexcept;
public:
    constexpr IrParamId() : idx(id_none()) {}
};

struct IrSlotId {
private:
    U32 idx;
    constexpr explicit IrSlotId(U32 v) : idx(v) {}
    friend U32 ir_slot_idx(IrSlotId id) noexcept;
    friend IrSlotId ir_slot_from_idx(U32 idx) noexcept;
public:
    constexpr IrSlotId() : idx(id_none()) {}
};

struct IrArgId {
private:
    U32 idx;
    constexpr explicit IrArgId(U32 v) : idx(v) {}
    friend U32 ir_arg_idx(IrArgId id) noexcept;
    friend IrArgId ir_arg_from_idx(U32 idx) noexcept;
public:
    constexpr IrArgId() : idx(id_none()) {}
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
    IrSlotId slot;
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
IrArgId program_add_arg(Program* program, IrAtomId atom) noexcept;
IrRoutineId program_add_routine(Program* program, SymId name) noexcept;
IrSpriteId program_add_sprite(Program* program, SymId name) noexcept;
IrClassId program_add_class(Program* program, SymId name) noexcept;
IrBufId program_add_buf(Program* program, SymId name) noexcept;
IrParamId program_add_param(Program* program, SymId name) noexcept;
IrSlotId program_add_slot(Program* program, IrSpriteId sprite, SymId var_name) noexcept;
Status program_layout_classes(ArcState* st, Program* program) noexcept;
Status program_add_phi_arg(Program* program, IrAtomId atom, IrStmtId pred) noexcept;
Status program_add_phi_pred(Program* program, IrAtomId atom, SymId pred) noexcept;
Status program_set_br(Program* program, IrStmtId br, SymId then_name, SymId else_name) noexcept;

Status program_validate(ArcState* st, const Program* program) noexcept;
Status program_check(ArcState* st) noexcept;
Bool ir_atom_none(IrAtomId id) noexcept;
Bool ir_stmt_none(IrStmtId id) noexcept;
Bool ir_routine_none(IrRoutineId id) noexcept;
Bool ir_sprite_none(IrSpriteId id) noexcept;
Bool ir_class_none(IrClassId id) noexcept;
Bool ir_buf_none(IrBufId id) noexcept;
Bool ir_param_none(IrParamId id) noexcept;
Bool ir_slot_none(IrSlotId id) noexcept;
Bool operator==(IrAtomId a, IrAtomId b) noexcept;
Bool operator!=(IrAtomId a, IrAtomId b) noexcept;
Bool operator==(IrStmtId a, IrStmtId b) noexcept;
Bool operator!=(IrStmtId a, IrStmtId b) noexcept;
Bool operator==(IrRoutineId a, IrRoutineId b) noexcept;
Bool operator!=(IrRoutineId a, IrRoutineId b) noexcept;
Bool operator==(IrSpriteId a, IrSpriteId b) noexcept;
Bool operator!=(IrSpriteId a, IrSpriteId b) noexcept;
Bool operator==(IrClassId a, IrClassId b) noexcept;
Bool operator!=(IrClassId a, IrClassId b) noexcept;
Bool operator==(IrBufId a, IrBufId b) noexcept;
Bool operator!=(IrBufId a, IrBufId b) noexcept;
Bool operator==(IrParamId a, IrParamId b) noexcept;
Bool operator!=(IrParamId a, IrParamId b) noexcept;
Bool operator==(IrSlotId a, IrSlotId b) noexcept;
Bool operator!=(IrSlotId a, IrSlotId b) noexcept;
Bool operator==(IrArgId a, IrArgId b) noexcept;
Bool operator!=(IrArgId a, IrArgId b) noexcept;
Bool ir_arg_none(IrArgId id) noexcept;
Bool ir_atom_live(const Program* program, IrAtomId id) noexcept;
Bool ir_stmt_live(const Program* program, IrStmtId id) noexcept;
Bool ir_routine_live(const Program* program, IrRoutineId id) noexcept;
Bool ir_sprite_live(const Program* program, IrSpriteId id) noexcept;
Bool ir_class_live(const Program* program, IrClassId id) noexcept;
Bool ir_buf_live(const Program* program, IrBufId id) noexcept;
Bool ir_param_live(const Program* program, IrParamId id) noexcept;
Bool ir_slot_live(const Program* program, IrSlotId id) noexcept;
Bool ir_arg_live(const Program* program, IrArgId id) noexcept;
IrParamId ir_last_param(const Program* program) noexcept;
IrSlotId ir_last_slot(const Program* program) noexcept;
U8 ir_atom_op(const Program* program, IrAtomId id) noexcept;
U8 ir_atom_kind(const Program* program, IrAtomId id) noexcept;
I64 ir_atom_payload(const Program* program, IrAtomId id) noexcept;
SymId ir_atom_name(const Program* program, IrAtomId id) noexcept;
SymId ir_atom_frame(const Program* program, IrAtomId id) noexcept;
IrSlotId ir_atom_slot(const Program* program, IrAtomId id) noexcept;
IrBufId ir_atom_buf(const Program* program, IrAtomId id) noexcept;
Void ir_set_atom_op(Program* program, IrAtomId id, U8 op) noexcept;
Void ir_set_atom_kind(Program* program, IrAtomId id, U8 kind) noexcept;
Void ir_set_atom_payload(Program* program, IrAtomId id, I64 payload) noexcept;
Void ir_set_atom_name(Program* program, IrAtomId id, SymId name) noexcept;
Void ir_set_atom_slot(Program* program, IrAtomId id, IrSlotId slot) noexcept;
Void ir_set_atom_buf(Program* program, IrAtomId id, IrBufId buf) noexcept;
U8 ir_stmt_op(const Program* program, IrStmtId id) noexcept;
SymId ir_stmt_dst(const Program* program, IrStmtId id) noexcept;
IrSlotId ir_stmt_slot(const Program* program, IrStmtId id) noexcept;
IrAtomId ir_stmt_a_atom(const Program* program, IrStmtId id) noexcept;
IrAtomId ir_stmt_b_atom(const Program* program, IrStmtId id) noexcept;
IrAtomId ir_stmt_c_atom(const Program* program, IrStmtId id) noexcept;
IrStmtId ir_stmt_b_stmt(const Program* program, IrStmtId id) noexcept;
IrStmtId ir_stmt_c_stmt(const Program* program, IrStmtId id) noexcept;
IrRoutineId ir_stmt_c_routine(const Program* program, IrStmtId id) noexcept;
IrSpriteId ir_stmt_c_sprite(const Program* program, IrStmtId id) noexcept;
IrClassId ir_stmt_c_class(const Program* program, IrStmtId id) noexcept;
IrBufId ir_stmt_c_buf(const Program* program, IrStmtId id) noexcept;
U32 ir_stmt_c_size(const Program* program, IrStmtId id) noexcept;
SymId ir_stmt_sym(const Program* program, IrStmtId id) noexcept;
IrStmtId ir_stmt_next(const Program* program, IrStmtId id) noexcept;
IrArgId ir_stmt_arg_begin(const Program* program, IrStmtId id) noexcept;
U32 ir_stmt_arg_count(const Program* program, IrStmtId id) noexcept;
U8 ir_stmt_type(const Program* program, IrStmtId id) noexcept;
U8 ir_stmt_bt(const Program* program, IrStmtId id) noexcept;
U32 ir_stmt_flags(const Program* program, IrStmtId id) noexcept;
Void ir_set_stmt_op(Program* program, IrStmtId id, U8 op) noexcept;
Void ir_set_stmt_dst(Program* program, IrStmtId id, SymId dst) noexcept;
Void ir_set_stmt_slot(Program* program, IrStmtId id, IrSlotId slot) noexcept;
Void ir_set_stmt_a_atom(Program* program, IrStmtId id, IrAtomId atom) noexcept;
Void ir_set_stmt_b_atom(Program* program, IrStmtId id, IrAtomId atom) noexcept;
Void ir_set_stmt_c_atom(Program* program, IrStmtId id, IrAtomId atom) noexcept;
Void ir_set_stmt_b_stmt(Program* program, IrStmtId id, IrStmtId next) noexcept;
Void ir_set_stmt_c_stmt(Program* program, IrStmtId id, IrStmtId next) noexcept;
Void ir_set_stmt_c_routine(Program* program, IrStmtId id, IrRoutineId routine) noexcept;
Void ir_set_stmt_c_sprite(Program* program, IrStmtId id, IrSpriteId sprite) noexcept;
Void ir_set_stmt_c_class(Program* program, IrStmtId id, IrClassId cls) noexcept;
Void ir_set_stmt_c_buf(Program* program, IrStmtId id, IrBufId buf) noexcept;
Void ir_set_stmt_c_size(Program* program, IrStmtId id, U32 size) noexcept;
Void ir_set_stmt_sym(Program* program, IrStmtId id, SymId name) noexcept;
Void ir_set_stmt_next(Program* program, IrStmtId id, IrStmtId next) noexcept;
Void ir_set_stmt_arg_begin(Program* program, IrStmtId id, IrArgId begin) noexcept;
Void ir_set_stmt_arg_count(Program* program, IrStmtId id, U32 count) noexcept;
Void ir_set_stmt_type(Program* program, IrStmtId id, U8 type) noexcept;
Void ir_set_stmt_bt(Program* program, IrStmtId id, U8 bt) noexcept;
Void ir_set_stmt_flags(Program* program, IrStmtId id, U32 flags) noexcept;
Void ir_or_stmt_flags(Program* program, IrStmtId id, U32 flags) noexcept;
IrAtomId ir_arg_atom(const Program* program, IrArgId id) noexcept;
IrStmtId ir_arg_pred(const Program* program, IrArgId id) noexcept;
SymId ir_arg_pred_name(const Program* program, IrArgId id) noexcept;
Void ir_set_arg_pred(Program* program, IrArgId id, IrStmtId pred) noexcept;
Void ir_set_arg_atom(Program* program, IrArgId id, IrAtomId atom) noexcept;
Void ir_set_arg_pred_name(Program* program, IrArgId id, SymId name) noexcept;
SymId ir_routine_name(const Program* program, IrRoutineId id) noexcept;
IrParamId ir_routine_param_begin(const Program* program, IrRoutineId id) noexcept;
U32 ir_routine_param_count(const Program* program, IrRoutineId id) noexcept;
IrStmtId ir_routine_entry(const Program* program, IrRoutineId id) noexcept;
U8 ir_routine_result(const Program* program, IrRoutineId id) noexcept;
Void ir_set_routine_entry(Program* program, IrRoutineId id, IrStmtId entry) noexcept;
Void ir_set_routine_result(Program* program, IrRoutineId id, U8 result) noexcept;
Void ir_set_routine_param_begin(Program* program, IrRoutineId id, IrParamId begin) noexcept;
Void ir_set_routine_param_count(Program* program, IrRoutineId id, U32 count) noexcept;
SymId ir_sprite_name(const Program* program, IrSpriteId id) noexcept;
IrParamId ir_sprite_param_begin(const Program* program, IrSpriteId id) noexcept;
U32 ir_sprite_param_count(const Program* program, IrSpriteId id) noexcept;
IrSlotId ir_sprite_slot_begin(const Program* program, IrSpriteId id) noexcept;
U32 ir_sprite_slot_count(const Program* program, IrSpriteId id) noexcept;
IrStmtId ir_sprite_entry(const Program* program, IrSpriteId id) noexcept;
IrSpriteId ir_sprite_origin(const Program* program, IrSpriteId id) noexcept;
IrClassId ir_sprite_class(const Program* program, IrSpriteId id) noexcept;
IrSpriteId ir_main_sprite(const Program* program) noexcept;
Void ir_set_sprite_entry(Program* program, IrSpriteId id, IrStmtId entry) noexcept;
Void ir_set_sprite_origin(Program* program, IrSpriteId id, IrSpriteId origin) noexcept;
Void ir_set_sprite_class(Program* program, IrSpriteId id, IrClassId cls) noexcept;
Void ir_set_sprite_param_begin(Program* program, IrSpriteId id, IrParamId begin) noexcept;
Void ir_set_sprite_param_count(Program* program, IrSpriteId id, U32 count) noexcept;
Void ir_set_sprite_slot_begin(Program* program, IrSpriteId id, IrSlotId begin) noexcept;
Void ir_set_sprite_slot_count(Program* program, IrSpriteId id, U32 count) noexcept;
Void ir_set_main_sprite(Program* program, IrSpriteId id) noexcept;
SymId ir_class_name(const Program* program, IrClassId id) noexcept;
U32 ir_class_slot_count(const Program* program, IrClassId id) noexcept;
SymId ir_buf_name(const Program* program, IrBufId id) noexcept;
U8 ir_buf_bt(const Program* program, IrBufId id) noexcept;
U8 ir_buf_kind(const Program* program, IrBufId id) noexcept;
U32 ir_buf_size(const Program* program, IrBufId id) noexcept;
Void ir_set_buf_bt(Program* program, IrBufId id, U8 bt) noexcept;
Void ir_set_buf_kind(Program* program, IrBufId id, U8 kind) noexcept;
Void ir_set_buf_size(Program* program, IrBufId id, U32 size) noexcept;
Void ir_set_class_slot_count(Program* program, IrClassId id, U32 count) noexcept;
Void ir_set_slot_sprite(Program* program, IrSlotId id, IrSpriteId sprite) noexcept;
Void ir_set_slot_owner_name(Program* program, IrSlotId id, SymId name) noexcept;
Void ir_set_slot_class(Program* program, IrSlotId id, IrClassId cls) noexcept;
Void ir_set_slot_offset(Program* program, IrSlotId id, U32 offset) noexcept;
SymId ir_param_name(const Program* program, IrParamId id) noexcept;
U8 ir_param_type(const Program* program, IrParamId id) noexcept;
IrClassId ir_param_class(const Program* program, IrParamId id) noexcept;
U8 ir_param_bt(const Program* program, IrParamId id) noexcept;
Void ir_set_param_type(Program* program, IrParamId id, U8 type) noexcept;
Void ir_set_param_class(Program* program, IrParamId id, IrClassId cls) noexcept;
Void ir_set_param_bt(Program* program, IrParamId id, U8 bt) noexcept;
IrSpriteId ir_slot_sprite(const Program* program, IrSlotId id) noexcept;
SymId ir_slot_owner_name(const Program* program, IrSlotId id) noexcept;
SymId ir_slot_name(const Program* program, IrSlotId id) noexcept;
IrClassId ir_slot_class(const Program* program, IrSlotId id) noexcept;
U32 ir_slot_offset(const Program* program, IrSlotId id) noexcept;
U8 ir_slot_type(const Program* program, IrSlotId id) noexcept;
U8 ir_slot_bt(const Program* program, IrSlotId id) noexcept;
I64 ir_slot_init_data(const Program* program, IrSlotId id) noexcept;
U8 ir_slot_init_kind(const Program* program, IrSlotId id) noexcept;
Void ir_set_slot_type(Program* program, IrSlotId id, U8 type) noexcept;
Void ir_set_slot_bt(Program* program, IrSlotId id, U8 bt) noexcept;
Void ir_set_slot_init_data(Program* program, IrSlotId id, I64 data) noexcept;
Void ir_set_slot_init_kind(Program* program, IrSlotId id, U8 kind) noexcept;
IrArgId ir_arg_end(const Program* program) noexcept;
IrParamId ir_param_end(const Program* program) noexcept;
Void ir_stmt_mark(U8* seen, IrStmtId id) noexcept;
Bool ir_stmt_marked(const U8* seen, IrStmtId id) noexcept;
Void ir_atom_mark(U8* seen, IrAtomId id) noexcept;
Bool ir_atom_marked(const U8* seen, IrAtomId id) noexcept;
IrAtomId ir_atom_first(const Program* program) noexcept;
IrStmtId ir_stmt_first(const Program* program) noexcept;
IrRoutineId ir_routine_first(const Program* program) noexcept;
IrSpriteId ir_sprite_first(const Program* program) noexcept;
IrClassId ir_class_first(const Program* program) noexcept;
IrBufId ir_buf_first(const Program* program) noexcept;
IrParamId ir_param_first(const Program* program) noexcept;
IrSlotId ir_slot_first(const Program* program) noexcept;
IrArgId ir_arg_first(const Program* program) noexcept;
IrAtomId ir_next_atom(const Program* program, IrAtomId id) noexcept;
IrStmtId ir_next_stmt(const Program* program, IrStmtId id) noexcept;
IrRoutineId ir_next_routine(const Program* program, IrRoutineId id) noexcept;
IrSpriteId ir_next_sprite(const Program* program, IrSpriteId id) noexcept;
IrClassId ir_next_class(const Program* program, IrClassId id) noexcept;
IrBufId ir_next_buf(const Program* program, IrBufId id) noexcept;
IrParamId ir_next_param(const Program* program, IrParamId id) noexcept;
IrSlotId ir_next_slot(const Program* program, IrSlotId id) noexcept;
IrArgId ir_next_arg(const Program* program, IrArgId id) noexcept;
IrParamId ir_routine_param_first(const Program* program, IrRoutineId routine) noexcept;
IrParamId ir_sprite_param_first(const Program* program, IrSpriteId sprite) noexcept;
IrParamId ir_routine_param_next(const Program* program, IrRoutineId routine, IrParamId id) noexcept;
IrParamId ir_sprite_param_next(const Program* program, IrSpriteId sprite, IrParamId id) noexcept;
IrArgId ir_stmt_arg_first(const Program* program, IrStmtId stmt) noexcept;
IrArgId ir_stmt_arg_next(const Program* program, IrStmtId stmt, IrArgId id) noexcept;
IrArgId ir_stmt_arg_second(const Program* program, IrStmtId stmt) noexcept;
IrParamId ir_param_cursor(const Program* program) noexcept;
IrSlotId ir_slot_cursor(const Program* program) noexcept;
IrArgId ir_arg_cursor(const Program* program) noexcept;
U32 ir_stmt_count(const Program* program) noexcept;
U32 ir_atom_count(const Program* program) noexcept;
U32 ir_slot_count(const Program* program) noexcept;
U32 ir_param_count(const Program* program) noexcept;
U32 ir_sprite_count(const Program* program) noexcept;
U32 ir_routine_count(const Program* program) noexcept;
U32 ir_class_count(const Program* program) noexcept;
U32 ir_buf_count(const Program* program) noexcept;
Void ir_stmt_store(Void* table, U32 bytes, IrStmtId id, const Void* value) noexcept;
Void ir_stmt_load(const Void* table, U32 bytes, IrStmtId id, Void* value) noexcept;
Void ir_atom_store(Void* table, U32 bytes, IrAtomId id, const Void* value) noexcept;
Void ir_atom_load(const Void* table, U32 bytes, IrAtomId id, Void* value) noexcept;
Void ir_slot_store(Void* table, U32 bytes, IrSlotId id, const Void* value) noexcept;
Void ir_slot_load(const Void* table, U32 bytes, IrSlotId id, Void* value) noexcept;
Void ir_sprite_store(Void* table, U32 bytes, IrSpriteId id, const Void* value) noexcept;
Void ir_sprite_load(const Void* table, U32 bytes, IrSpriteId id, Void* value) noexcept;
Void ir_routine_store(Void* table, U32 bytes, IrRoutineId id, const Void* value) noexcept;
Void ir_routine_load(const Void* table, U32 bytes, IrRoutineId id, Void* value) noexcept;
Void ir_param_store(Void* table, U32 bytes, IrParamId id, const Void* value) noexcept;
Void ir_param_load(const Void* table, U32 bytes, IrParamId id, Void* value) noexcept;
Void ir_buf_store(Void* table, U32 bytes, IrBufId id, const Void* value) noexcept;
Void ir_buf_load(const Void* table, U32 bytes, IrBufId id, Void* value) noexcept;
Void ir_class_store(Void* table, U32 bytes, IrClassId id, const Void* value) noexcept;
Void ir_class_load(const Void* table, U32 bytes, IrClassId id, Void* value) noexcept;
U32 ir_slot_key(IrSlotId id) noexcept;
I64 ir_class_word(IrClassId id) noexcept;
IrClassId ir_class_from_word(I64 word) noexcept;
U8 ir_stmt_byte(const U8* table, IrStmtId id) noexcept;
Void ir_stmt_set_byte(U8* table, IrStmtId id, U8 value) noexcept;
U8 ir_slot_byte(const U8* table, IrSlotId id) noexcept;
U8 ir_param_byte(const U8* table, IrParamId id) noexcept;
Void ir_slot_set_byte(U8* table, IrSlotId id, U8 value) noexcept;
Void ir_param_set_byte(U8* table, IrParamId id, U8 value) noexcept;
U8 ir_buf_byte(const U8* table, IrBufId id) noexcept;
Void ir_buf_set_byte(U8* table, IrBufId id, U8 value) noexcept;
U8 ir_sprite_byte(const U8* table, IrSpriteId id) noexcept;
Void ir_sprite_set_byte(U8* table, IrSpriteId id, U8 value) noexcept;
U8 ir_routine_byte(const U8* table, IrRoutineId id) noexcept;
Void ir_routine_set_byte(U8* table, IrRoutineId id, U8 value) noexcept;
Void ir_trace_stmt(IrStmtId* trace, U32 at, IrStmtId id) noexcept;
Bool ir_stmt_has_flag(const Program* program, IrStmtId id, U32 bit) noexcept;
IrParamId ir_sprite_value_param_first(const Program* program, IrSpriteId sprite) noexcept;
IrParamId ir_sprite_value_param_next(const Program* program, IrSpriteId sprite, IrParamId id) noexcept;
IrSlotId ir_sprite_slot_first(const Program* program, IrSpriteId sprite) noexcept;
IrSlotId ir_sprite_slot_next(const Program* program, IrSpriteId sprite, IrSlotId id) noexcept;
Status ir_stmt_bits_init(struct IdBitSet* set, const Program* program) noexcept;
Status ir_atom_bits_init(struct IdBitSet* set, const Program* program) noexcept;
Status ir_slot_bits_init(struct IdBitSet* set, const Program* program) noexcept;
Status ir_param_bits_init(struct IdBitSet* set, const Program* program) noexcept;
Status ir_buf_bits_init(struct IdBitSet* set, const Program* program) noexcept;
Status ir_sprite_bits_init(struct IdBitSet* set, const Program* program) noexcept;
Status ir_routine_bits_init(struct IdBitSet* set, const Program* program) noexcept;
Void ir_stmt_bits_mark(struct IdBitSet* set, IrStmtId id) noexcept;
Bool ir_stmt_bits_marked(const struct IdBitSet* set, IrStmtId id) noexcept;
Void ir_atom_bits_mark(struct IdBitSet* set, IrAtomId id) noexcept;
Bool ir_atom_bits_marked(const struct IdBitSet* set, IrAtomId id) noexcept;
Void ir_slot_bits_mark(struct IdBitSet* set, IrSlotId id) noexcept;
Bool ir_slot_bits_marked(const struct IdBitSet* set, IrSlotId id) noexcept;
Void ir_param_bits_mark(struct IdBitSet* set, IrParamId id) noexcept;
Bool ir_param_bits_marked(const struct IdBitSet* set, IrParamId id) noexcept;
Void ir_buf_bits_mark(struct IdBitSet* set, IrBufId id) noexcept;
Bool ir_buf_bits_marked(const struct IdBitSet* set, IrBufId id) noexcept;
Void ir_sprite_bits_mark(struct IdBitSet* set, IrSpriteId id) noexcept;
Bool ir_sprite_bits_marked(const struct IdBitSet* set, IrSpriteId id) noexcept;
Void ir_routine_bits_mark(struct IdBitSet* set, IrRoutineId id) noexcept;
Bool ir_routine_bits_marked(const struct IdBitSet* set, IrRoutineId id) noexcept;
Status ir_stmt_map_init(struct IdMap* map, const Program* program, U32 elem_size) noexcept;
Status ir_atom_map_init(struct IdMap* map, const Program* program, U32 elem_size) noexcept;
Status ir_slot_map_init(struct IdMap* map, const Program* program, U32 elem_size) noexcept;
Status ir_param_map_init(struct IdMap* map, const Program* program, U32 elem_size) noexcept;
Status ir_buf_map_init(struct IdMap* map, const Program* program, U32 elem_size) noexcept;
Status ir_sprite_map_init(struct IdMap* map, const Program* program, U32 elem_size) noexcept;
Status ir_routine_map_init(struct IdMap* map, const Program* program, U32 elem_size) noexcept;
Void ir_stmt_map_set(struct IdMap* map, IrStmtId id, const Void* value) noexcept;
Void ir_stmt_map_get(const struct IdMap* map, IrStmtId id, Void* value) noexcept;
Void ir_atom_map_set(struct IdMap* map, IrAtomId id, const Void* value) noexcept;
Void ir_atom_map_get(const struct IdMap* map, IrAtomId id, Void* value) noexcept;
Void ir_slot_map_set(struct IdMap* map, IrSlotId id, const Void* value) noexcept;
Void ir_slot_map_get(const struct IdMap* map, IrSlotId id, Void* value) noexcept;
Void ir_param_map_set(struct IdMap* map, IrParamId id, const Void* value) noexcept;
Void ir_param_map_get(const struct IdMap* map, IrParamId id, Void* value) noexcept;
Void ir_buf_map_set(struct IdMap* map, IrBufId id, const Void* value) noexcept;
Void ir_buf_map_get(const struct IdMap* map, IrBufId id, Void* value) noexcept;
Void ir_sprite_map_set(struct IdMap* map, IrSpriteId id, const Void* value) noexcept;
Void ir_sprite_map_get(const struct IdMap* map, IrSpriteId id, Void* value) noexcept;
Void ir_routine_map_set(struct IdMap* map, IrRoutineId id, const Void* value) noexcept;
Void ir_routine_map_get(const struct IdMap* map, IrRoutineId id, Void* value) noexcept;
Status program_truncate(Program* program, U32 stmt_count, U32 arg_count, U32 atom_count) noexcept;
Void program_mark_slots_indexed(Program* program) noexcept;
Bool program_slots_indexed(const Program* program) noexcept;
SymTab* program_syms(const Program* program) noexcept;
Arena* program_arena(const Program* program) noexcept;
U8* program_stmt_bt_col(Program* program) noexcept;

} // namespace pe
