#include "pe/api.hpp"
#include "pe/ast.hpp"
#include "ast_store.hpp"
#include "pe/ast_num.hpp"
#include "pe/scope.hpp"

namespace pe {

static_assert(sizeof(Ast) == sizeof(AstLayout));
static_assert(alignof(Ast) == alignof(AstLayout));

static Status grow_bytes(Arena* arena, Void** ptr, U32 elem, U32 old_cap, U32 new_cap) noexcept {
    Void* next = arena_alloc(arena, static_cast<Size>(elem) * new_cap, 8);
    if (next == nullptr) return Status::Full;
    mem_set(next, 0, static_cast<Size>(elem) * new_cap);
    if (*ptr != nullptr && old_cap != 0) mem_copy(next, *ptr, static_cast<Size>(elem) * old_cap);
    *ptr = next;
    return Status::Ok;
}

static U32 next_cap(U32 cap) noexcept { return cap == 0 ? 8u : cap * 2u; }

static Void ast_error(ParseError* error, const Char* msg) noexcept {
    if (error == nullptr || error->message[0] != 0) return;
    U32 n = 0;
    while (msg[n] != 0 && n + 1u < sizeof(error->message)) {
        error->message[n] = msg[n];
        ++n;
    }
    error->message[n] = 0;
}

Status ast_init(Ast* ast, Arena* arena, SymTab* syms) noexcept {
    if (ast == nullptr || arena == nullptr || syms == nullptr) return Status::BadArg;
    mem_set(ast, 0, sizeof(Ast));
    astore(ast)->arena = arena;
    astore(ast)->syms = syms;
    astore(ast)->main_sprite = id_none();
    astore(ast)->prec[0] = AstOpPrec{Tok::Star, 120, 121, ExprOp::Mul};
    astore(ast)->prec[1] = AstOpPrec{Tok::Slash, 120, 121, ExprOp::Div};
    astore(ast)->prec[2] = AstOpPrec{Tok::Percent, 120, 121, ExprOp::Mod};
    astore(ast)->prec[3] = AstOpPrec{Tok::Plus, 110, 111, ExprOp::Add};
    astore(ast)->prec[4] = AstOpPrec{Tok::Minus, 110, 111, ExprOp::Sub};
    astore(ast)->prec[5] = AstOpPrec{Tok::Shl, 100, 101, ExprOp::Shl};
    astore(ast)->prec[6] = AstOpPrec{Tok::Shr, 100, 101, ExprOp::Shr};
    astore(ast)->prec[7] = AstOpPrec{Tok::Lt, 90, 91, ExprOp::Lt};
    astore(ast)->prec[8] = AstOpPrec{Tok::Gt, 90, 91, ExprOp::Gt};
    astore(ast)->prec[9] = AstOpPrec{Tok::Le, 90, 91, ExprOp::Le};
    astore(ast)->prec[10] = AstOpPrec{Tok::Ge, 90, 91, ExprOp::Ge};
    astore(ast)->prec[11] = AstOpPrec{Tok::Eq, 80, 81, ExprOp::Eq};
    astore(ast)->prec[12] = AstOpPrec{Tok::EqEq, 80, 81, ExprOp::Eq};
    astore(ast)->prec[13] = AstOpPrec{Tok::Ne, 80, 81, ExprOp::Ne};
    astore(ast)->prec[14] = AstOpPrec{Tok::Amp, 70, 71, ExprOp::BitAnd};
    astore(ast)->prec[15] = AstOpPrec{Tok::Caret, 60, 61, ExprOp::BitXor};
    astore(ast)->prec[16] = AstOpPrec{Tok::Pipe, 50, 51, ExprOp::BitOr};
    astore(ast)->prec[17] = AstOpPrec{Tok::AndAnd, 40, 41, ExprOp::LogAnd};
    astore(ast)->prec[18] = AstOpPrec{Tok::OrOr, 30, 31, ExprOp::LogOr};
    astore(ast)->prec_count = 19;
    astore(ast)->keyword[0] = AstKeyword{"routine", Tok::Routine};
    astore(ast)->keyword[1] = AstKeyword{"sprite", Tok::Sprite};
    astore(ast)->keyword[2] = AstKeyword{"stream", Tok::Stream};
    astore(ast)->keyword[3] = AstKeyword{"var", Tok::Var};
    astore(ast)->keyword[4] = AstKeyword{"let", Tok::Let};
    astore(ast)->keyword[5] = AstKeyword{"if", Tok::If};
    astore(ast)->keyword[6] = AstKeyword{"then", Tok::Then};
    astore(ast)->keyword[7] = AstKeyword{"else", Tok::Else};
    astore(ast)->keyword[8] = AstKeyword{"tail", Tok::Tail};
    astore(ast)->keyword[9] = AstKeyword{"alloc", Tok::Alloc};
    astore(ast)->keyword[10] = AstKeyword{"class", Tok::Class};
    astore(ast)->keyword[11] = AstKeyword{"return", Tok::Return};
    astore(ast)->keyword[12] = AstKeyword{"halt", Tok::Halt};
    astore(ast)->keyword[13] = AstKeyword{"true", Tok::True};
    astore(ast)->keyword[14] = AstKeyword{"false", Tok::False};
    astore(ast)->keyword[15] = AstKeyword{"int", Tok::KwInt};
    astore(ast)->keyword[16] = AstKeyword{"i64", Tok::KwI64};
    astore(ast)->keyword[17] = AstKeyword{"i8", Tok::KwI8};
    astore(ast)->keyword[18] = AstKeyword{"i16", Tok::KwI16};
    astore(ast)->keyword[19] = AstKeyword{"i32", Tok::KwI32};
    astore(ast)->keyword[20] = AstKeyword{"u8", Tok::KwU8};
    astore(ast)->keyword[21] = AstKeyword{"u16", Tok::KwU16};
    astore(ast)->keyword[22] = AstKeyword{"u32", Tok::KwU32};
    astore(ast)->keyword[23] = AstKeyword{"u64", Tok::KwU64};
    astore(ast)->keyword[24] = AstKeyword{"f16", Tok::KwF16};
    astore(ast)->keyword[25] = AstKeyword{"f32", Tok::KwF32};
    astore(ast)->keyword[26] = AstKeyword{"f64", Tok::KwF64};
    astore(ast)->keyword[27] = AstKeyword{"bool", Tok::KwBool};
    astore(ast)->keyword[28] = AstKeyword{"addr", Tok::KwAddr};
    astore(ast)->keyword[29] = AstKeyword{"label", Tok::Label};
    astore(ast)->keyword[30] = AstKeyword{"jmp", Tok::Jmp};
    astore(ast)->keyword[31] = AstKeyword{"br", Tok::Br};
    astore(ast)->keyword[32] = AstKeyword{"phi", Tok::Phi};
    astore(ast)->keyword[33] = AstKeyword{"load", Tok::Load};
    astore(ast)->keyword[34] = AstKeyword{"store", Tok::Store};
    astore(ast)->keyword[35] = AstKeyword{"static", Tok::Static};
    astore(ast)->keyword[36] = AstKeyword{"dynamic", Tok::Dynamic};
    astore(ast)->keyword[37] = AstKeyword{"sizeof", Tok::Sizeof};
    astore(ast)->keyword[38] = AstKeyword{"buffer", Tok::Buffer};
    astore(ast)->keyword[39] = AstKeyword{"free", Tok::Free};
    astore(ast)->keyword[40] = AstKeyword{"realloc", Tok::Realloc};
    astore(ast)->keyword[41] = AstKeyword{"lazy", Tok::Lazy};
    astore(ast)->keyword[42] = AstKeyword{"fixed", Tok::Fixed};
    astore(ast)->keyword_count = 43;
    return Status::Ok;
}

static Status ensure_expr(Ast* ast) noexcept {
    if (astore(ast)->expr_count < astore(ast)->expr_cap) return Status::Ok;
    U32 cap = next_cap(astore(ast)->expr_cap);
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->expr_op), 1, astore(ast)->expr_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->expr_kind), 1, astore(ast)->expr_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->expr_type), 1, astore(ast)->expr_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->expr_payload), sizeof(I64), astore(ast)->expr_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->expr_name), sizeof(SymId), astore(ast)->expr_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->expr_a), sizeof(U32), astore(ast)->expr_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->expr_b), sizeof(U32), astore(ast)->expr_cap, cap) != Status::Ok) return Status::Full;
    astore(ast)->expr_cap = cap;
    return Status::Ok;
}

