#pragma once

#include "pe/mem.hpp"
#include "pe/parse.hpp"
#include "pe/sym.hpp"
#include "pe/types.hpp"

namespace pe {

struct ScopeGraph;

struct AstExprId {
    U32 idx;
};

struct AstStmtId {
    U32 idx;
};

struct AstRoutineId {
    U32 idx;
};

struct AstSpriteId {
    U32 idx;
};

struct AstClassId {
    U32 idx;
};

struct AstBufId {
    U32 idx;
};

struct AstParamId {
    U32 idx;
};

struct AstSlotId {
    U32 idx;
};

struct AstArgId {
    U32 idx;
};

enum class ExprOp : U8 { Int = 0, Float = 1, Bool = 2, Local = 3, Slot = 4, Add = 5, Sub = 6, Mul = 7, Eq = 8, Lt = 9, Div = 10, Mod = 11, Ne = 12, Gt = 13, Le = 14, Ge = 15, Shl = 16, Shr = 17, BitAnd = 18, BitXor = 19, BitOr = 20, LogAnd = 21, LogOr = 22, Neg = 23, Not = 24, BitNot = 25, Pos = 26, Select = 27, Cast = 28, Sizeof = 29, Comma = 30, Buf = 31 };

inline Bool expr_is_bin(U8 op) noexcept {
    return op == static_cast<U8>(ExprOp::Add) || op == static_cast<U8>(ExprOp::Sub) || op == static_cast<U8>(ExprOp::Mul) || op == static_cast<U8>(ExprOp::Div) || op == static_cast<U8>(ExprOp::Mod) || op == static_cast<U8>(ExprOp::Eq) || op == static_cast<U8>(ExprOp::Ne) || op == static_cast<U8>(ExprOp::Lt) || op == static_cast<U8>(ExprOp::Gt) || op == static_cast<U8>(ExprOp::Le) || op == static_cast<U8>(ExprOp::Ge) || op == static_cast<U8>(ExprOp::Shl) || op == static_cast<U8>(ExprOp::Shr) || op == static_cast<U8>(ExprOp::BitAnd) || op == static_cast<U8>(ExprOp::BitXor) || op == static_cast<U8>(ExprOp::BitOr) || op == static_cast<U8>(ExprOp::LogAnd) || op == static_cast<U8>(ExprOp::LogOr);
}

inline Bool expr_is_unary(U8 op) noexcept {
    return op == static_cast<U8>(ExprOp::Neg) || op == static_cast<U8>(ExprOp::Not) || op == static_cast<U8>(ExprOp::BitNot) || op == static_cast<U8>(ExprOp::Pos);
}

inline Bool expr_is_cast(U8 op) noexcept { return op == static_cast<U8>(ExprOp::Cast); }

inline Bool expr_is_sizeof(U8 op) noexcept { return op == static_cast<U8>(ExprOp::Sizeof); }

inline Bool expr_is_comma(U8 op) noexcept { return op == static_cast<U8>(ExprOp::Comma); }

enum class AstStmtOp : U8 {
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

enum class AstUnitKind : U8 { Routine = 0, Sprite = 1 };

enum class AstValKind : U8 { Int = 0, Bool = 1, Frame = 2, Addr = 3, I8 = 4, I16 = 5, I32 = 6, U8 = 7, U16 = 8, U32 = 9, U64 = 10, F16 = 11, F32 = 12, F64 = 13, BufDesc = 14, I64 = 0 };

enum class AstType : U8 { Int = 0, Bool = 1, Frame = 2, Addr = 3, I8 = 4, I16 = 5, I32 = 6, U8 = 7, U16 = 8, U32 = 9, U64 = 10, F16 = 11, F32 = 12, F64 = 13, Buffer = 14, I64 = 0 };

enum class AstBindTime : U8 { Infer = 0, Static = 1, Dynamic = 2 };

enum class AstBufKind : U8 { Explicit = 0, Lazy = 1, Fixed = 2 };

struct Ast {
    Arena* arena;
    SymTab* syms;
    ScopeGraph* names;

    U32 expr_count;
    U32 expr_cap;
    U8* expr_op;
    U8* expr_kind;
    U8* expr_type;
    I64* expr_payload;
    SymId* expr_name;
    U32* expr_a;
    U32* expr_b;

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

