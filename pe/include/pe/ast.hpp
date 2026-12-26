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
inline Bool operator==(AstParamId a, AstParamId b) noexcept { return a.idx == b.idx; }
inline Bool operator!=(AstParamId a, AstParamId b) noexcept { return a.idx != b.idx; }
inline Bool operator==(AstArgId a, AstArgId b) noexcept { return a.idx == b.idx; }
inline Bool operator!=(AstArgId a, AstArgId b) noexcept { return a.idx != b.idx; }
inline AstExprId ast_expr_id(U32 idx) noexcept { return AstExprId{idx}; }
inline AstStmtId ast_stmt_id(U32 idx) noexcept { return AstStmtId{idx}; }
inline AstRoutineId ast_routine_id(U32 idx) noexcept { return AstRoutineId{idx}; }
inline AstSpriteId ast_sprite_id(U32 idx) noexcept { return AstSpriteId{idx}; }
inline AstClassId ast_class_id(U32 idx) noexcept { return AstClassId{idx}; }
inline AstBufId ast_buf_id(U32 idx) noexcept { return AstBufId{idx}; }
inline AstSlotId ast_slot_id(U32 idx) noexcept { return AstSlotId{idx}; }
inline AstParamId ast_param_id(U32 idx) noexcept { return AstParamId{idx}; }
inline AstArgId ast_arg_id(U32 idx) noexcept { return AstArgId{idx}; }
inline Bool ast_expr_live(const Ast* ast, AstExprId id) noexcept { return ast != nullptr && id.idx < ast->expr_count; }
inline Bool ast_stmt_live(const Ast* ast, AstStmtId id) noexcept { return ast != nullptr && id.idx < ast->stmt_count; }
inline Bool ast_routine_live(const Ast* ast, AstRoutineId id) noexcept { return ast != nullptr && id.idx < ast->routine_count; }
inline Bool ast_sprite_live(const Ast* ast, AstSpriteId id) noexcept { return ast != nullptr && id.idx < ast->sprite_count; }
inline Bool ast_routine_over_cap(AstRoutineId id) noexcept { return id.idx >= 256u; }
inline Bool ast_sprite_over_cap(AstSpriteId id) noexcept { return id.idx >= 256u; }
inline Bool ast_class_live(const Ast* ast, AstClassId id) noexcept { return ast != nullptr && id.idx < ast->class_count; }
inline Bool ast_buf_live(const Ast* ast, AstBufId id) noexcept { return ast != nullptr && id.idx < ast->buf_count; }
inline Bool ast_param_live(const Ast* ast, AstParamId id) noexcept { return ast != nullptr && id.idx < ast->param_count; }
inline Bool ast_slot_live(const Ast* ast, AstSlotId id) noexcept { return ast != nullptr && id.idx < ast->slot_count; }
inline Bool ast_arg_live(const Ast* ast, AstArgId id) noexcept { return ast != nullptr && id.idx < ast->arg_count; }
inline AstExprId ast_expr_first() noexcept { return AstExprId{0}; }
inline AstStmtId ast_stmt_first() noexcept { return AstStmtId{0}; }
inline AstRoutineId ast_routine_first() noexcept { return AstRoutineId{0}; }
inline AstSpriteId ast_sprite_first() noexcept { return AstSpriteId{0}; }
inline AstClassId ast_class_first() noexcept { return AstClassId{0}; }
inline AstBufId ast_buf_first() noexcept { return AstBufId{0}; }
inline AstParamId ast_param_first() noexcept { return AstParamId{0}; }
inline AstSlotId ast_slot_first() noexcept { return AstSlotId{0}; }
inline AstArgId ast_arg_first() noexcept { return AstArgId{0}; }
inline AstExprId ast_expr_succ(AstExprId id) noexcept { return AstExprId{id.idx + 1u}; }
inline AstStmtId ast_stmt_succ(AstStmtId id) noexcept { return AstStmtId{id.idx + 1u}; }
inline AstRoutineId ast_routine_succ(AstRoutineId id) noexcept { return AstRoutineId{id.idx + 1u}; }
inline AstSpriteId ast_sprite_succ(AstSpriteId id) noexcept { return AstSpriteId{id.idx + 1u}; }
inline AstClassId ast_class_succ(AstClassId id) noexcept { return AstClassId{id.idx + 1u}; }
inline AstBufId ast_buf_succ(AstBufId id) noexcept { return AstBufId{id.idx + 1u}; }
inline AstParamId ast_param_succ(AstParamId id) noexcept { return AstParamId{id.idx + 1u}; }
inline AstSlotId ast_slot_succ(AstSlotId id) noexcept { return AstSlotId{id.idx + 1u}; }
inline AstArgId ast_arg_succ(AstArgId id) noexcept { return AstArgId{id.idx + 1u}; }
inline AstParamId ast_last_param(const Ast* ast) noexcept { return ast == nullptr || ast->param_count == 0 ? kNoAstParam : AstParamId{ast->param_count - 1u}; }
inline AstSlotId ast_last_slot(const Ast* ast) noexcept { return ast == nullptr || ast->slot_count == 0 ? kNoAstSlot : AstSlotId{ast->slot_count - 1u}; }
inline U8 ast_expr_op(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? ast->expr_op[id.idx] : 0; }
inline U8 ast_expr_kind(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? ast->expr_kind[id.idx] : 0; }
inline U8 ast_expr_type(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? ast->expr_type[id.idx] : 0; }
inline I64 ast_expr_payload(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? ast->expr_payload[id.idx] : 0; }
inline SymId ast_expr_name(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? ast->expr_name[id.idx] : kNoSym; }
inline AstExprId ast_expr_a(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? AstExprId{ast->expr_a[id.idx]} : kNoAstExpr; }
inline AstExprId ast_expr_b(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? AstExprId{ast->expr_b[id.idx]} : kNoAstExpr; }
inline AstExprId ast_expr_select_alt(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? AstExprId{static_cast<U32>(ast->expr_payload[id.idx])} : kNoAstExpr; }
inline AstSlotId ast_expr_slot(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? AstSlotId{static_cast<U32>(ast->expr_payload[id.idx])} : kNoAstSlot; }
inline AstBufId ast_expr_buf(const Ast* ast, AstExprId id) noexcept { return ast_expr_live(ast, id) ? AstBufId{static_cast<U32>(ast->expr_payload[id.idx])} : kNoAstBuf; }
inline Void ast_set_expr_kind(Ast* ast, AstExprId id, U8 kind) noexcept { if (ast_expr_live(ast, id)) ast->expr_kind[id.idx] = kind; }
inline Void ast_set_expr_type(Ast* ast, AstExprId id, U8 type) noexcept { if (ast_expr_live(ast, id)) ast->expr_type[id.idx] = type; }
inline Void ast_set_expr_payload(Ast* ast, AstExprId id, I64 payload) noexcept { if (ast_expr_live(ast, id)) ast->expr_payload[id.idx] = payload; }
inline Void ast_set_expr_name(Ast* ast, AstExprId id, SymId name) noexcept { if (ast_expr_live(ast, id)) ast->expr_name[id.idx] = name; }
inline Void ast_set_expr_a(Ast* ast, AstExprId id, AstExprId a) noexcept { if (ast_expr_live(ast, id)) ast->expr_a[id.idx] = a.idx; }
inline Void ast_set_expr_b(Ast* ast, AstExprId id, AstExprId b) noexcept { if (ast_expr_live(ast, id)) ast->expr_b[id.idx] = b.idx; }
inline Void ast_set_expr_select_alt(Ast* ast, AstExprId id, AstExprId alt) noexcept { if (ast_expr_live(ast, id)) ast->expr_payload[id.idx] = static_cast<I64>(alt.idx); }
inline Void ast_set_expr_slot(Ast* ast, AstExprId id, AstSlotId slot) noexcept { if (ast_expr_live(ast, id)) ast->expr_payload[id.idx] = static_cast<I64>(slot.idx); }
inline Void ast_set_expr_buf(Ast* ast, AstExprId id, AstBufId buf) noexcept { if (ast_expr_live(ast, id)) ast->expr_payload[id.idx] = static_cast<I64>(buf.idx); }
inline U8 ast_stmt_op(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast->stmt_op[id.idx] : 0; }
inline SymId ast_stmt_dst(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast->stmt_dst[id.idx] : kNoSym; }
inline AstSlotId ast_stmt_slot(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstSlotId{ast->stmt_slot[id.idx]} : kNoAstSlot; }
inline AstExprId ast_stmt_a_expr(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstExprId{ast->stmt_a[id.idx]} : kNoAstExpr; }
inline AstExprId ast_stmt_b_expr(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstExprId{ast->stmt_b[id.idx]} : kNoAstExpr; }
inline AstExprId ast_stmt_c_expr(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstExprId{ast->stmt_c[id.idx]} : kNoAstExpr; }
inline AstStmtId ast_stmt_b_stmt(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstStmtId{ast->stmt_b[id.idx]} : kNoAstStmt; }
inline AstStmtId ast_stmt_c_stmt(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstStmtId{ast->stmt_c[id.idx]} : kNoAstStmt; }
inline AstBufId ast_stmt_c_buf(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstBufId{ast->stmt_c[id.idx]} : kNoAstBuf; }
inline AstClassId ast_stmt_c_class(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstClassId{ast->stmt_c[id.idx]} : kNoAstClass; }
inline SymId ast_stmt_sym(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast->stmt_sym[id.idx] : kNoSym; }
inline AstStmtId ast_stmt_next(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstStmtId{ast->stmt_next[id.idx]} : kNoAstStmt; }
inline AstArgId ast_stmt_arg_begin(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? AstArgId{ast->stmt_arg_begin[id.idx]} : kNoAstArg; }
inline U32 ast_stmt_arg_count(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast->stmt_arg_count[id.idx] : 0; }
inline U8 ast_stmt_type(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast->stmt_type[id.idx] : 0; }
inline U8 ast_stmt_bt(const Ast* ast, AstStmtId id) noexcept { return ast_stmt_live(ast, id) ? ast->stmt_bt[id.idx] : 0; }
inline Void ast_set_stmt_dst(Ast* ast, AstStmtId id, SymId dst) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_dst[id.idx] = dst; }
inline Void ast_set_stmt_slot(Ast* ast, AstStmtId id, AstSlotId slot) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_slot[id.idx] = slot.idx; }
inline Void ast_set_stmt_a_expr(Ast* ast, AstStmtId id, AstExprId expr) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_a[id.idx] = expr.idx; }
inline Void ast_set_stmt_b_expr(Ast* ast, AstStmtId id, AstExprId expr) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_b[id.idx] = expr.idx; }
inline Void ast_set_stmt_c_expr(Ast* ast, AstStmtId id, AstExprId expr) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_c[id.idx] = expr.idx; }
inline Void ast_set_stmt_b_stmt(Ast* ast, AstStmtId id, AstStmtId next) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_b[id.idx] = next.idx; }
inline Void ast_set_stmt_c_stmt(Ast* ast, AstStmtId id, AstStmtId next) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_c[id.idx] = next.idx; }
inline Void ast_set_stmt_c_buf(Ast* ast, AstStmtId id, AstBufId buf) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_c[id.idx] = buf.idx; }
inline Void ast_set_stmt_c_class(Ast* ast, AstStmtId id, AstClassId cls) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_c[id.idx] = cls.idx; }
inline Void ast_set_stmt_sym(Ast* ast, AstStmtId id, SymId name) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_sym[id.idx] = name; }
inline Void ast_set_stmt_next(Ast* ast, AstStmtId id, AstStmtId next) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_next[id.idx] = next.idx; }
inline Void ast_set_stmt_arg_begin(Ast* ast, AstStmtId id, AstArgId begin) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_arg_begin[id.idx] = begin.idx; }
inline Void ast_set_stmt_arg_count(Ast* ast, AstStmtId id, U32 count) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_arg_count[id.idx] = count; }
inline Void ast_set_stmt_type(Ast* ast, AstStmtId id, U8 type) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_type[id.idx] = type; }
inline Void ast_set_stmt_bt(Ast* ast, AstStmtId id, U8 bt) noexcept { if (ast_stmt_live(ast, id)) ast->stmt_bt[id.idx] = bt; }
inline AstExprId ast_arg_expr(const Ast* ast, AstArgId id) noexcept { return ast_arg_live(ast, id) ? AstExprId{ast->arg_expr[id.idx]} : kNoAstExpr; }
inline SymId ast_arg_pred(const Ast* ast, AstArgId id) noexcept { return ast_arg_live(ast, id) ? ast->arg_pred[id.idx] : kNoSym; }
inline AstArgId ast_arg_at(AstArgId begin, U32 i) noexcept { return AstArgId{begin.idx + i}; }
inline SymId ast_routine_name(const Ast* ast, AstRoutineId id) noexcept { return ast_routine_live(ast, id) ? ast->routine_name[id.idx] : kNoSym; }
inline AstParamId ast_routine_param_begin(const Ast* ast, AstRoutineId id) noexcept { return ast_routine_live(ast, id) ? AstParamId{ast->routine_param_begin[id.idx]} : kNoAstParam; }
inline U32 ast_routine_param_count(const Ast* ast, AstRoutineId id) noexcept { return ast_routine_live(ast, id) ? ast->routine_param_count[id.idx] : 0; }
inline AstStmtId ast_routine_entry(const Ast* ast, AstRoutineId id) noexcept { return ast_routine_live(ast, id) ? AstStmtId{ast->routine_entry[id.idx]} : kNoAstStmt; }
inline U8 ast_routine_result(const Ast* ast, AstRoutineId id) noexcept { return ast_routine_live(ast, id) ? ast->routine_result[id.idx] : 0; }
inline Void ast_set_routine_result(Ast* ast, AstRoutineId id, U8 result) noexcept { if (ast_routine_live(ast, id)) ast->routine_result[id.idx] = result; }
inline Void ast_set_routine_param_begin(Ast* ast, AstRoutineId id, AstParamId begin) noexcept { if (ast_routine_live(ast, id)) ast->routine_param_begin[id.idx] = begin.idx; }
inline Void ast_set_routine_entry(Ast* ast, AstRoutineId id, AstStmtId entry) noexcept { if (ast_routine_live(ast, id)) ast->routine_entry[id.idx] = entry.idx; }
inline SymId ast_sprite_name(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? ast->sprite_name[id.idx] : kNoSym; }
inline AstParamId ast_sprite_param_begin(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? AstParamId{ast->sprite_param_begin[id.idx]} : kNoAstParam; }
inline U32 ast_sprite_param_count(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? ast->sprite_param_count[id.idx] : 0; }
inline AstSlotId ast_sprite_slot_begin(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? AstSlotId{ast->sprite_slot_begin[id.idx]} : kNoAstSlot; }
inline U32 ast_sprite_slot_count(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? ast->sprite_slot_count[id.idx] : 0; }
inline AstStmtId ast_sprite_entry(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? AstStmtId{ast->sprite_entry[id.idx]} : kNoAstStmt; }
inline AstClassId ast_sprite_class(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? AstClassId{ast->sprite_class[id.idx]} : kNoAstClass; }
inline SymId ast_sprite_class_name(const Ast* ast, AstSpriteId id) noexcept { return ast_sprite_live(ast, id) ? ast->sprite_class_name[id.idx] : kNoSym; }
inline AstSpriteId ast_main_sprite(const Ast* ast) noexcept { return ast == nullptr ? kNoAstSprite : AstSpriteId{ast->main_sprite}; }
inline Void ast_set_sprite_class_name(Ast* ast, AstSpriteId id, SymId name) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_class_name[id.idx] = name; }
inline Void ast_set_sprite_param_begin(Ast* ast, AstSpriteId id, AstParamId begin) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_param_begin[id.idx] = begin.idx; }
inline Void ast_add_sprite_param(Ast* ast, AstSpriteId id) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_param_count[id.idx] += 1; }
inline Void ast_add_routine_param(Ast* ast, AstRoutineId id) noexcept { if (ast_routine_live(ast, id)) ast->routine_param_count[id.idx] += 1; }
inline Void ast_set_sprite_entry(Ast* ast, AstSpriteId id, AstStmtId entry) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_entry[id.idx] = entry.idx; }
inline Void ast_set_sprite_class(Ast* ast, AstSpriteId id, AstClassId cls) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_class[id.idx] = cls.idx; }
inline Void ast_set_sprite_slot_begin(Ast* ast, AstSpriteId id, AstSlotId begin) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_slot_begin[id.idx] = begin.idx; }
inline Void ast_set_sprite_slot_count(Ast* ast, AstSpriteId id, U32 count) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_slot_count[id.idx] = count; }
inline Void ast_add_sprite_slot(Ast* ast, AstSpriteId id) noexcept { if (ast_sprite_live(ast, id)) ast->sprite_slot_count[id.idx] += 1; }
inline Void ast_set_main_sprite(Ast* ast, AstSpriteId id) noexcept { if (ast != nullptr) ast->main_sprite = id.idx; }
inline SymId ast_class_name(const Ast* ast, AstClassId id) noexcept { return ast_class_live(ast, id) ? ast->class_name[id.idx] : kNoSym; }
inline U32 ast_class_slot_count(const Ast* ast, AstClassId id) noexcept { return ast_class_live(ast, id) ? ast->class_slot_count[id.idx] : 0; }
inline SymId ast_buf_name(const Ast* ast, AstBufId id) noexcept { return ast_buf_live(ast, id) ? ast->buf_name[id.idx] : kNoSym; }
inline U8 ast_buf_bt(const Ast* ast, AstBufId id) noexcept { return ast_buf_live(ast, id) ? ast->buf_bt[id.idx] : 0; }
inline U8 ast_buf_kind(const Ast* ast, AstBufId id) noexcept { return ast_buf_live(ast, id) ? ast->buf_kind[id.idx] : 0; }
inline U32 ast_buf_size(const Ast* ast, AstBufId id) noexcept { return ast_buf_live(ast, id) ? ast->buf_size[id.idx] : 0; }
inline Void ast_set_buf_bt(Ast* ast, AstBufId id, U8 bt) noexcept { if (ast_buf_live(ast, id)) ast->buf_bt[id.idx] = bt; }
inline Void ast_set_buf_kind(Ast* ast, AstBufId id, U8 kind) noexcept { if (ast_buf_live(ast, id)) ast->buf_kind[id.idx] = kind; }
inline Void ast_set_buf_size(Ast* ast, AstBufId id, U32 size) noexcept { if (ast_buf_live(ast, id)) ast->buf_size[id.idx] = size; }
inline SymId ast_param_name(const Ast* ast, AstParamId id) noexcept { return ast_param_live(ast, id) ? ast->param_name[id.idx] : kNoSym; }
inline U8 ast_param_type(const Ast* ast, AstParamId id) noexcept { return ast_param_live(ast, id) ? ast->param_type[id.idx] : 0; }
inline AstClassId ast_param_class(const Ast* ast, AstParamId id) noexcept { return ast_param_live(ast, id) ? AstClassId{ast->param_class[id.idx]} : kNoAstClass; }
inline SymId ast_param_class_name(const Ast* ast, AstParamId id) noexcept { return ast_param_live(ast, id) ? ast->param_class_name[id.idx] : kNoSym; }
inline U8 ast_param_bt(const Ast* ast, AstParamId id) noexcept { return ast_param_live(ast, id) ? ast->param_bt[id.idx] : 0; }
inline AstParamId ast_param_at(AstParamId begin, U32 i) noexcept { return AstParamId{begin.idx + i}; }
inline Void ast_set_param_type(Ast* ast, AstParamId id, U8 type) noexcept { if (ast_param_live(ast, id)) ast->param_type[id.idx] = type; }
inline Void ast_set_param_class(Ast* ast, AstParamId id, AstClassId cls) noexcept { if (ast_param_live(ast, id)) ast->param_class[id.idx] = cls.idx; }
inline Void ast_set_param_class_name(Ast* ast, AstParamId id, SymId name) noexcept { if (ast_param_live(ast, id)) ast->param_class_name[id.idx] = name; }
inline Void ast_set_param_bt(Ast* ast, AstParamId id, U8 bt) noexcept { if (ast_param_live(ast, id)) ast->param_bt[id.idx] = bt; }
inline AstSpriteId ast_slot_sprite(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? AstSpriteId{ast->slot_sprite[id.idx]} : kNoAstSprite; }
inline SymId ast_slot_owner_name(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? ast->slot_owner_name[id.idx] : kNoSym; }
inline SymId ast_slot_name(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? ast->slot_name[id.idx] : kNoSym; }
inline AstClassId ast_slot_class(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? AstClassId{ast->slot_class[id.idx]} : kNoAstClass; }
inline U32 ast_slot_offset(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? ast->slot_offset[id.idx] : 0; }
inline U8 ast_slot_type(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? ast->slot_type[id.idx] : 0; }
inline U8 ast_slot_bt(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? ast->slot_bt[id.idx] : 0; }
inline I64 ast_slot_init_data(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? ast->slot_init_data[id.idx] : 0; }
inline U8 ast_slot_init_kind(const Ast* ast, AstSlotId id) noexcept { return ast_slot_live(ast, id) ? ast->slot_init_kind[id.idx] : 0; }
inline Void ast_set_slot_sprite(Ast* ast, AstSlotId id, AstSpriteId sprite) noexcept { if (ast_slot_live(ast, id)) ast->slot_sprite[id.idx] = sprite.idx; }
inline Void ast_set_slot_type(Ast* ast, AstSlotId id, U8 type) noexcept { if (ast_slot_live(ast, id)) ast->slot_type[id.idx] = type; }
inline Void ast_set_slot_bt(Ast* ast, AstSlotId id, U8 bt) noexcept { if (ast_slot_live(ast, id)) ast->slot_bt[id.idx] = bt; }
inline Void ast_set_slot_init_data(Ast* ast, AstSlotId id, I64 data) noexcept { if (ast_slot_live(ast, id)) ast->slot_init_data[id.idx] = data; }
inline Void ast_set_slot_init_kind(Ast* ast, AstSlotId id, U8 kind) noexcept { if (ast_slot_live(ast, id)) ast->slot_init_kind[id.idx] = kind; }
inline AstArgId ast_arg_end(const Ast* ast) noexcept { return ast == nullptr ? kNoAstArg : AstArgId{ast->arg_count}; }
inline AstParamId ast_param_end(const Ast* ast) noexcept { return ast == nullptr ? kNoAstParam : AstParamId{ast->param_count}; }
inline AstStmtId ast_stmt_end_id(const Ast* ast) noexcept { return ast == nullptr ? kNoAstStmt : AstStmtId{ast->stmt_count}; }
inline Void ast_stmt_mark(U8* seen, AstStmtId id) noexcept { if (seen != nullptr && !ast_stmt_none(id)) seen[id.idx] = 1; }
inline Bool ast_stmt_marked(const U8* seen, AstStmtId id) noexcept { return seen != nullptr && !ast_stmt_none(id) && seen[id.idx] != 0; }
inline Void ast_expr_mark(U8* seen, AstExprId id) noexcept { if (seen != nullptr && !ast_expr_none(id)) seen[id.idx] = 1; }
inline Bool ast_expr_marked(const U8* seen, AstExprId id) noexcept { return seen != nullptr && !ast_expr_none(id) && seen[id.idx] != 0; }

} // namespace pe