static Status ensure_stmt(Ast* ast) noexcept {
    if (astore(ast)->stmt_count < astore(ast)->stmt_cap) return Status::Ok;
    U32 cap = next_cap(astore(ast)->stmt_cap);
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->stmt_op), 1, astore(ast)->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->stmt_dst), sizeof(SymId), astore(ast)->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->stmt_slot), sizeof(U32), astore(ast)->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->stmt_a), sizeof(U32), astore(ast)->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->stmt_b), sizeof(U32), astore(ast)->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->stmt_c), sizeof(U32), astore(ast)->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->stmt_sym), sizeof(SymId), astore(ast)->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->stmt_next), sizeof(U32), astore(ast)->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->stmt_arg_begin), sizeof(U32), astore(ast)->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->stmt_arg_count), sizeof(U32), astore(ast)->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->stmt_type), 1, astore(ast)->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->stmt_bt), 1, astore(ast)->stmt_cap, cap) != Status::Ok) return Status::Full;
    astore(ast)->stmt_cap = cap;
    return Status::Ok;
}

static Status ensure_arg(Ast* ast) noexcept {
    if (astore(ast)->arg_count < astore(ast)->arg_cap) return Status::Ok;
    U32 cap = next_cap(astore(ast)->arg_cap);
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->arg_expr), sizeof(U32), astore(ast)->arg_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->arg_pred), sizeof(SymId), astore(ast)->arg_cap, cap) != Status::Ok) return Status::Full;
    astore(ast)->arg_cap = cap;
    return Status::Ok;
}

AstExprId ast_add_local(Ast* ast, SymId name) noexcept {
    AstExprId id = ast_add_expr(ast, ExprOp::Local, 0);
    if (!ast_expr_none(id)) astore(ast)->expr_name[ast_expr_idx(id)] = name;
    return id;
}

AstExprId ast_add_expr(Ast* ast, ExprOp op, I64 payload) noexcept {
    if (ensure_expr(ast) != Status::Ok) return AstExprId{};
    U32 id = astore(ast)->expr_count++;
    astore(ast)->expr_op[id] = static_cast<U8>(op);
    astore(ast)->expr_payload[id] = payload;
    astore(ast)->expr_name[id] = SymId{};
    astore(ast)->expr_a[id] = id_none();
    astore(ast)->expr_b[id] = id_none();
    astore(ast)->expr_type[id] = static_cast<U8>(AstType::Int);
    if (op == ExprOp::Bool) astore(ast)->expr_kind[id] = static_cast<U8>(AstValKind::Bool);
    else if (op == ExprOp::Float) astore(ast)->expr_kind[id] = static_cast<U8>(AstValKind::F64);
    else astore(ast)->expr_kind[id] = static_cast<U8>(AstValKind::Int);
    if (op == ExprOp::Bool) astore(ast)->expr_type[id] = static_cast<U8>(AstType::Bool);
    if (op == ExprOp::Float) astore(ast)->expr_type[id] = static_cast<U8>(AstType::F64);
    return ast_expr_from_idx(id);
}

AstStmtId ast_add_stmt(Ast* ast, AstStmtOp op) noexcept {
    if (ensure_stmt(ast) != Status::Ok) return AstStmtId{};
    U32 id = astore(ast)->stmt_count++;
    astore(ast)->stmt_op[id] = static_cast<U8>(op);
    astore(ast)->stmt_dst[id] = SymId{};
    astore(ast)->stmt_slot[id] = id_none();
    astore(ast)->stmt_a[id] = id_none();
    astore(ast)->stmt_b[id] = id_none();
    astore(ast)->stmt_c[id] = id_none();
    astore(ast)->stmt_sym[id] = SymId{};
    astore(ast)->stmt_next[id] = id_none();
    astore(ast)->stmt_arg_begin[id] = 0;
    astore(ast)->stmt_arg_count[id] = 0;
    astore(ast)->stmt_type[id] = static_cast<U8>(AstType::Int);
    astore(ast)->stmt_bt[id] = static_cast<U8>(AstBindTime::Infer);
    return ast_stmt_from_idx(id);
}

AstArgId ast_add_arg(Ast* ast, AstExprId expr, SymId pred) noexcept {
    if (ast == nullptr || ensure_arg(ast) != Status::Ok) return AstArgId{};
    U32 id = astore(ast)->arg_count;
    astore(ast)->arg_expr[id] = ast_expr_idx(expr);
    astore(ast)->arg_pred[id] = pred;
    astore(ast)->arg_count += 1;
    return ast_arg_from_idx(id);
}

static Bool expr_is_literal(const Ast* ast, U32 expr) noexcept {
    if (expr >= astore(ast)->expr_count) return false;
    U8 op = astore(ast)->expr_op[expr];
    return op == static_cast<U8>(ExprOp::Int) || op == static_cast<U8>(ExprOp::Float);
}

static Bool fit_literal(Ast* ast, U32 expr, U8 want) noexcept {
    if (!expr_is_literal(ast, expr)) return false;
    if (astore(ast)->expr_type[expr] == want && ast_literal_fits(astore(ast)->expr_payload[expr], astore(ast)->expr_type[expr], want)) return true;
    if (!ast_literal_fits(astore(ast)->expr_payload[expr], astore(ast)->expr_type[expr], want)) return false;
    if (ast_type_is_float(want)) {
        AstValue in{astore(ast)->expr_payload[expr], astore(ast)->expr_kind[expr]};
        AstValue out{};
        if (!ast_num_cast(in, want, &out)) return false;
        astore(ast)->expr_op[expr] = static_cast<U8>(ExprOp::Float);
        astore(ast)->expr_payload[expr] = out.data;
        astore(ast)->expr_kind[expr] = out.kind;
    } else {
        astore(ast)->expr_kind[expr] = ast_type_kind(want);
    }
    astore(ast)->expr_type[expr] = want;
    return true;
}

static Bool expr_is_num_tree(U8 op) noexcept {
    return op == static_cast<U8>(ExprOp::Add) || op == static_cast<U8>(ExprOp::Sub) || op == static_cast<U8>(ExprOp::Mul) || op == static_cast<U8>(ExprOp::Div) || op == static_cast<U8>(ExprOp::Mod) || op == static_cast<U8>(ExprOp::Shl) || op == static_cast<U8>(ExprOp::Shr) || op == static_cast<U8>(ExprOp::BitAnd) || op == static_cast<U8>(ExprOp::BitXor) || op == static_cast<U8>(ExprOp::BitOr);
}

