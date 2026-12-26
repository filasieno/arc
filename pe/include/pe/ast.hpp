#pragma once

#include "pe/id.hpp"
#include "pe/mem.hpp"
#include "pe/parse.hpp"
#include "pe/sym.hpp"
#include "pe/types.hpp"

namespace pe {

struct ScopeGraph;
struct ArcState;

struct AstExprId {
private:
    U32 idx;
    constexpr explicit AstExprId(U32 v) : idx(v) {}
    friend U32 ast_expr_idx(AstExprId id) noexcept;
    friend AstExprId ast_expr_from_idx(U32 idx) noexcept;
public:
    constexpr AstExprId() : idx(id_none()) {}
};

struct AstStmtId {
private:
    U32 idx;
    constexpr explicit AstStmtId(U32 v) : idx(v) {}
    friend U32 ast_stmt_idx(AstStmtId id) noexcept;
    friend AstStmtId ast_stmt_from_idx(U32 idx) noexcept;
public:
    constexpr AstStmtId() : idx(id_none()) {}
};

struct AstRoutineId {
private:
    U32 idx;
    constexpr explicit AstRoutineId(U32 v) : idx(v) {}
    friend U32 ast_routine_idx(AstRoutineId id) noexcept;
    friend AstRoutineId ast_routine_from_idx(U32 idx) noexcept;
public:
    constexpr AstRoutineId() : idx(id_none()) {}
};

struct AstSpriteId {
private:
    U32 idx;
    constexpr explicit AstSpriteId(U32 v) : idx(v) {}
    friend U32 ast_sprite_idx(AstSpriteId id) noexcept;
    friend AstSpriteId ast_sprite_from_idx(U32 idx) noexcept;
public:
    constexpr AstSpriteId() : idx(id_none()) {}
};

struct AstClassId {
private:
    U32 idx;
    constexpr explicit AstClassId(U32 v) : idx(v) {}
    friend U32 ast_class_idx(AstClassId id) noexcept;
    friend AstClassId ast_class_from_idx(U32 idx) noexcept;
public:
    constexpr AstClassId() : idx(id_none()) {}
};

struct AstBufId {
private:
    U32 idx;
    constexpr explicit AstBufId(U32 v) : idx(v) {}
    friend U32 ast_buf_idx(AstBufId id) noexcept;
    friend AstBufId ast_buf_from_idx(U32 idx) noexcept;
public:
    constexpr AstBufId() : idx(id_none()) {}
};

struct AstParamId {
private:
    U32 idx;
    constexpr explicit AstParamId(U32 v) : idx(v) {}
    friend U32 ast_param_idx(AstParamId id) noexcept;
    friend AstParamId ast_param_from_idx(U32 idx) noexcept;
public:
    constexpr AstParamId() : idx(id_none()) {}
};

struct AstSlotId {
private:
    U32 idx;
    constexpr explicit AstSlotId(U32 v) : idx(v) {}
    friend U32 ast_slot_idx(AstSlotId id) noexcept;
    friend AstSlotId ast_slot_from_idx(U32 idx) noexcept;
public:
    constexpr AstSlotId() : idx(id_none()) {}
};

struct AstArgId {
private:
    U32 idx;
    constexpr explicit AstArgId(U32 v) : idx(v) {}
    friend U32 ast_arg_idx(AstArgId id) noexcept;
    friend AstArgId ast_arg_from_idx(U32 idx) noexcept;
public:
    constexpr AstArgId() : idx(id_none()) {}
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

enum class Tok : U8 {
    End = 0, Ident, Int, Float, LParen, RParen, LBrace, RBrace, Comma, Semi, Eq, Plus, Minus, Star, Lt, Dot,
    Slash, Percent, Bang, Tilde, Amp, Pipe, Caret, EqEq, Ne, Le, Ge, Gt, Shl, Shr, AndAnd, OrOr, Question,
    Routine, Sprite, Stream, Var, Let, If, Then, Else, Tail, Return, Halt, Frame, Alloc, Class,
    KwInt, KwBool, KwAddr, KwI8, KwI16, KwI32, KwI64, KwU8, KwU16, KwU32, KwU64, KwF16, KwF32, KwF64,
    True, False, Label, Jmp, Br, Phi, Load, Store, Static, Dynamic, Colon, Sizeof,
    Buffer, Free, Realloc, Lazy, Fixed
};

struct AstOpPrec {
    Tok tok;
    U8 left_bp;
    U8 right_bp;
    ExprOp op;
};

struct AstKeyword {
    const Char* text;
    Tok tok;
};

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