    U32 arg_count;
    U32 arg_cap;
    U32* arg_expr;
    SymId* arg_pred;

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
    U32* sprite_class;
    SymId* sprite_class_name;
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
    SymId* param_class_name;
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
};

Status ast_init(Ast* ast, Arena* arena, SymTab* syms) noexcept;
AstExprId ast_add_expr(Ast* ast, ExprOp op, I64 payload) noexcept;
AstExprId ast_add_local(Ast* ast, SymId name) noexcept;
AstStmtId ast_add_stmt(Ast* ast, AstStmtOp op) noexcept;
Status ast_add_arg(Ast* ast, AstExprId expr, SymId pred) noexcept;
AstRoutineId ast_add_routine(Ast* ast, SymId name) noexcept;
AstSpriteId ast_add_sprite(Ast* ast, SymId name) noexcept;
AstClassId ast_add_class(Ast* ast, SymId name) noexcept;
AstBufId ast_add_buf(Ast* ast, SymId name) noexcept;
Status ast_add_param(Ast* ast, SymId name) noexcept;
Status ast_add_slot(Ast* ast, SymId sprite, SymId var_name) noexcept;
Status ast_layout_classes(Ast* ast) noexcept;
AstRoutineId ast_find_routine(const Ast* ast, SymId name) noexcept;
AstSpriteId ast_find_sprite(const Ast* ast, SymId name) noexcept;
AstClassId ast_find_class(const Ast* ast, SymId name) noexcept;
AstBufId ast_find_buf(const Ast* ast, SymId name) noexcept;
AstSlotId ast_find_slot(const Ast* ast, SymId sprite_name, SymId var_name) noexcept;
Status ast_typecheck(Ast* ast, ParseError* error) noexcept;
inline constexpr AstExprId kNoAstExpr{kNone};
inline constexpr AstStmtId kNoAstStmt{kNone};
inline constexpr AstRoutineId kNoAstRoutine{kNone};
inline constexpr AstSpriteId kNoAstSprite{kNone};
inline constexpr AstClassId kNoAstClass{kNone};
inline constexpr AstBufId kNoAstBuf{kNone};
inline constexpr AstParamId kNoAstParam{kNone};
inline constexpr AstSlotId kNoAstSlot{kNone};
inline constexpr AstArgId kNoAstArg{kNone};
inline Bool ast_expr_none(AstExprId id) noexcept { return id.idx == kNone; }
inline Bool ast_stmt_none(AstStmtId id) noexcept { return id.idx == kNone; }
inline Bool ast_routine_none(AstRoutineId id) noexcept { return id.idx == kNone; }
inline Bool ast_sprite_none(AstSpriteId id) noexcept { return id.idx == kNone; }
inline Bool ast_class_none(AstClassId id) noexcept { return id.idx == kNone; }
inline Bool ast_buf_none(AstBufId id) noexcept { return id.idx == kNone; }
inline Bool ast_slot_none(AstSlotId id) noexcept { return id.idx == kNone; }
inline Bool operator==(AstExprId a, AstExprId b) noexcept { return a.idx == b.idx; }
inline Bool operator!=(AstExprId a, AstExprId b) noexcept { return a.idx != b.idx; }
inline Bool operator==(AstStmtId a, AstStmtId b) noexcept { return a.idx == b.idx; }
inline Bool operator!=(AstStmtId a, AstStmtId b) noexcept { return a.idx != b.idx; }
inline Bool operator==(AstRoutineId a, AstRoutineId b) noexcept { return a.idx == b.idx; }
inline Bool operator!=(AstRoutineId a, AstRoutineId b) noexcept { return a.idx != b.idx; }
inline Bool operator==(AstSpriteId a, AstSpriteId b) noexcept { return a.idx == b.idx; }
inline Bool operator!=(AstSpriteId a, AstSpriteId b) noexcept { return a.idx != b.idx; }
inline Bool operator==(AstClassId a, AstClassId b) noexcept { return a.idx == b.idx; }
inline Bool operator!=(AstClassId a, AstClassId b) noexcept { return a.idx != b.idx; }
inline Bool operator==(AstBufId a, AstBufId b) noexcept { return a.idx == b.idx; }
inline Bool operator!=(AstBufId a, AstBufId b) noexcept { return a.idx != b.idx; }
inline Bool operator==(AstSlotId a, AstSlotId b) noexcept { return a.idx == b.idx; }
inline Bool operator!=(AstSlotId a, AstSlotId b) noexcept { return a.idx != b.idx; }
inline AstExprId ast_expr_id(U32 idx) noexcept { return AstExprId{idx}; }
inline AstStmtId ast_stmt_id(U32 idx) noexcept { return AstStmtId{idx}; }
inline AstRoutineId ast_routine_id(U32 idx) noexcept { return AstRoutineId{idx}; }
inline AstSpriteId ast_sprite_id(U32 idx) noexcept { return AstSpriteId{idx}; }
inline AstClassId ast_class_id(U32 idx) noexcept { return AstClassId{idx}; }
inline AstBufId ast_buf_id(U32 idx) noexcept { return AstBufId{idx}; }
inline AstSlotId ast_slot_id(U32 idx) noexcept { return AstSlotId{idx}; }

} // namespace pe