static Bool fit_expr(Ast* ast, U32 expr, U8 want, U32 depth) noexcept {
    if (expr >= astore(ast)->expr_count || depth > astore(ast)->expr_count) return false;
    if (expr_is_literal(ast, expr)) return fit_literal(ast, expr, want);
    U8 op = astore(ast)->expr_op[expr];
    Bool integer_tree = op == static_cast<U8>(ExprOp::Mod) || op == static_cast<U8>(ExprOp::Shl) || op == static_cast<U8>(ExprOp::Shr) || op == static_cast<U8>(ExprOp::BitAnd) || op == static_cast<U8>(ExprOp::BitXor) || op == static_cast<U8>(ExprOp::BitOr);
    if (expr_is_num_tree(op) && ast_type_is_num(want) && (!integer_tree || ast_type_is_int(want))) {
        if (!fit_expr(ast, astore(ast)->expr_a[expr], want, depth + 1u)) return false;
        if (!fit_expr(ast, astore(ast)->expr_b[expr], want, depth + 1u)) return false;
        astore(ast)->expr_type[expr] = want;
        return true;
    }
    if ((op == static_cast<U8>(ExprOp::Neg) || op == static_cast<U8>(ExprOp::Pos) || op == static_cast<U8>(ExprOp::BitNot)) && ast_type_is_num(want) && (op != static_cast<U8>(ExprOp::BitNot) || ast_type_is_int(want))) {
        U32 inner = astore(ast)->expr_a[expr];
        Bool signed_min = op == static_cast<U8>(ExprOp::Neg) && (want == static_cast<U8>(AstType::Int) || want == static_cast<U8>(AstType::I64)) && inner < astore(ast)->expr_count && astore(ast)->expr_op[inner] == static_cast<U8>(ExprOp::Int) && astore(ast)->expr_payload[inner] < 0 && static_cast<U64>(astore(ast)->expr_payload[inner]) == 0x8000000000000000ull;
        if (!signed_min && !fit_expr(ast, inner, want, depth + 1u)) return false;
        if (signed_min) {
            astore(ast)->expr_type[inner] = want;
            astore(ast)->expr_kind[inner] = ast_type_kind(want);
        }
        astore(ast)->expr_type[expr] = want;
        return true;
    }
    if (op == static_cast<U8>(ExprOp::Select)) {
        U32 other = static_cast<U32>(astore(ast)->expr_payload[expr]);
        if (!fit_expr(ast, astore(ast)->expr_b[expr], want, depth + 1u)) return false;
        if (!fit_expr(ast, other, want, depth + 1u)) return false;
        astore(ast)->expr_type[expr] = want;
        return true;
    }
    if (op == static_cast<U8>(ExprOp::Comma)) return fit_expr(ast, astore(ast)->expr_b[expr], want, depth + 1u);
    return astore(ast)->expr_type[expr] == want || (want == static_cast<U8>(AstType::Addr) && astore(ast)->expr_type[expr] == static_cast<U8>(AstType::Frame));
}

struct NameTab {
    SymId* name;
    U8* type;
    U32* cls;
    U32 count;
};

static Bool name_get(const NameTab* tab, SymId name, U8* type) noexcept {
    for (U32 i = 0; i < tab->count; ++i) {
        if (sym_eq(tab->name[i], name)) {
            *type = tab->type[i];
            return true;
        }
    }
    return false;
}

static Bool name_get_class(const NameTab* tab, SymId name, U32* cls) noexcept {
    for (U32 i = 0; i < tab->count; ++i) {
        if (sym_eq(tab->name[i], name)) {
            *cls = tab->cls[i];
            return true;
        }
    }
    return false;
}

static Bool slot_instance_ok(Ast* ast, U32 slot, U32 instance, const NameTab* tab, ParseError* error) noexcept {
    if (slot >= astore(ast)->slot_count) {
        ast_error(error, "unknown sprite variable");
        return false;
    }
    if (instance >= astore(ast)->expr_count || astore(ast)->expr_op[instance] != static_cast<U8>(ExprOp::Local)) {
        ast_error(error, "sprite variable must name a frame instance");
        return false;
    }
    U8 type = 0;
    U32 cls = id_none();
    SymId name = astore(ast)->expr_name[instance];
    if (!name_get(tab, name, &type) || type != static_cast<U8>(AstType::Frame) || !name_get_class(tab, name, &cls)) {
        ast_error(error, "sprite variable must name a frame instance");
        return false;
    }
    if (cls != astore(ast)->slot_class[slot]) {
        ast_error(error, "frame instance class does not match the sprite variable");
        return false;
    }
    return true;
}