    AstOpPrec prec[20];
    U32 prec_count;
    AstKeyword keyword[48];
    U32 keyword_count;
};

Status ast_init(Ast* ast, Arena* arena, SymTab* syms) noexcept;
AstExprId ast_add_expr(Ast* ast, ExprOp op, I64 payload) noexcept;
AstExprId ast_add_local(Ast* ast, SymId name) noexcept;
AstStmtId ast_add_stmt(Ast* ast, AstStmtOp op) noexcept;
AstArgId ast_add_arg(Ast* ast, AstExprId expr, SymId pred) noexcept;
AstRoutineId ast_add_routine(Ast* ast, SymId name) noexcept;
AstSpriteId ast_add_sprite(Ast* ast, SymId name) noexcept;
AstClassId ast_add_class(Ast* ast, SymId name) noexcept;
AstBufId ast_add_buf(Ast* ast, SymId name) noexcept;
AstParamId ast_add_param(Ast* ast, SymId name) noexcept;
AstSlotId ast_add_slot(Ast* ast, SymId sprite, SymId var_name) noexcept;
Status ast_layout_classes(ArcState* st, Ast* ast) noexcept;
AstRoutineId ast_find_routine(const Ast* ast, SymId name) noexcept;
AstSpriteId ast_find_sprite(const Ast* ast, SymId name) noexcept;
AstClassId ast_find_class(const Ast* ast, SymId name) noexcept;
AstBufId ast_find_buf(const Ast* ast, SymId name) noexcept;
AstSlotId ast_find_slot(const Ast* ast, SymId sprite_name, SymId var_name) noexcept;
Status ast_typecheck(ArcState* st, ParseError* error) noexcept;
Bool ast_expr_none(AstExprId id) noexcept;
Bool ast_stmt_none(AstStmtId id) noexcept;
Bool ast_routine_none(AstRoutineId id) noexcept;
Bool ast_sprite_none(AstSpriteId id) noexcept;
Bool ast_class_none(AstClassId id) noexcept;
Bool ast_buf_none(AstBufId id) noexcept;
Bool ast_slot_none(AstSlotId id) noexcept;
Bool operator==(AstExprId a, AstExprId b) noexcept;
Bool operator!=(AstExprId a, AstExprId b) noexcept;
Bool operator==(AstStmtId a, AstStmtId b) noexcept;
Bool operator!=(AstStmtId a, AstStmtId b) noexcept;
Bool operator==(AstRoutineId a, AstRoutineId b) noexcept;
Bool operator!=(AstRoutineId a, AstRoutineId b) noexcept;
Bool operator==(AstSpriteId a, AstSpriteId b) noexcept;
Bool operator!=(AstSpriteId a, AstSpriteId b) noexcept;
Bool operator==(AstClassId a, AstClassId b) noexcept;
Bool operator!=(AstClassId a, AstClassId b) noexcept;
Bool operator==(AstBufId a, AstBufId b) noexcept;
Bool operator!=(AstBufId a, AstBufId b) noexcept;
Bool operator==(AstSlotId a, AstSlotId b) noexcept;
Bool operator!=(AstSlotId a, AstSlotId b) noexcept;
Bool operator==(AstParamId a, AstParamId b) noexcept;
Bool operator!=(AstParamId a, AstParamId b) noexcept;
Bool operator==(AstArgId a, AstArgId b) noexcept;
Bool operator!=(AstArgId a, AstArgId b) noexcept;
Bool ast_expr_live(const Ast* ast, AstExprId id) noexcept;
Bool ast_stmt_live(const Ast* ast, AstStmtId id) noexcept;
Bool ast_routine_live(const Ast* ast, AstRoutineId id) noexcept;
Bool ast_sprite_live(const Ast* ast, AstSpriteId id) noexcept;
Bool ast_class_live(const Ast* ast, AstClassId id) noexcept;
Bool ast_buf_live(const Ast* ast, AstBufId id) noexcept;
Bool ast_param_live(const Ast* ast, AstParamId id) noexcept;
Bool ast_slot_live(const Ast* ast, AstSlotId id) noexcept;
Bool ast_arg_live(const Ast* ast, AstArgId id) noexcept;
AstParamId ast_last_param(const Ast* ast) noexcept;
AstSlotId ast_last_slot(const Ast* ast) noexcept;
U8 ast_expr_op(const Ast* ast, AstExprId id) noexcept;
U8 ast_expr_kind(const Ast* ast, AstExprId id) noexcept;
U8 ast_expr_type(const Ast* ast, AstExprId id) noexcept;
I64 ast_expr_payload(const Ast* ast, AstExprId id) noexcept;
SymId ast_expr_name(const Ast* ast, AstExprId id) noexcept;
AstExprId ast_expr_a(const Ast* ast, AstExprId id) noexcept;
AstExprId ast_expr_b(const Ast* ast, AstExprId id) noexcept;
AstExprId ast_expr_select_alt(const Ast* ast, AstExprId id) noexcept;
AstSlotId ast_expr_slot(const Ast* ast, AstExprId id) noexcept;
AstBufId ast_expr_buf(const Ast* ast, AstExprId id) noexcept;
Void ast_set_expr_kind(Ast* ast, AstExprId id, U8 kind) noexcept;
Void ast_set_expr_type(Ast* ast, AstExprId id, U8 type) noexcept;
Void ast_set_expr_payload(Ast* ast, AstExprId id, I64 payload) noexcept;
Void ast_set_expr_name(Ast* ast, AstExprId id, SymId name) noexcept;
Void ast_set_expr_a(Ast* ast, AstExprId id, AstExprId a) noexcept;
Void ast_set_expr_b(Ast* ast, AstExprId id, AstExprId b) noexcept;
Void ast_set_expr_select_alt(Ast* ast, AstExprId id, AstExprId alt) noexcept;
Void ast_set_expr_slot(Ast* ast, AstExprId id, AstSlotId slot) noexcept;
Void ast_set_expr_buf(Ast* ast, AstExprId id, AstBufId buf) noexcept;
U8 ast_stmt_op(const Ast* ast, AstStmtId id) noexcept;
SymId ast_stmt_dst(const Ast* ast, AstStmtId id) noexcept;
AstSlotId ast_stmt_slot(const Ast* ast, AstStmtId id) noexcept;
AstExprId ast_stmt_a_expr(const Ast* ast, AstStmtId id) noexcept;
AstExprId ast_stmt_b_expr(const Ast* ast, AstStmtId id) noexcept;
AstExprId ast_stmt_c_expr(const Ast* ast, AstStmtId id) noexcept;
AstStmtId ast_stmt_b_stmt(const Ast* ast, AstStmtId id) noexcept;
AstStmtId ast_stmt_c_stmt(const Ast* ast, AstStmtId id) noexcept;
AstBufId ast_stmt_c_buf(const Ast* ast, AstStmtId id) noexcept;
AstClassId ast_stmt_c_class(const Ast* ast, AstStmtId id) noexcept;
SymId ast_stmt_sym(const Ast* ast, AstStmtId id) noexcept;
AstStmtId ast_stmt_next(const Ast* ast, AstStmtId id) noexcept;
AstArgId ast_stmt_arg_begin(const Ast* ast, AstStmtId id) noexcept;
U32 ast_stmt_arg_count(const Ast* ast, AstStmtId id) noexcept;
U8 ast_stmt_type(const Ast* ast, AstStmtId id) noexcept;
U8 ast_stmt_bt(const Ast* ast, AstStmtId id) noexcept;
Void ast_set_stmt_dst(Ast* ast, AstStmtId id, SymId dst) noexcept;
Void ast_set_stmt_slot(Ast* ast, AstStmtId id, AstSlotId slot) noexcept;
Void ast_set_stmt_a_expr(Ast* ast, AstStmtId id, AstExprId expr) noexcept;
Void ast_set_stmt_b_expr(Ast* ast, AstStmtId id, AstExprId expr) noexcept;
Void ast_set_stmt_c_expr(Ast* ast, AstStmtId id, AstExprId expr) noexcept;
Void ast_set_stmt_b_stmt(Ast* ast, AstStmtId id, AstStmtId next) noexcept;
Void ast_set_stmt_c_stmt(Ast* ast, AstStmtId id, AstStmtId next) noexcept;
Void ast_set_stmt_c_buf(Ast* ast, AstStmtId id, AstBufId buf) noexcept;
Void ast_set_stmt_c_class(Ast* ast, AstStmtId id, AstClassId cls) noexcept;
Void ast_set_stmt_sym(Ast* ast, AstStmtId id, SymId name) noexcept;
Void ast_set_stmt_next(Ast* ast, AstStmtId id, AstStmtId next) noexcept;
Void ast_set_stmt_arg_begin(Ast* ast, AstStmtId id, AstArgId begin) noexcept;
Void ast_set_stmt_arg_count(Ast* ast, AstStmtId id, U32 count) noexcept;
Void ast_set_stmt_type(Ast* ast, AstStmtId id, U8 type) noexcept;
Void ast_set_stmt_bt(Ast* ast, AstStmtId id, U8 bt) noexcept;
AstExprId ast_arg_expr(const Ast* ast, AstArgId id) noexcept;
SymId ast_arg_pred(const Ast* ast, AstArgId id) noexcept;
SymId ast_routine_name(const Ast* ast, AstRoutineId id) noexcept;
AstParamId ast_routine_param_begin(const Ast* ast, AstRoutineId id) noexcept;
U32 ast_routine_param_count(const Ast* ast, AstRoutineId id) noexcept;
AstStmtId ast_routine_entry(const Ast* ast, AstRoutineId id) noexcept;
U8 ast_routine_result(const Ast* ast, AstRoutineId id) noexcept;
Void ast_set_routine_result(Ast* ast, AstRoutineId id, U8 result) noexcept;
Void ast_set_routine_param_begin(Ast* ast, AstRoutineId id, AstParamId begin) noexcept;
Void ast_set_routine_entry(Ast* ast, AstRoutineId id, AstStmtId entry) noexcept;
SymId ast_sprite_name(const Ast* ast, AstSpriteId id) noexcept;
AstParamId ast_sprite_param_begin(const Ast* ast, AstSpriteId id) noexcept;
U32 ast_sprite_param_count(const Ast* ast, AstSpriteId id) noexcept;
AstSlotId ast_sprite_slot_begin(const Ast* ast, AstSpriteId id) noexcept;
U32 ast_sprite_slot_count(const Ast* ast, AstSpriteId id) noexcept;
AstStmtId ast_sprite_entry(const Ast* ast, AstSpriteId id) noexcept;
AstClassId ast_sprite_class(const Ast* ast, AstSpriteId id) noexcept;
SymId ast_sprite_class_name(const Ast* ast, AstSpriteId id) noexcept;
AstSpriteId ast_main_sprite(const Ast* ast) noexcept;
Void ast_set_sprite_class_name(Ast* ast, AstSpriteId id, SymId name) noexcept;
Void ast_set_sprite_param_begin(Ast* ast, AstSpriteId id, AstParamId begin) noexcept;
Void ast_add_sprite_param(Ast* ast, AstSpriteId id) noexcept;
Void ast_add_routine_param(Ast* ast, AstRoutineId id) noexcept;
Void ast_set_sprite_entry(Ast* ast, AstSpriteId id, AstStmtId entry) noexcept;
Void ast_set_sprite_class(Ast* ast, AstSpriteId id, AstClassId cls) noexcept;
Void ast_set_sprite_slot_begin(Ast* ast, AstSpriteId id, AstSlotId begin) noexcept;
Void ast_set_sprite_slot_count(Ast* ast, AstSpriteId id, U32 count) noexcept;
Void ast_add_sprite_slot(Ast* ast, AstSpriteId id) noexcept;
Void ast_set_main_sprite(Ast* ast, AstSpriteId id) noexcept;
SymId ast_class_name(const Ast* ast, AstClassId id) noexcept;
U32 ast_class_slot_count(const Ast* ast, AstClassId id) noexcept;
SymId ast_buf_name(const Ast* ast, AstBufId id) noexcept;
U8 ast_buf_bt(const Ast* ast, AstBufId id) noexcept;
U8 ast_buf_kind(const Ast* ast, AstBufId id) noexcept;
U32 ast_buf_size(const Ast* ast, AstBufId id) noexcept;
Void ast_set_buf_bt(Ast* ast, AstBufId id, U8 bt) noexcept;
Void ast_set_buf_kind(Ast* ast, AstBufId id, U8 kind) noexcept;
Void ast_set_buf_size(Ast* ast, AstBufId id, U32 size) noexcept;
SymId ast_param_name(const Ast* ast, AstParamId id) noexcept;
U8 ast_param_type(const Ast* ast, AstParamId id) noexcept;
AstClassId ast_param_class(const Ast* ast, AstParamId id) noexcept;
SymId ast_param_class_name(const Ast* ast, AstParamId id) noexcept;
U8 ast_param_bt(const Ast* ast, AstParamId id) noexcept;
Void ast_set_param_type(Ast* ast, AstParamId id, U8 type) noexcept;
Void ast_set_param_class(Ast* ast, AstParamId id, AstClassId cls) noexcept;
Void ast_set_param_class_name(Ast* ast, AstParamId id, SymId name) noexcept;
Void ast_set_param_bt(Ast* ast, AstParamId id, U8 bt) noexcept;
AstSpriteId ast_slot_sprite(const Ast* ast, AstSlotId id) noexcept;
SymId ast_slot_owner_name(const Ast* ast, AstSlotId id) noexcept;
SymId ast_slot_name(const Ast* ast, AstSlotId id) noexcept;
AstClassId ast_slot_class(const Ast* ast, AstSlotId id) noexcept;
U32 ast_slot_offset(const Ast* ast, AstSlotId id) noexcept;
U8 ast_slot_type(const Ast* ast, AstSlotId id) noexcept;
U8 ast_slot_bt(const Ast* ast, AstSlotId id) noexcept;
I64 ast_slot_init_data(const Ast* ast, AstSlotId id) noexcept;
U8 ast_slot_init_kind(const Ast* ast, AstSlotId id) noexcept;
Void ast_set_slot_sprite(Ast* ast, AstSlotId id, AstSpriteId sprite) noexcept;
Void ast_set_slot_type(Ast* ast, AstSlotId id, U8 type) noexcept;
Void ast_set_slot_bt(Ast* ast, AstSlotId id, U8 bt) noexcept;
Void ast_set_slot_init_data(Ast* ast, AstSlotId id, I64 data) noexcept;
Void ast_set_slot_init_kind(Ast* ast, AstSlotId id, U8 kind) noexcept;
AstArgId ast_arg_end(const Ast* ast) noexcept;
AstParamId ast_param_end(const Ast* ast) noexcept;
Void ast_stmt_mark(U8* seen, AstStmtId id) noexcept;
Bool ast_stmt_marked(const U8* seen, AstStmtId id) noexcept;
Void ast_expr_mark(U8* seen, AstExprId id) noexcept;
Bool ast_expr_marked(const U8* seen, AstExprId id) noexcept;
AstExprId ast_expr_first(const Ast* ast) noexcept;
AstStmtId ast_stmt_first(const Ast* ast) noexcept;
AstRoutineId ast_routine_first(const Ast* ast) noexcept;
AstSpriteId ast_sprite_first(const Ast* ast) noexcept;
AstClassId ast_class_first(const Ast* ast) noexcept;
AstBufId ast_buf_first(const Ast* ast) noexcept;
AstParamId ast_param_first(const Ast* ast) noexcept;
AstSlotId ast_slot_first(const Ast* ast) noexcept;
AstArgId ast_arg_first(const Ast* ast) noexcept;
AstExprId ast_next_expr(const Ast* ast, AstExprId id) noexcept;
AstStmtId ast_next_stmt(const Ast* ast, AstStmtId id) noexcept;
AstRoutineId ast_next_routine(const Ast* ast, AstRoutineId id) noexcept;
AstSpriteId ast_next_sprite(const Ast* ast, AstSpriteId id) noexcept;
AstClassId ast_next_class(const Ast* ast, AstClassId id) noexcept;
AstBufId ast_next_buf(const Ast* ast, AstBufId id) noexcept;
AstParamId ast_next_param(const Ast* ast, AstParamId id) noexcept;
AstSlotId ast_next_slot(const Ast* ast, AstSlotId id) noexcept;
AstArgId ast_next_arg(const Ast* ast, AstArgId id) noexcept;
AstParamId ast_routine_param_first(const Ast* ast, AstRoutineId routine) noexcept;
AstParamId ast_sprite_param_first(const Ast* ast, AstSpriteId sprite) noexcept;
AstParamId ast_routine_param_next(const Ast* ast, AstRoutineId routine, AstParamId id) noexcept;
AstParamId ast_sprite_param_next(const Ast* ast, AstSpriteId sprite, AstParamId id) noexcept;
AstArgId ast_stmt_arg_first(const Ast* ast, AstStmtId stmt) noexcept;
AstArgId ast_stmt_arg_next(const Ast* ast, AstStmtId stmt, AstArgId id) noexcept;
Bool ast_routine_too_many(const Ast* ast) noexcept;
Bool ast_sprite_too_many(const Ast* ast) noexcept;
Bool ast_param_none(AstParamId id) noexcept;
Bool ast_arg_none(AstArgId id) noexcept;
AstStmtId ast_last_stmt(const Ast* ast) noexcept;
Void ast_expr_store(Void* table, U32 bytes, AstExprId id, const Void* value) noexcept;
Void ast_expr_load(const Void* table, U32 bytes, AstExprId id, Void* value) noexcept;
Void ast_stmt_store(Void* table, U32 bytes, AstStmtId id, const Void* value) noexcept;
Void ast_stmt_load(const Void* table, U32 bytes, AstStmtId id, Void* value) noexcept;
Void ast_reset_slots(Ast* ast) noexcept;
Void ast_index_slots(Ast* ast) noexcept;
Bool ast_slots_indexed(const Ast* ast) noexcept;
U32 ast_prec_count(const Ast* ast) noexcept;
AstOpPrec ast_prec_at(const Ast* ast, U32 i) noexcept;
U32 ast_keyword_count(const Ast* ast) noexcept;
AstKeyword ast_keyword_at(const Ast* ast, U32 i) noexcept;
Status ast_stmt_bits_init(struct IdBitSet* set, const Ast* ast) noexcept;
Status ast_expr_bits_init(struct IdBitSet* set, const Ast* ast) noexcept;
Void ast_stmt_bits_mark(struct IdBitSet* set, AstStmtId id) noexcept;
Bool ast_stmt_bits_marked(const struct IdBitSet* set, AstStmtId id) noexcept;
Void ast_expr_bits_mark(struct IdBitSet* set, AstExprId id) noexcept;
Bool ast_expr_bits_marked(const struct IdBitSet* set, AstExprId id) noexcept;
Status ast_stmt_map_init(struct IdMap* map, const Ast* ast, U32 elem_size) noexcept;
Status ast_expr_map_init(struct IdMap* map, const Ast* ast, U32 elem_size) noexcept;
Void ast_stmt_map_set(struct IdMap* map, AstStmtId id, const Void* value) noexcept;
Void ast_stmt_map_get(const struct IdMap* map, AstStmtId id, Void* value) noexcept;
Void ast_expr_map_set(struct IdMap* map, AstExprId id, const Void* value) noexcept;
Void ast_expr_map_get(const struct IdMap* map, AstExprId id, Void* value) noexcept;
AstStmtId ast_unit_stmt_first(const Ast* ast, AstStmtId begin) noexcept;
AstStmtId ast_unit_stmt_next(const Ast* ast, AstStmtId id) noexcept;
Arena* ast_arena(const Ast* ast) noexcept;
SymTab* ast_syms(const Ast* ast) noexcept;
ScopeGraph* ast_names(const Ast* ast) noexcept;
Void ast_set_names(Ast* ast, ScopeGraph* names) noexcept;
U32 ast_stmt_count(const Ast* ast) noexcept;
U32 ast_expr_count(const Ast* ast) noexcept;
U32 ast_routine_count(const Ast* ast) noexcept;
U32 ast_sprite_count(const Ast* ast) noexcept;

} // namespace pe