static Status type_expr(Ast* ast, U32 expr, const NameTab* tab, ParseError* error) noexcept {
    U32* stack = static_cast<U32*>(arena_alloc(astore(ast)->arena, sizeof(U32) * (astore(ast)->expr_count + 1u), 4));
    U8* seen = static_cast<U8*>(arena_alloc(astore(ast)->arena, astore(ast)->expr_count + 1u, 1));
    if (stack == nullptr || seen == nullptr) return Status::Full;
    mem_set(seen, 0, astore(ast)->expr_count);
    U32 sp = 0;
    if (expr != id_none()) stack[sp++] = expr;
    while (sp != 0) {
        U32 at = stack[sp - 1u];
        if (at >= astore(ast)->expr_count) {
            ast_error(error, "unknown value");
            return Status::Parse;
        }
        U8 op = astore(ast)->expr_op[at];
        if ((expr_is_bin(op) || expr_is_unary(op) || expr_is_cast(op) || expr_is_sizeof(op) || expr_is_comma(op) || op == static_cast<U8>(ExprOp::Select) || op == static_cast<U8>(ExprOp::Slot)) && seen[at] == 0) {
            seen[at] = 1;
            if (astore(ast)->expr_a[at] < astore(ast)->expr_count) stack[sp++] = astore(ast)->expr_a[at];
            if (astore(ast)->expr_b[at] < astore(ast)->expr_count) stack[sp++] = astore(ast)->expr_b[at];
            if (op == static_cast<U8>(ExprOp::Select) && static_cast<U32>(astore(ast)->expr_payload[at]) < astore(ast)->expr_count) stack[sp++] = static_cast<U32>(astore(ast)->expr_payload[at]);
            continue;
        }
        --sp;
        if (op == static_cast<U8>(ExprOp::Buf)) {
            U32 buf = static_cast<U32>(astore(ast)->expr_payload[at]);
            if (buf >= astore(ast)->buf_count) {
                ast_error(error, "unknown buffer");
                return Status::Parse;
            }
            astore(ast)->expr_type[at] = static_cast<U8>(AstType::Buffer);
        } else if (op == static_cast<U8>(ExprOp::Local)) {
            U8 type = 0;
            if (!name_get(tab, astore(ast)->expr_name[at], &type)) {
                ast_error(error, "unresolved name");
                return Status::Parse;
            }
            astore(ast)->expr_type[at] = type;
        } else if (op == static_cast<U8>(ExprOp::Slot)) {
            U32 slot = static_cast<U32>(astore(ast)->expr_payload[at]);
            if (!slot_instance_ok(ast, slot, astore(ast)->expr_a[at], tab, error)) return Status::Parse;
            astore(ast)->expr_type[at] = astore(ast)->slot_type[slot];
        } else if (expr_is_unary(op)) {
            U8 a = astore(ast)->expr_type[astore(ast)->expr_a[at]];
            if (op == static_cast<U8>(ExprOp::Not)) {
                if (a != static_cast<U8>(AstType::Bool)) { ast_error(error, "logical operand must be bool"); return Status::Parse; }
                astore(ast)->expr_type[at] = static_cast<U8>(AstType::Bool);
            } else if (op == static_cast<U8>(ExprOp::BitNot)) {
                if (!ast_type_is_int(a)) { ast_error(error, "bitwise operand must be integer"); return Status::Parse; }
                astore(ast)->expr_type[at] = a;
            } else {
                if (!ast_type_is_num(a)) { ast_error(error, "arithmetic operand must be numeric"); return Status::Parse; }
                astore(ast)->expr_type[at] = a;
            }
        } else if (op == static_cast<U8>(ExprOp::Select)) {
            U32 other = static_cast<U32>(astore(ast)->expr_payload[at]);
            if (astore(ast)->expr_a[at] >= astore(ast)->expr_count || astore(ast)->expr_type[astore(ast)->expr_a[at]] != static_cast<U8>(AstType::Bool)) {
                ast_error(error, "conditional expression types do not match");
                return Status::Parse;
            }
            U8 yes = astore(ast)->expr_type[astore(ast)->expr_b[at]];
            U8 no = other < astore(ast)->expr_count ? astore(ast)->expr_type[other] : yes;
            U8 want = yes;
            if (yes != no) {
                if (fit_expr(ast, other, yes, 0)) want = yes;
                else if (fit_expr(ast, astore(ast)->expr_b[at], no, 0)) want = no;
                else {
                    ast_error(error, "conditional expression types do not match");
                    return Status::Parse;
                }
            }
            astore(ast)->expr_type[at] = want;
        } else if (expr_is_cast(op)) {
            if (astore(ast)->expr_a[at] >= astore(ast)->expr_count) {
                ast_error(error, "cast operand is missing");
                return Status::Parse;
            }
            U8 from = astore(ast)->expr_type[astore(ast)->expr_a[at]];
            U8 want = static_cast<U8>(astore(ast)->expr_payload[at]);
            Bool ident_addr = from == want && (from == static_cast<U8>(AstType::Addr) || from == static_cast<U8>(AstType::Frame));
            Bool from_ok = ast_type_is_num(from) || from == static_cast<U8>(AstType::Bool) || ident_addr;
            Bool want_ok = ast_type_is_num(want) || want == static_cast<U8>(AstType::Bool) || ident_addr;
            if (!from_ok || !want_ok) {
                ast_error(error, "cast types are incompatible");
                return Status::Parse;
            }
            if (expr_is_literal(ast, astore(ast)->expr_a[at]) || astore(ast)->expr_op[astore(ast)->expr_a[at]] == static_cast<U8>(ExprOp::Bool)) {
                AstValue in{astore(ast)->expr_payload[astore(ast)->expr_a[at]], astore(ast)->expr_kind[astore(ast)->expr_a[at]]};
                AstValue out{};
                if (ast_num_convert(in, want, &out)) {
                    astore(ast)->expr_op[at] = want == static_cast<U8>(AstType::Bool) ? static_cast<U8>(ExprOp::Bool) : (ast_type_is_float(want) ? static_cast<U8>(ExprOp::Float) : static_cast<U8>(ExprOp::Int));
                    astore(ast)->expr_payload[at] = out.data;
                    astore(ast)->expr_kind[at] = out.kind;
                    astore(ast)->expr_a[at] = id_none();
                }
            }
            astore(ast)->expr_type[at] = want;
        } else if (expr_is_sizeof(op)) {
            if (astore(ast)->expr_a[at] < astore(ast)->expr_count) astore(ast)->expr_payload[at] = static_cast<I64>(ast_type_size(astore(ast)->expr_type[astore(ast)->expr_a[at]]));
            astore(ast)->expr_type[at] = static_cast<U8>(AstType::Int);
        } else if (expr_is_comma(op)) {
            if (astore(ast)->expr_b[at] >= astore(ast)->expr_count) {
                ast_error(error, "comma operand is missing");
                return Status::Parse;
            }
            astore(ast)->expr_type[at] = astore(ast)->expr_type[astore(ast)->expr_b[at]];
        } else if (expr_is_bin(op)) {
            U32 left = astore(ast)->expr_a[at];
            U32 right = astore(ast)->expr_b[at];
            U8 a = astore(ast)->expr_type[left];
            U8 b = astore(ast)->expr_type[right];
            if (op == static_cast<U8>(ExprOp::LogAnd) || op == static_cast<U8>(ExprOp::LogOr)) {
                if (a != static_cast<U8>(AstType::Bool) || b != static_cast<U8>(AstType::Bool)) { ast_error(error, "logical operands must be bool"); return Status::Parse; }
                astore(ast)->expr_type[at] = static_cast<U8>(AstType::Bool);
                continue;
            }
            Bool integer_only = op == static_cast<U8>(ExprOp::Mod) || op == static_cast<U8>(ExprOp::Shl) || op == static_cast<U8>(ExprOp::Shr) || op == static_cast<U8>(ExprOp::BitAnd) || op == static_cast<U8>(ExprOp::BitXor) || op == static_cast<U8>(ExprOp::BitOr);
            Bool compare = op == static_cast<U8>(ExprOp::Lt) || op == static_cast<U8>(ExprOp::Gt) || op == static_cast<U8>(ExprOp::Le) || op == static_cast<U8>(ExprOp::Ge);
            if (integer_only && (!ast_type_is_int(a) || !ast_type_is_int(b))) { ast_error(error, "integer operands required"); return Status::Parse; }
            if ((compare || !integer_only) && op != static_cast<U8>(ExprOp::Eq) && op != static_cast<U8>(ExprOp::Ne) && (!ast_type_is_num(a) || !ast_type_is_num(b))) {
                ast_error(error, "arithmetic operands must be numeric");
                return Status::Parse;
            }
            U8 want = a;
            if (!expr_is_literal(ast, left) && (ast_type_is_num(a) || a == b) && fit_expr(ast, right, a, 0)) want = a;
            else if (!expr_is_literal(ast, right) && (ast_type_is_num(b) || a == b) && fit_expr(ast, left, b, 0)) want = b;
            else if (a == b && ast_type_is_num(a)) want = a;
            else if (fit_expr(ast, left, a, 0) && fit_expr(ast, right, a, 0)) want = a;
            else {
                ast_error(error, (op == static_cast<U8>(ExprOp::Eq) || op == static_cast<U8>(ExprOp::Ne)) ? "equality operands must have the same primitive type" : "arithmetic operands must have the same numeric type");
                return Status::Parse;
            }
            astore(ast)->expr_type[at] = (compare || op == static_cast<U8>(ExprOp::Eq) || op == static_cast<U8>(ExprOp::Ne)) ? static_cast<U8>(AstType::Bool) : want;
        }
    }
    return Status::Ok;
}

static U32 unit_stmt_end(const Ast* ast, U32 entry) noexcept {
    U32 end = astore(ast)->stmt_count;
    
    for (U32 r = 0; r < astore(ast)->routine_count; ++r) {
        U32 other = astore(ast)->routine_entry[r];
        if (other != id_none() && other > entry && other < end) end = other;
    }
    for (U32 s = 0; s < astore(ast)->sprite_count; ++s) {
        U32 other = astore(ast)->sprite_entry[s];
        if (other != id_none() && other > entry && other < end) end = other;
    }
    return end;
}

static Bool find_label(const Ast* ast, U32 entry, SymId name) noexcept {
    if (entry == id_none()) return false;
    U32 end = unit_stmt_end(ast, entry);
    for (U32 i = entry; i < end; ++i) {
        if (astore(ast)->stmt_op[i] == static_cast<U8>(AstStmtOp::Label) && sym_eq(astore(ast)->stmt_dst[i], name)) return true;
    }
    return false;
}

static U32 find_label_stmt(const Ast* ast, U32 entry, SymId name) noexcept {
    if (entry == id_none()) return id_none();
    U32 end = unit_stmt_end(ast, entry);
    for (U32 i = entry; i < end; ++i) {
        if (astore(ast)->stmt_op[i] == static_cast<U8>(AstStmtOp::Label) && sym_eq(astore(ast)->stmt_dst[i], name)) return i;
    }
    return id_none();
}

static Bool push_stmt(U32* stack, U32* sp, U32 cap, U8* seen, U32 stmt, U32 stmt_count) noexcept {
    if (stmt >= stmt_count || seen[stmt]) return true;
    if (*sp >= cap) return false;
    seen[stmt] = 1;
    stack[(*sp)++] = stmt;
    return true;
}

Status ast_typecheck(ArcState* st, ParseError* error) noexcept {
    if (st == nullptr) return Status::BadArg;
    Ast* ast = arc_ast(st);
    if (astore(ast)->syms == nullptr) return Status::BadArg;
    
    for (U32 unit = 0; unit < astore(ast)->routine_count + astore(ast)->sprite_count; ++unit) {
        Bool sprite = unit >= astore(ast)->routine_count;
        U32 id = sprite ? unit - astore(ast)->routine_count : unit;
        U32 entry = sprite ? astore(ast)->sprite_entry[id] : astore(ast)->routine_entry[id];
        U8 result = sprite ? static_cast<U8>(AstType::Int) : astore(ast)->routine_result[id];
        NameTab tab{};
        tab.name = static_cast<SymId*>(arena_alloc(astore(ast)->arena, sizeof(SymId) * (astore(ast)->stmt_count + astore(ast)->param_count + 1u), 4));
        tab.type = static_cast<U8*>(arena_alloc(astore(ast)->arena, astore(ast)->stmt_count + astore(ast)->param_count + 1u, 1));
        tab.cls = static_cast<U32*>(arena_alloc(astore(ast)->arena, sizeof(U32) * (astore(ast)->stmt_count + astore(ast)->param_count + 1u), 4));
        if (tab.name == nullptr || tab.type == nullptr || tab.cls == nullptr) return Status::Full;
        U32 param_begin = sprite ? astore(ast)->sprite_param_begin[id] : astore(ast)->routine_param_begin[id];
        U32 param_count = sprite ? astore(ast)->sprite_param_count[id] : astore(ast)->routine_param_count[id];
        for (U32 p = 0; p < param_count; ++p) {
            tab.name[tab.count] = astore(ast)->param_name[param_begin + p];
            tab.type[tab.count] = astore(ast)->param_type[param_begin + p];
            tab.cls[tab.count] = astore(ast)->param_type[param_begin + p] == static_cast<U8>(AstType::Frame) ? astore(ast)->param_class[param_begin + p] : id_none();
            tab.count += 1;
        }
        U32 walk_cap = astore(ast)->stmt_count + 1u;
        U8* unit_seen = static_cast<U8*>(arena_alloc(astore(ast)->arena, walk_cap, 1));
        U32* unit_stack = static_cast<U32*>(arena_alloc(astore(ast)->arena, sizeof(U32) * walk_cap, 4));
        if (unit_seen == nullptr || unit_stack == nullptr) return Status::Full;
        mem_set(unit_seen, 0, astore(ast)->stmt_count);
        U32 unit_sp = 0;
        if (entry != id_none()) {
            unit_seen[entry] = 1;
            unit_stack[unit_sp++] = entry;
        }
        while (unit_sp != 0) {
            U32 s = unit_stack[--unit_sp];
            if (s >= astore(ast)->stmt_count) continue;
            U8 sop = astore(ast)->stmt_op[s];
            if (!sym_none(astore(ast)->stmt_dst[s]) && sop != static_cast<U8>(AstStmtOp::Label) && sop != static_cast<U8>(AstStmtOp::Store)) {
                tab.name[tab.count] = astore(ast)->stmt_dst[s];
                tab.type[tab.count] = astore(ast)->stmt_type[s];
                tab.cls[tab.count] = id_none();
                if (astore(ast)->stmt_type[s] == static_cast<U8>(AstType::Frame) && !sym_none(astore(ast)->stmt_sym[s])) {
                    AstClassId cls = ast_find_class(ast, astore(ast)->stmt_sym[s]);
                    if (!ast_class_none(cls)) tab.cls[tab.count] = ast_class_idx(cls);
                }
                tab.count += 1;
            }
            if (sop == static_cast<U8>(AstStmtOp::If)) {
                if (!push_stmt(unit_stack, &unit_sp, walk_cap, unit_seen, astore(ast)->stmt_b[s], astore(ast)->stmt_count)) return Status::Full;
                if (!push_stmt(unit_stack, &unit_sp, walk_cap, unit_seen, astore(ast)->stmt_c[s], astore(ast)->stmt_count)) return Status::Full;
            } else if (sop == static_cast<U8>(AstStmtOp::Jmp)) {
                if (!push_stmt(unit_stack, &unit_sp, walk_cap, unit_seen, find_label_stmt(ast, entry, astore(ast)->stmt_sym[s]), astore(ast)->stmt_count)) return Status::Full;
            } else if (sop == static_cast<U8>(AstStmtOp::Br)) {
                if (!push_stmt(unit_stack, &unit_sp, walk_cap, unit_seen, find_label_stmt(ast, entry, astore(ast)->stmt_sym[s]), astore(ast)->stmt_count)) return Status::Full;
                if (!push_stmt(unit_stack, &unit_sp, walk_cap, unit_seen, find_label_stmt(ast, entry, astore(ast)->stmt_dst[s]), astore(ast)->stmt_count)) return Status::Full;
            }
            if (astore(ast)->stmt_next[s] != id_none() && !push_stmt(unit_stack, &unit_sp, walk_cap, unit_seen, astore(ast)->stmt_next[s], astore(ast)->stmt_count)) return Status::Full;
        }
        U32* stack = static_cast<U32*>(arena_alloc(astore(ast)->arena, sizeof(U32) * walk_cap, 4));
        U8* seen = static_cast<U8*>(arena_alloc(astore(ast)->arena, walk_cap, 1));
        if (stack == nullptr || seen == nullptr) return Status::Full;
        mem_set(seen, 0, astore(ast)->stmt_count);
        U32 sp = 0;
        if (entry != id_none()) {
            seen[entry] = 1;
            stack[sp++] = entry;
        }
        while (sp != 0) {
            U32 pc = stack[--sp];
            if (pc >= astore(ast)->stmt_count) continue;
            U8 op = astore(ast)->stmt_op[pc];
            if (op == static_cast<U8>(AstStmtOp::Let) || op == static_cast<U8>(AstStmtOp::Store) || op == static_cast<U8>(AstStmtOp::Halt) || op == static_cast<U8>(AstStmtOp::Return) || op == static_cast<U8>(AstStmtOp::If) || op == static_cast<U8>(AstStmtOp::Br) || op == static_cast<U8>(AstStmtOp::TailFrame) || op == static_cast<U8>(AstStmtOp::BufAlloc) || op == static_cast<U8>(AstStmtOp::BufRealloc)) {
                Status typed = type_expr(ast, astore(ast)->stmt_a[pc], &tab, error);
                if (typed != Status::Ok) return typed;
            }
            if (op == static_cast<U8>(AstStmtOp::Load) || op == static_cast<U8>(AstStmtOp::AddrStore) || op == static_cast<U8>(AstStmtOp::Store)) {
                Status typed = type_expr(ast, astore(ast)->stmt_a[pc], &tab, error);
                if (typed != Status::Ok) return typed;
                typed = type_expr(ast, astore(ast)->stmt_b[pc], &tab, error);
                if (typed != Status::Ok) return typed;
            }
            if (op == static_cast<U8>(AstStmtOp::AddrStore)) {
                Status typed = type_expr(ast, astore(ast)->stmt_c[pc], &tab, error);
                if (typed != Status::Ok) return typed;
                if (astore(ast)->stmt_c[pc] < astore(ast)->expr_count && astore(ast)->expr_op[astore(ast)->stmt_c[pc]] == static_cast<U8>(ExprOp::Buf)) {
                    ast_error(error, "buffer handle cannot be stored");
                    return Status::Parse;
                }
            }
            for (U32 a = 0; a < astore(ast)->stmt_arg_count[pc]; ++a) {
                Status typed = type_expr(ast, astore(ast)->arg_expr[astore(ast)->stmt_arg_begin[pc] + a], &tab, error);
                if (typed != Status::Ok) return typed;
            }
            if (op == static_cast<U8>(AstStmtOp::Let)) {
                if (astore(ast)->stmt_a[pc] < astore(ast)->expr_count && astore(ast)->expr_op[astore(ast)->stmt_a[pc]] == static_cast<U8>(ExprOp::Buf)) {
                    ast_error(error, "buffer handle cannot be captured");
                    return Status::Parse;
                }
                if (!fit_expr(ast, astore(ast)->stmt_a[pc], astore(ast)->stmt_type[pc], 0)) {
                    ast_error(error, "local initializer does not match its type");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::Store)) {
                U32 slot = astore(ast)->stmt_slot[pc];
                if (slot >= astore(ast)->slot_count || !fit_expr(ast, astore(ast)->stmt_a[pc], astore(ast)->slot_type[slot], 0)) {
                    ast_error(error, "store type does not match the variable");
                    return Status::Parse;
                }
                if (!slot_instance_ok(ast, slot, astore(ast)->stmt_b[pc], &tab, error)) return Status::Parse;
            } else if (op == static_cast<U8>(AstStmtOp::Return) || op == static_cast<U8>(AstStmtOp::Halt)) {
                if (astore(ast)->stmt_a[pc] < astore(ast)->expr_count && astore(ast)->expr_op[astore(ast)->stmt_a[pc]] == static_cast<U8>(ExprOp::Buf)) {
                    ast_error(error, "buffer handle cannot be captured");
                    return Status::Parse;
                }
                if (op == static_cast<U8>(AstStmtOp::Return) && !fit_expr(ast, astore(ast)->stmt_a[pc], result, 0)) {
                    ast_error(error, "return type does not match the routine");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::Call)) {
                if (!ast_sprite_none(ast_find_sprite(ast, astore(ast)->stmt_sym[pc]))) {
                    ast_error(error, "sprite calls must use tail");
                    return Status::Parse;
                }
                AstRoutineId routine = ast_find_routine(ast, astore(ast)->stmt_sym[pc]);
                if (ast_routine_none(routine) || astore(ast)->stmt_arg_count[pc] != astore(ast)->routine_param_count[ast_routine_idx(routine)]) {
                    ast_error(error, "routine call does not match its arguments");
                    return Status::Parse;
                }
                for (U32 a = 0; a < astore(ast)->stmt_arg_count[pc]; ++a) {
                    U8 want = astore(ast)->param_type[astore(ast)->routine_param_begin[ast_routine_idx(routine)] + a];
                    if (!fit_expr(ast, astore(ast)->arg_expr[astore(ast)->stmt_arg_begin[pc] + a], want, 0)) {
                        ast_error(error, "argument type does not match");
                        return Status::Parse;
                    }
                }
                if (astore(ast)->stmt_type[pc] != astore(ast)->routine_result[ast_routine_idx(routine)]) {
                    ast_error(error, "routine result does not match the local type");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::Phi)) {
                for (U32 a = 0; a < astore(ast)->stmt_arg_count[pc]; ++a) {
                    if (!fit_expr(ast, astore(ast)->arg_expr[astore(ast)->stmt_arg_begin[pc] + a], astore(ast)->stmt_type[pc], 0)) {
                        ast_error(error, "phi argument type does not match");
                        return Status::Parse;
                    }
                }
            } else if (op == static_cast<U8>(AstStmtOp::Tail)) {
                AstSpriteId callee = ast_find_sprite(ast, astore(ast)->stmt_sym[pc]);
                if (ast_sprite_none(callee)) {
                    U8 target = 0;
                    if (!name_get(&tab, astore(ast)->stmt_sym[pc], &target) || target != static_cast<U8>(AstType::Frame)) {
                        ast_error(error, "sprite call does not match its arguments");
                        return Status::Parse;
                    }
                } else if (astore(ast)->stmt_arg_count[pc] != astore(ast)->sprite_param_count[ast_sprite_idx(callee)]) {
                    ast_error(error, "sprite call does not match its arguments");
                    return Status::Parse;
                } else {
                    for (U32 a = 0; a < astore(ast)->stmt_arg_count[pc]; ++a) {
                        U8 want = astore(ast)->param_type[astore(ast)->sprite_param_begin[ast_sprite_idx(callee)] + a];
                        if (!fit_expr(ast, astore(ast)->arg_expr[astore(ast)->stmt_arg_begin[pc] + a], want, 0)) {
                            ast_error(error, "argument type does not match");
                            return Status::Parse;
                        }
                    }
                }
            } else if (op == static_cast<U8>(AstStmtOp::Load) || op == static_cast<U8>(AstStmtOp::AddrStore)) {
                U8 addr = astore(ast)->expr_type[astore(ast)->stmt_a[pc]];
                if (addr != static_cast<U8>(AstType::Addr) && addr != static_cast<U8>(AstType::Frame) && addr != static_cast<U8>(AstType::Buffer)) {
                    ast_error(error, "memory address must be addr, frame, or buffer");
                    return Status::Parse;
                }
                if (!fit_expr(ast, astore(ast)->stmt_b[pc], static_cast<U8>(AstType::Int), 0)) {
                    ast_error(error, "memory offset must be int");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::BufAlloc) || op == static_cast<U8>(AstStmtOp::BufRealloc)) {
                if (astore(ast)->stmt_c[pc] >= astore(ast)->buf_count) {
                    ast_error(error, "unknown buffer");
                    return Status::Parse;
                }
                if (!fit_expr(ast, astore(ast)->stmt_a[pc], static_cast<U8>(AstType::Int), 0)) {
                    ast_error(error, "buffer size must be int");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::BufFree)) {
                if (astore(ast)->stmt_c[pc] >= astore(ast)->buf_count) {
                    ast_error(error, "unknown buffer");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::TailFrame)) {
                if (astore(ast)->stmt_a[pc] >= astore(ast)->expr_count || astore(ast)->expr_type[astore(ast)->stmt_a[pc]] != static_cast<U8>(AstType::Frame)) {
                    ast_error(error, "tail target must be a frame instance");
                    return Status::Parse;
                }
                if (astore(ast)->stmt_arg_count[pc] == 0 || astore(ast)->expr_type[astore(ast)->arg_expr[astore(ast)->stmt_arg_begin[pc]]] != static_cast<U8>(AstType::Frame)) {
                    ast_error(error, "sprite call must pass a frame instance");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::If) || op == static_cast<U8>(AstStmtOp::Br)) {
                if (astore(ast)->expr_type[astore(ast)->stmt_a[pc]] != static_cast<U8>(AstType::Bool)) {
                    ast_error(error, "condition must be bool");
                    return Status::Parse;
                }
            }
            if (op == static_cast<U8>(AstStmtOp::Jmp) && !find_label(ast, entry, astore(ast)->stmt_sym[pc])) {
                ast_error(error, "unknown jump label");
                return Status::Parse;
            }
            if (op == static_cast<U8>(AstStmtOp::Br)) {
                if (!find_label(ast, entry, astore(ast)->stmt_sym[pc]) || !find_label(ast, entry, astore(ast)->stmt_dst[pc])) {
                    ast_error(error, "unknown branch label");
                    return Status::Parse;
                }
            }
            if (op == static_cast<U8>(AstStmtOp::If)) {
                if (!push_stmt(stack, &sp, walk_cap, seen, astore(ast)->stmt_b[pc], astore(ast)->stmt_count)) return Status::Full;
                if (!push_stmt(stack, &sp, walk_cap, seen, astore(ast)->stmt_c[pc], astore(ast)->stmt_count)) return Status::Full;
            } else if (op == static_cast<U8>(AstStmtOp::Jmp)) {
                if (!push_stmt(stack, &sp, walk_cap, seen, find_label_stmt(ast, entry, astore(ast)->stmt_sym[pc]), astore(ast)->stmt_count)) return Status::Full;
            } else if (op == static_cast<U8>(AstStmtOp::Br)) {
                if (!push_stmt(stack, &sp, walk_cap, seen, find_label_stmt(ast, entry, astore(ast)->stmt_sym[pc]), astore(ast)->stmt_count)) return Status::Full;
                if (!push_stmt(stack, &sp, walk_cap, seen, find_label_stmt(ast, entry, astore(ast)->stmt_dst[pc]), astore(ast)->stmt_count)) return Status::Full;
            }
            if (astore(ast)->stmt_next[pc] != id_none() && !push_stmt(stack, &sp, walk_cap, seen, astore(ast)->stmt_next[pc], astore(ast)->stmt_count)) return Status::Full;
        }
    }
    for (U32 lit = 0; lit < astore(ast)->expr_count; ++lit) {
        if (astore(ast)->expr_op[lit] != static_cast<U8>(ExprOp::Int)) continue;
        U8 type = astore(ast)->expr_type[lit];
        if ((type != static_cast<U8>(AstType::Int) && type != static_cast<U8>(AstType::I64)) || astore(ast)->expr_payload[lit] >= 0) continue;
        Bool used = false;
        Bool allowed = false;
        for (U32 parent = 0; parent < astore(ast)->expr_count; ++parent) {
            if (astore(ast)->expr_a[parent] == lit || astore(ast)->expr_b[parent] == lit || (astore(ast)->expr_op[parent] == static_cast<U8>(ExprOp::Select) && static_cast<U32>(astore(ast)->expr_payload[parent]) == lit)) used = true;
            if (astore(ast)->expr_a[parent] != lit) continue;
            U8 pop = astore(ast)->expr_op[parent];
            U8 ptype = astore(ast)->expr_type[parent];
            if (pop == static_cast<U8>(ExprOp::Neg) && (ptype == static_cast<U8>(AstType::Int) || ptype == static_cast<U8>(AstType::I64)) && static_cast<U64>(astore(ast)->expr_payload[lit]) == 0x8000000000000000ull) allowed = true;
            if (pop == static_cast<U8>(ExprOp::Cast) && ast_type_is_uint(ptype) && ast_literal_fits(astore(ast)->expr_payload[lit], type, ptype)) allowed = true;
        }
        for (U32 s = 0; s < astore(ast)->stmt_count; ++s) {
            if (astore(ast)->stmt_a[s] == lit || astore(ast)->stmt_b[s] == lit || astore(ast)->stmt_c[s] == lit) used = true;
            for (U32 a = 0; a < astore(ast)->stmt_arg_count[s]; ++a) {
                if (astore(ast)->arg_expr[astore(ast)->stmt_arg_begin[s] + a] == lit) used = true;
            }
        }
        if (used && !allowed) {
            ast_error(error, "integer literal is out of range");
            return Status::Parse;
        }
    }
    return Status::Ok;
}

static Status ensure_routines(Ast* ast) noexcept {
    if (astore(ast)->routine_count < astore(ast)->routine_cap) return Status::Ok;
    U32 cap = next_cap(astore(ast)->routine_cap);
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->routine_name), sizeof(SymId), astore(ast)->routine_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->routine_param_begin), sizeof(U32), astore(ast)->routine_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->routine_param_count), sizeof(U32), astore(ast)->routine_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->routine_entry), sizeof(U32), astore(ast)->routine_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->routine_result), sizeof(U8), astore(ast)->routine_cap, cap) != Status::Ok) return Status::Full;
    astore(ast)->routine_cap = cap;
    return Status::Ok;
}

AstRoutineId ast_add_routine(Ast* ast, SymId name) noexcept {
    if (ensure_routines(ast) != Status::Ok) return AstRoutineId{};
    U32 id = astore(ast)->routine_count++;
    astore(ast)->routine_name[id] = name;
    astore(ast)->routine_param_begin[id] = astore(ast)->param_count;
    astore(ast)->routine_param_count[id] = 0;
    astore(ast)->routine_entry[id] = id_none();
    astore(ast)->routine_result[id] = static_cast<U8>(AstType::Int);
    return ast_routine_from_idx(id);
}

static Status ensure_sprites(Ast* ast) noexcept {
    if (astore(ast)->sprite_count < astore(ast)->sprite_cap) return Status::Ok;
    U32 cap = next_cap(astore(ast)->sprite_cap);
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->sprite_name), sizeof(SymId), astore(ast)->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->sprite_param_begin), sizeof(U32), astore(ast)->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->sprite_param_count), sizeof(U32), astore(ast)->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->sprite_slot_begin), sizeof(U32), astore(ast)->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->sprite_slot_count), sizeof(U32), astore(ast)->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->sprite_entry), sizeof(U32), astore(ast)->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->sprite_class), sizeof(U32), astore(ast)->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->sprite_class_name), sizeof(SymId), astore(ast)->sprite_cap, cap) != Status::Ok) return Status::Full;
    astore(ast)->sprite_cap = cap;
    return Status::Ok;
}

AstSpriteId ast_add_sprite(Ast* ast, SymId name) noexcept {
    if (ensure_sprites(ast) != Status::Ok) return AstSpriteId{};
    U32 id = astore(ast)->sprite_count++;
    astore(ast)->sprite_name[id] = name;
    astore(ast)->sprite_param_begin[id] = astore(ast)->param_count;
    astore(ast)->sprite_param_count[id] = 0;
    astore(ast)->sprite_slot_begin[id] = astore(ast)->slot_count;
    astore(ast)->sprite_slot_count[id] = 0;
    astore(ast)->sprite_entry[id] = id_none();
    astore(ast)->sprite_class[id] = id_none();
    astore(ast)->sprite_class_name[id] = SymId{};
    return ast_sprite_from_idx(id);
}

static Status ensure_classes(Ast* ast) noexcept {
    if (astore(ast)->class_count < astore(ast)->class_cap) return Status::Ok;
    U32 cap = next_cap(astore(ast)->class_cap);
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->class_name), sizeof(SymId), astore(ast)->class_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->class_slot_count), sizeof(U32), astore(ast)->class_cap, cap) != Status::Ok) return Status::Full;
    astore(ast)->class_cap = cap;
    return Status::Ok;
}

AstClassId ast_add_class(Ast* ast, SymId name) noexcept {
    if (ensure_classes(ast) != Status::Ok) return AstClassId{};
    U32 id = astore(ast)->class_count++;
    astore(ast)->class_name[id] = name;
    astore(ast)->class_slot_count[id] = 0;
    return ast_class_from_idx(id);
}

static Status ensure_bufs(Ast* ast) noexcept {
    if (astore(ast)->buf_count < astore(ast)->buf_cap) return Status::Ok;
    U32 cap = next_cap(astore(ast)->buf_cap);
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->buf_name), sizeof(SymId), astore(ast)->buf_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->buf_bt), sizeof(U8), astore(ast)->buf_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->buf_kind), sizeof(U8), astore(ast)->buf_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->buf_size), sizeof(U32), astore(ast)->buf_cap, cap) != Status::Ok) return Status::Full;
    astore(ast)->buf_cap = cap;
    return Status::Ok;
}

AstBufId ast_add_buf(Ast* ast, SymId name) noexcept {
    if (ensure_bufs(ast) != Status::Ok) return AstBufId{};
    U32 id = astore(ast)->buf_count++;
    astore(ast)->buf_name[id] = name;
    astore(ast)->buf_bt[id] = static_cast<U8>(AstBindTime::Infer);
    astore(ast)->buf_kind[id] = static_cast<U8>(AstBufKind::Explicit);
    astore(ast)->buf_size[id] = 0;
    return ast_buf_from_idx(id);
}

AstParamId ast_add_param(Ast* ast, SymId name) noexcept {
    if (ast == nullptr) return AstParamId{};
    if (astore(ast)->param_count == astore(ast)->param_cap) {
        U32 cap = next_cap(astore(ast)->param_cap);
        if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->param_name), sizeof(SymId), astore(ast)->param_cap, cap) != Status::Ok) return AstParamId{};
        if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->param_type), sizeof(U8), astore(ast)->param_cap, cap) != Status::Ok) return AstParamId{};
        if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->param_class), sizeof(U32), astore(ast)->param_cap, cap) != Status::Ok) return AstParamId{};
        if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->param_class_name), sizeof(SymId), astore(ast)->param_cap, cap) != Status::Ok) return AstParamId{};
        if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->param_bt), sizeof(U8), astore(ast)->param_cap, cap) != Status::Ok) return AstParamId{};
        astore(ast)->param_cap = cap;
    }
    U32 id = astore(ast)->param_count;
    astore(ast)->param_name[id] = name;
    astore(ast)->param_type[id] = static_cast<U8>(AstType::Int);
    astore(ast)->param_class[id] = id_none();
    astore(ast)->param_class_name[id] = SymId{};
    astore(ast)->param_bt[id] = static_cast<U8>(AstBindTime::Infer);
    astore(ast)->param_count += 1;
    return ast_param_from_idx(id);
}

AstSlotId ast_add_slot(Ast* ast, SymId sprite, SymId var_name) noexcept {
    if (ast == nullptr) return AstSlotId{};
    if (astore(ast)->slot_count == astore(ast)->slot_cap) {
        U32 cap = next_cap(astore(ast)->slot_cap);
        if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->slot_sprite), sizeof(U32), astore(ast)->slot_cap, cap) != Status::Ok) return AstSlotId{};
        if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->slot_owner_name), sizeof(SymId), astore(ast)->slot_cap, cap) != Status::Ok) return AstSlotId{};
        if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->slot_name), sizeof(SymId), astore(ast)->slot_cap, cap) != Status::Ok) return AstSlotId{};
        if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->slot_class), sizeof(U32), astore(ast)->slot_cap, cap) != Status::Ok) return AstSlotId{};
        if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->slot_offset), sizeof(U32), astore(ast)->slot_cap, cap) != Status::Ok) return AstSlotId{};
        if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->slot_type), sizeof(U8), astore(ast)->slot_cap, cap) != Status::Ok) return AstSlotId{};
        if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->slot_bt), sizeof(U8), astore(ast)->slot_cap, cap) != Status::Ok) return AstSlotId{};
        if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->slot_init_data), sizeof(I64), astore(ast)->slot_cap, cap) != Status::Ok) return AstSlotId{};
        if (grow_bytes(astore(ast)->arena, reinterpret_cast<Void**>(&astore(ast)->slot_init_kind), sizeof(U8), astore(ast)->slot_cap, cap) != Status::Ok) return AstSlotId{};
        astore(ast)->slot_cap = cap;
    }
    astore(ast)->slot_sprite[astore(ast)->slot_count] = id_none();
    astore(ast)->slot_owner_name[astore(ast)->slot_count] = sprite;
    astore(ast)->slot_name[astore(ast)->slot_count] = var_name;
    astore(ast)->slot_class[astore(ast)->slot_count] = id_none();
    astore(ast)->slot_offset[astore(ast)->slot_count] = 0;
    astore(ast)->slot_type[astore(ast)->slot_count] = static_cast<U8>(AstType::Int);
    astore(ast)->slot_bt[astore(ast)->slot_count] = static_cast<U8>(AstBindTime::Infer);
    astore(ast)->slot_init_data[astore(ast)->slot_count] = 0;
    astore(ast)->slot_init_kind[astore(ast)->slot_count] = static_cast<U8>(AstValKind::Int);
    U32 id = astore(ast)->slot_count;
    astore(ast)->slot_count += 1;
    return ast_slot_from_idx(id);
}

Status ast_layout_classes(ArcState* st, Ast* ast) noexcept {
    if (st == nullptr || ast == nullptr) return Status::BadArg;
    for (U32 c = 0; c < astore(ast)->class_count; ++c) astore(ast)->class_slot_count[c] = 0;
    for (U32 i = 0; i < astore(ast)->slot_count; ++i) {
        U32 sprite = astore(ast)->slot_sprite[i];
        if (sprite >= astore(ast)->sprite_count) return Status::BadArg;
        U32 cls = astore(ast)->sprite_class[sprite];
        if (cls >= astore(ast)->class_count) return Status::BadArg;
        astore(ast)->slot_class[i] = cls;
        astore(ast)->slot_offset[i] = 1u + astore(ast)->class_slot_count[cls];
        astore(ast)->class_slot_count[cls] += 1;
    }
    return Status::Ok;
}

AstRoutineId ast_find_routine(const Ast* ast, SymId name) noexcept {
    for (U32 i = 0; i < astore(ast)->routine_count; ++i) {
        if (astore(ast)->routine_name[i] == name) return ast_routine_from_idx(i);
    }
    return AstRoutineId{};
}

AstSpriteId ast_find_sprite(const Ast* ast, SymId name) noexcept {
    for (U32 i = 0; i < astore(ast)->sprite_count; ++i) {
        if (astore(ast)->sprite_name[i] == name) return ast_sprite_from_idx(i);
    }
    return AstSpriteId{};
}

AstClassId ast_find_class(const Ast* ast, SymId name) noexcept {
    for (U32 i = 0; i < astore(ast)->class_count; ++i) {
        if (astore(ast)->class_name[i] == name) return ast_class_from_idx(i);
    }
    return AstClassId{};
}

AstBufId ast_find_buf(const Ast* ast, SymId name) noexcept {
    for (U32 i = 0; i < astore(ast)->buf_count; ++i) {
        if (astore(ast)->buf_name[i] == name) return ast_buf_from_idx(i);
    }
    return AstBufId{};
}

AstSlotId ast_find_slot(const Ast* ast, SymId sprite_name, SymId var_name) noexcept {
    for (U32 i = 0; i < astore(ast)->slot_count; ++i) {
        if (astore(ast)->slot_name[i] != var_name) continue;
        U32 owner = astore(ast)->slot_sprite[i];
        if (astore(ast)->slots_indexed) {
            if (owner < astore(ast)->sprite_count && astore(ast)->sprite_name[owner] == sprite_name) return ast_slot_from_idx(i);
        } else if (sym_eq(astore(ast)->slot_owner_name[i], sprite_name)) {
            return ast_slot_from_idx(i);
        }
    }
    return AstSlotId{};
}

} // namespace pe

