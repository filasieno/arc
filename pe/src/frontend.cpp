#include "pe/ast.hpp"
#include "pe/ast_num.hpp"
#include "pe/frontend.hpp"
#include "pe/mem.hpp"
#include "pe/parse.hpp"
#include "pe/sym.hpp"

namespace pe {

enum class Tok : U8 {
    End = 0, Ident, Int, Float, LParen, RParen, LBrace, RBrace, Comma, Semi, Eq, Plus, Minus, Star, Lt, Dot,
    Slash, Percent, Bang, Tilde, Amp, Pipe, Caret, EqEq, Ne, Le, Ge, Gt, Shl, Shr, AndAnd, OrOr, Question,
    Routine, Sprite, Stream, Var, Let, If, Then, Else, Tail, Return, Halt, Frame, Alloc, Class,
    KwInt, KwBool, KwAddr, KwI8, KwI16, KwI32, KwI64, KwU8, KwU16, KwU32, KwU64, KwF16, KwF32, KwF64,
    True, False, Label, Jmp, Br, Phi, Load, Store, Static, Dynamic, Colon, Sizeof,
    Buffer, Free, Realloc, Lazy, Fixed
};

struct Parser {
    Ast* ast;
    const Char* src;
    U32 len;
    U32 i;
    U32 line;
    U32 col;
    Tok tok;
    U32 tok_line;
    U32 tok_col;
    const Char* ident;
    U32 ident_len;
    I64 int_val;
    ParseError* error;
    U32 unit_kind;
    U32 unit_id;
    U32 unit_stmt_begin;
    Status status;
};

struct OpPrec {
    Tok tok;
    U8 left_bp;
    U8 right_bp;
    ExprOp op;
};

static const OpPrec kPrec[] = {
    {Tok::Star, 120, 121, ExprOp::Mul},
    {Tok::Slash, 120, 121, ExprOp::Div},
    {Tok::Percent, 120, 121, ExprOp::Mod},
    {Tok::Plus, 110, 111, ExprOp::Add},
    {Tok::Minus, 110, 111, ExprOp::Sub},
    {Tok::Shl, 100, 101, ExprOp::Shl},
    {Tok::Shr, 100, 101, ExprOp::Shr},
    {Tok::Lt, 90, 91, ExprOp::Lt},
    {Tok::Gt, 90, 91, ExprOp::Gt},
    {Tok::Le, 90, 91, ExprOp::Le},
    {Tok::Ge, 90, 91, ExprOp::Ge},
    {Tok::Eq, 80, 81, ExprOp::Eq},
    {Tok::EqEq, 80, 81, ExprOp::Eq},
    {Tok::Ne, 80, 81, ExprOp::Ne},
    {Tok::Amp, 70, 71, ExprOp::BitAnd},
    {Tok::Caret, 60, 61, ExprOp::BitXor},
    {Tok::Pipe, 50, 51, ExprOp::BitOr},
    {Tok::AndAnd, 40, 41, ExprOp::LogAnd},
    {Tok::OrOr, 30, 31, ExprOp::LogOr},
};

static Bool is_space(Char c) noexcept { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
static Bool is_ident_start(Char c) noexcept { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '$'; }
static Bool is_ident(Char c) noexcept { return is_ident_start(c) || (c >= '0' && c <= '9'); }

static Void set_error(Parser* p, const Char* msg) noexcept {
    if (p->status != Status::Ok) return;
    p->status = Status::Parse;
    if (p->error == nullptr) return;
    p->error->line = p->tok_line;
    p->error->col = p->tok_col;
    U32 n = 0;
    while (msg[n] != 0 && n + 1u < sizeof(p->error->message)) {
        p->error->message[n] = msg[n];
        ++n;
    }
    p->error->message[n] = 0;
}

static Tok keyword(const Char* s, U32 n) noexcept {
    struct Kw { const Char* text; Tok tok; };
    static const Kw kws[] = {
        {"routine", Tok::Routine}, {"sprite", Tok::Sprite}, {"stream", Tok::Stream}, {"var", Tok::Var}, {"let", Tok::Let},
        {"if", Tok::If}, {"then", Tok::Then}, {"else", Tok::Else}, {"tail", Tok::Tail}, {"alloc", Tok::Alloc}, {"class", Tok::Class},
        {"return", Tok::Return}, {"halt", Tok::Halt}, {"true", Tok::True}, {"false", Tok::False}, {"int", Tok::KwInt}, {"i64", Tok::KwI64},
        {"i8", Tok::KwI8}, {"i16", Tok::KwI16}, {"i32", Tok::KwI32}, {"u8", Tok::KwU8}, {"u16", Tok::KwU16}, {"u32", Tok::KwU32},
        {"u64", Tok::KwU64}, {"f16", Tok::KwF16}, {"f32", Tok::KwF32}, {"f64", Tok::KwF64}, {"bool", Tok::KwBool}, {"addr", Tok::KwAddr},
        {"label", Tok::Label}, {"jmp", Tok::Jmp}, {"br", Tok::Br}, {"phi", Tok::Phi}, {"load", Tok::Load}, {"store", Tok::Store},
        {"static", Tok::Static}, {"dynamic", Tok::Dynamic}, {"sizeof", Tok::Sizeof},
        {"buffer", Tok::Buffer}, {"free", Tok::Free}, {"realloc", Tok::Realloc},
        {"lazy", Tok::Lazy}, {"fixed", Tok::Fixed},
    };
    for (U32 i = 0; i < sizeof(kws) / sizeof(kws[0]); ++i) {
        if (mem_eq(s, n, kws[i].text, cstr_len(kws[i].text))) return kws[i].tok;
    }
    return Tok::Ident;
}

static Void lex(Parser* p) noexcept {
    while (p->i < p->len) {
        Char c = p->src[p->i];
        if (c == '/' && p->i + 1u < p->len && p->src[p->i + 1u] == '/') {
            p->i += 2;
            while (p->i < p->len && p->src[p->i] != '\n') ++p->i;
            continue;
        }
        if (!is_space(c)) break;
        if (c == '\n') { ++p->line; p->col = 1; } else ++p->col;
        ++p->i;
    }
    p->tok_line = p->line;
    p->tok_col = p->col;
    if (p->i >= p->len) { p->tok = Tok::End; return; }
    Char c = p->src[p->i];
    if (is_ident_start(c)) {
        U32 start = p->i;
        while (p->i < p->len && is_ident(p->src[p->i])) { ++p->i; ++p->col; }
        p->ident = p->src + start;
        p->ident_len = p->i - start;
        p->tok = keyword(p->ident, p->ident_len);
        return;
    }
    if (c >= '0' && c <= '9') {
        U32 start = p->i;
        U64 v = 0;
        Bool overflow = false;
        while (p->i < p->len && p->src[p->i] >= '0' && p->src[p->i] <= '9') {
            U64 digit = static_cast<U64>(p->src[p->i] - '0');
            if (v > (0xffffffffffffffffull - digit) / 10ull) overflow = true;
            else v = v * 10ull + digit;
            ++p->i;
            ++p->col;
        }
        p->int_val = static_cast<I64>(v);
        p->tok = Tok::Int;
        if (p->i < p->len && p->src[p->i] == '.' && p->i + 1u < p->len && p->src[p->i + 1u] >= '0' && p->src[p->i + 1u] <= '9') {
            double fv = 0;
            U32 at = start;
            while (at < p->len && p->src[at] >= '0' && p->src[at] <= '9') {
                fv = fv * 10.0 + static_cast<double>(p->src[at] - '0');
                ++at;
            }
            ++p->i;
            ++p->col;
            double frac = 0.1;
            while (p->i < p->len && p->src[p->i] >= '0' && p->src[p->i] <= '9') {
                fv += frac * static_cast<double>(p->src[p->i] - '0');
                frac *= 0.1;
                ++p->i;
                ++p->col;
            }
            mem_copy(&p->int_val, &fv, 8);
            p->tok = Tok::Float;
        } else if (overflow) {
            set_error(p, "integer literal is out of range");
        }
        return;
    }
    ++p->i;
    ++p->col;
    if (c == '(') p->tok = Tok::LParen;
    else if (c == ')') p->tok = Tok::RParen;
    else if (c == '{') p->tok = Tok::LBrace;
    else if (c == '}') p->tok = Tok::RBrace;
    else if (c == ',') p->tok = Tok::Comma;
    else if (c == ';') p->tok = Tok::Semi;
    else if (c == '=') {
        if (p->i < p->len && p->src[p->i] == '=') { ++p->i; ++p->col; p->tok = Tok::EqEq; }
        else p->tok = Tok::Eq;
    } else if (c == '!') {
        if (p->i < p->len && p->src[p->i] == '=') { ++p->i; ++p->col; p->tok = Tok::Ne; }
        else p->tok = Tok::Bang;
    } else if (c == '+') p->tok = Tok::Plus;
    else if (c == '-') p->tok = Tok::Minus;
    else if (c == '*') p->tok = Tok::Star;
    else if (c == '/') p->tok = Tok::Slash;
    else if (c == '%') p->tok = Tok::Percent;
    else if (c == '~') p->tok = Tok::Tilde;
    else if (c == '^') p->tok = Tok::Caret;
    else if (c == '?') p->tok = Tok::Question;
    else if (c == '&') {
        if (p->i < p->len && p->src[p->i] == '&') { ++p->i; ++p->col; p->tok = Tok::AndAnd; }
        else p->tok = Tok::Amp;
    } else if (c == '|') {
        if (p->i < p->len && p->src[p->i] == '|') { ++p->i; ++p->col; p->tok = Tok::OrOr; }
        else p->tok = Tok::Pipe;
    } else if (c == '<') {
        if (p->i < p->len && p->src[p->i] == '=') { ++p->i; ++p->col; p->tok = Tok::Le; }
        else if (p->i < p->len && p->src[p->i] == '<') { ++p->i; ++p->col; p->tok = Tok::Shl; }
        else p->tok = Tok::Lt;
    } else if (c == '>') {
        if (p->i < p->len && p->src[p->i] == '=') { ++p->i; ++p->col; p->tok = Tok::Ge; }
        else if (p->i < p->len && p->src[p->i] == '>') { ++p->i; ++p->col; p->tok = Tok::Shr; }
        else p->tok = Tok::Gt;
    }
    else if (c == '.') p->tok = Tok::Dot;
    else if (c == ':') p->tok = Tok::Colon;
    else { p->tok = Tok::End; set_error(p, "unexpected character"); }
}

static Void expect(Parser* p, Tok tok, const Char* msg) noexcept {
    if (p->status != Status::Ok) return;
    if (p->tok != tok) { set_error(p, msg); return; }
    lex(p);
}

static SymId intern_ident(Parser* p) noexcept { return sym_intern(p->ast->syms, p->ident, p->ident_len); }

static Bool name_is_local_or_param(Parser* p, SymId name) noexcept {
    if (p->unit_kind == static_cast<U32>(AstUnitKind::Sprite) && p->unit_id < p->ast->sprite_count) {
        U32 begin = p->ast->sprite_param_begin[p->unit_id];
        for (U32 i = 0; i < p->ast->sprite_param_count[p->unit_id]; ++i) {
            if (p->ast->param_name[begin + i] == name) return true;
        }
    } else if (p->unit_kind == static_cast<U32>(AstUnitKind::Routine) && p->unit_id < p->ast->routine_count) {
        U32 begin = p->ast->routine_param_begin[p->unit_id];
        for (U32 i = 0; i < p->ast->routine_param_count[p->unit_id]; ++i) {
            if (p->ast->param_name[begin + i] == name) return true;
        }
    }
    for (U32 i = p->unit_stmt_begin; i < p->ast->stmt_count; ++i) {
        U8 op = p->ast->stmt_op[i];
        if ((op == static_cast<U8>(AstStmtOp::Let) || op == static_cast<U8>(AstStmtOp::Call) || op == static_cast<U8>(AstStmtOp::Load) || op == static_cast<U8>(AstStmtOp::Phi) || op == static_cast<U8>(AstStmtOp::Alloc)) && p->ast->stmt_dst[i] == name) return true;
    }
    return false;
}

static SymId sprite_frame_name(Parser* p) noexcept {
    if (p->unit_kind != static_cast<U32>(AstUnitKind::Sprite) || p->unit_id >= p->ast->sprite_count) return kNoSym;
    if (p->ast->sprite_param_count[p->unit_id] == 0) return kNoSym;
    return p->ast->param_name[p->ast->sprite_param_begin[p->unit_id]];
}

static U32 make_slot_expr(Parser* p, SymId instance, SymId sprite, SymId var) noexcept {
    if (p->unit_kind != static_cast<U32>(AstUnitKind::Sprite) || !sym_eq(sprite, p->ast->sprite_name[p->unit_id])) {
        set_error(p, "sprite variable is private to its sprite");
        return kNone;
    }
    if (sym_none(instance)) {
        set_error(p, "sprite variable must name a frame instance");
        return kNone;
    }
    U32 slot = ast_find_slot(p->ast, sprite, var).idx;
    if (slot == kNone) {
        set_error(p, "unknown sprite variable");
        return kNone;
    }
    U32 frame = ast_add_local(p->ast, instance).idx;
    U32 expr = ast_add_expr(p->ast, ExprOp::Slot, static_cast<I64>(slot)).idx;
    if (frame == kNone || expr == kNone) return kNone;
    p->ast->expr_a[expr] = frame;
    p->ast->expr_type[frame] = static_cast<U8>(AstType::Frame);
    return expr;
}

static Bool scalar_tok(Tok tok) noexcept;
static U8 scalar_type_of(Tok tok) noexcept;

static const OpPrec* find_op(Tok tok) noexcept {
    for (U32 i = 0; i < sizeof(kPrec) / sizeof(kPrec[0]); ++i) {
        if (kPrec[i].tok == tok) return &kPrec[i];
    }
    return nullptr;
}

static U32 parse_primary(Parser* p) noexcept {
    if (p->tok == Tok::Int) {
        I64 v = p->int_val;
        lex(p);
        return ast_add_expr(p->ast, ExprOp::Int, v).idx;
    }
    if (p->tok == Tok::Float) {
        I64 bits = p->int_val;
        lex(p);
        return ast_add_expr(p->ast, ExprOp::Float, bits).idx;
    }
    if (p->tok == Tok::True || p->tok == Tok::False) {
        I64 v = p->tok == Tok::True ? 1 : 0;
        lex(p);
        U32 e = ast_add_expr(p->ast, ExprOp::Bool, v).idx;
        return e;
    }
    if (p->tok == Tok::Stream) {
        SymId name = sym_intern(p->ast->syms, "stream", 6);
        lex(p);
        U32 e = ast_add_local(p->ast, name).idx;
        p->ast->expr_type[e] = static_cast<U8>(AstType::Frame);
        return e;
    }
    if (p->tok == Tok::Ident) {
        SymId name = intern_ident(p);
        lex(p);
        if (p->tok == Tok::LParen) { set_error(p, "sprite calls must use tail; routine calls must use let"); return kNone; }
        if (p->tok == Tok::Dot) {
            lex(p);
            if (p->tok != Tok::Ident) { set_error(p, "expected variable name"); return kNone; }
            SymId second = intern_ident(p);
            lex(p);
            if (p->tok == Tok::Dot) {
                lex(p);
                if (p->tok != Tok::Ident) { set_error(p, "expected variable name"); return kNone; }
                SymId var = intern_ident(p);
                lex(p);
                return make_slot_expr(p, name, second, var);
            }
            return make_slot_expr(p, sprite_frame_name(p), name, second);
        }
        if (p->unit_kind == static_cast<U32>(AstUnitKind::Sprite)) {
            U32 slot = ast_find_slot(p->ast, p->ast->sprite_name[p->unit_id], name).idx;
            if (slot != kNone) return make_slot_expr(p, sprite_frame_name(p), p->ast->sprite_name[p->unit_id], name);
        }
        if (!name_is_local_or_param(p, name)) {
            U32 buf = ast_find_buf(p->ast, name).idx;
            if (buf != kNone) {
                U32 e = ast_add_expr(p->ast, ExprOp::Buf, static_cast<I64>(buf)).idx;
                if (e != kNone) p->ast->expr_type[e] = static_cast<U8>(AstType::Buffer);
                return e;
            }
        }
        return ast_add_local(p->ast, name).idx;
    }
    set_error(p, "expected expression");
    return kNone;
}

static U32 parse_expr_comma(Parser* p, Bool allow_comma) noexcept {
    struct Frame { U32 left; U32 mid; Tok op; U8 min_bp; U8 stage; U8 allow_comma; U8 cast_type; U8 grouped; };
    Frame stack[64];
    U32 sp = 0;
    stack[sp++] = Frame{kNone, kNone, Tok::End, 0, 0, static_cast<U8>(allow_comma ? 1 : 0), 0, 0};
    U32 result = kNone;
    while (sp != 0 && p->status == Status::Ok) {
        Frame* f = &stack[sp - 1u];
        if (f->stage == 0) {
            if (p->tok == Tok::LParen) {
                lex(p);
                if (scalar_tok(p->tok)) {
                    U8 cast_type = scalar_type_of(p->tok);
                    lex(p);
                    if (p->tok != Tok::RParen) { set_error(p, "expected )"); return kNone; }
                    lex(p);
                    f->cast_type = cast_type;
                    f->stage = 7;
                    if (sp >= 64) { set_error(p, "expression is too deep"); return kNone; }
                    stack[sp++] = Frame{kNone, kNone, Tok::End, 130, 0, f->allow_comma, 0, 0};
                    continue;
                }
                f->stage = 2;
                if (sp >= 64) { set_error(p, "expression is too deep"); return kNone; }
                stack[sp++] = Frame{kNone, kNone, Tok::End, 0, 0, 1, 0, 0};
                continue;
            }
            if (p->tok == Tok::Sizeof) {
                lex(p);
                if (p->tok == Tok::LParen) {
                    lex(p);
                    if (scalar_tok(p->tok)) {
                        U8 sized = scalar_type_of(p->tok);
                        lex(p);
                        expect(p, Tok::RParen, "expected )");
                        f->left = ast_add_expr(p->ast, ExprOp::Sizeof, static_cast<I64>(ast_type_size(sized))).idx;
                        p->ast->expr_type[f->left] = static_cast<U8>(AstType::Int);
                        f->grouped = 0;
                        f->stage = 1;
                        continue;
                    }
                    f->stage = 8;
                    if (sp >= 64) { set_error(p, "expression is too deep"); return kNone; }
                    stack[sp++] = Frame{kNone, kNone, Tok::End, 0, 0, 1, 0, 0};
                    continue;
                }
                if (scalar_tok(p->tok)) {
                    U8 sized = scalar_type_of(p->tok);
                    lex(p);
                    f->left = ast_add_expr(p->ast, ExprOp::Sizeof, static_cast<I64>(ast_type_size(sized))).idx;
                    p->ast->expr_type[f->left] = static_cast<U8>(AstType::Int);
                    f->grouped = 0;
                    f->stage = 1;
                    continue;
                }
                f->stage = 9;
                if (sp >= 64) { set_error(p, "expression is too deep"); return kNone; }
                stack[sp++] = Frame{kNone, kNone, Tok::End, 130, 0, f->allow_comma, 0, 0};
                continue;
            }
            if (p->tok == Tok::Plus || p->tok == Tok::Minus || p->tok == Tok::Bang || p->tok == Tok::Tilde) {
                f->op = p->tok;
                lex(p);
                f->stage = 4;
                if (sp >= 64) { set_error(p, "expression is too deep"); return kNone; }
                stack[sp++] = Frame{kNone, kNone, Tok::End, 130, 0, f->allow_comma, 0, 0};
                continue;
            }
            f->left = parse_primary(p);
            f->grouped = 0;
            f->stage = 1;
            continue;
        }
        if (f->stage == 2) {
            expect(p, Tok::RParen, "expected )");
            f->left = result;
            f->grouped = 1;
            f->stage = 1;
            continue;
        }
        if (f->stage == 1) {
            const OpPrec* op = find_op(p->tok);
            if (p->tok == Tok::Comma && f->allow_comma == 0) op = nullptr;
            Bool chained = f->grouped == 0 && op != nullptr && (op->left_bp == 80 || op->left_bp == 90) && f->left < p->ast->expr_count && (p->ast->expr_op[f->left] == static_cast<U8>(ExprOp::Eq) || p->ast->expr_op[f->left] == static_cast<U8>(ExprOp::Ne) || p->ast->expr_op[f->left] == static_cast<U8>(ExprOp::Lt) || p->ast->expr_op[f->left] == static_cast<U8>(ExprOp::Gt) || p->ast->expr_op[f->left] == static_cast<U8>(ExprOp::Le) || p->ast->expr_op[f->left] == static_cast<U8>(ExprOp::Ge));
            if (chained) { set_error(p, "comparisons cannot be chained"); return kNone; }
            if (op != nullptr && op->left_bp > f->min_bp) {
                f->op = p->tok;
                lex(p);
                f->stage = 3;
                if (sp >= 64) { set_error(p, "expression is too deep"); return kNone; }
                U8 next_bp = op->right_bp;
                if (op->left_bp == 80 || op->left_bp == 90) next_bp = op->left_bp;
                stack[sp++] = Frame{kNone, kNone, Tok::End, next_bp, 0, f->allow_comma, 0, 0};
                continue;
            }
            if (p->tok == Tok::Question && f->min_bp < 20) {
                lex(p);
                f->stage = 5;
                if (sp >= 64) { set_error(p, "expression is too deep"); return kNone; }
                stack[sp++] = Frame{kNone, kNone, Tok::End, 0, 0, f->allow_comma, 0, 0};
                continue;
            }
            if (p->tok == Tok::Comma && f->allow_comma != 0 && f->min_bp < 10) {
                lex(p);
                f->stage = 10;
                if (sp >= 64) { set_error(p, "expression is too deep"); return kNone; }
                stack[sp++] = Frame{kNone, kNone, Tok::End, 10, 0, f->allow_comma, 0, 0};
                continue;
            }
        }
        if (f->stage == 3) {
            const OpPrec* op = find_op(f->op);
            U32 node = ast_add_expr(p->ast, op->op, 0).idx;
            p->ast->expr_a[node] = f->left;
            p->ast->expr_b[node] = result;
            f->left = node;
            f->grouped = 0;
            f->op = f->op;
            f->stage = 1;
            continue;
        }
        if (f->stage == 4) {
            ExprOp u = ExprOp::Pos;
            if (f->op == Tok::Minus) u = ExprOp::Neg;
            else if (f->op == Tok::Bang) u = ExprOp::Not;
            else if (f->op == Tok::Tilde) u = ExprOp::BitNot;
            U32 node = ast_add_expr(p->ast, u, 0).idx;
            p->ast->expr_a[node] = result;
            f->left = node;
            f->grouped = 0;
            f->stage = 1;
            continue;
        }
        if (f->stage == 5) {
            expect(p, Tok::Colon, "expected :");
            f->mid = result;
            f->stage = 6;
            if (sp >= 64) { set_error(p, "expression is too deep"); return kNone; }
            stack[sp++] = Frame{kNone, kNone, Tok::End, 19, 0, f->allow_comma, 0, 0};
            continue;
        }
        if (f->stage == 6) {
            U32 node = ast_add_expr(p->ast, ExprOp::Select, 0).idx;
            p->ast->expr_a[node] = f->left;
            p->ast->expr_b[node] = f->mid;
            p->ast->expr_payload[node] = static_cast<I64>(result);
            f->left = node;
            f->grouped = 0;
            f->stage = 1;
            continue;
        }
        if (f->stage == 7) {
            U32 node = ast_add_expr(p->ast, ExprOp::Cast, static_cast<I64>(f->cast_type)).idx;
            p->ast->expr_a[node] = result;
            p->ast->expr_type[node] = f->cast_type;
            f->left = node;
            f->grouped = 0;
            f->stage = 1;
            continue;
        }
        if (f->stage == 8) {
            expect(p, Tok::RParen, "expected )");
            U32 node = ast_add_expr(p->ast, ExprOp::Sizeof, 0).idx;
            p->ast->expr_a[node] = result;
            p->ast->expr_type[node] = static_cast<U8>(AstType::Int);
            f->left = node;
            f->grouped = 0;
            f->stage = 1;
            continue;
        }
        if (f->stage == 9) {
            U32 node = ast_add_expr(p->ast, ExprOp::Sizeof, 0).idx;
            p->ast->expr_a[node] = result;
            p->ast->expr_type[node] = static_cast<U8>(AstType::Int);
            f->left = node;
            f->grouped = 0;
            f->stage = 1;
            continue;
        }
        if (f->stage == 10) {
            U32 node = ast_add_expr(p->ast, ExprOp::Comma, 0).idx;
            p->ast->expr_a[node] = f->left;
            p->ast->expr_b[node] = result;
            f->left = node;
            f->grouped = 0;
            f->stage = 1;
            continue;
        }
        result = f->left;
        --sp;
    }
    return result;
}

static U32 parse_expr(Parser* p) noexcept { return parse_expr_comma(p, false); }

static Void chain_stmt(Ast* ast, U32* head, U32* tail, U32 stmt) noexcept {
    if (stmt == kNone) return;
    if (*head == kNone) *head = stmt;
    else ast->stmt_next[*tail] = stmt;
    *tail = stmt;
    while (ast->stmt_next[*tail] != kNone) *tail = ast->stmt_next[*tail];
}

static U8 parse_bind_time(Parser* p) noexcept {
    if (p->tok == Tok::Static) { lex(p); return static_cast<U8>(AstBindTime::Static); }
    if (p->tok == Tok::Dynamic) { lex(p); return static_cast<U8>(AstBindTime::Dynamic); }
    return static_cast<U8>(AstBindTime::Infer);
}

static Bool scalar_tok(Tok tok) noexcept {
    return tok == Tok::KwInt || tok == Tok::KwI64 || tok == Tok::KwBool || tok == Tok::KwAddr || tok == Tok::KwI8 || tok == Tok::KwI16 || tok == Tok::KwI32 || tok == Tok::KwU8 || tok == Tok::KwU16 || tok == Tok::KwU32 || tok == Tok::KwU64 || tok == Tok::KwF16 || tok == Tok::KwF32 || tok == Tok::KwF64;
}

static U8 scalar_type_of(Tok tok) noexcept {
    if (tok == Tok::KwBool) return static_cast<U8>(AstType::Bool);
    if (tok == Tok::KwAddr) return static_cast<U8>(AstType::Addr);
    if (tok == Tok::KwI8) return static_cast<U8>(AstType::I8);
    if (tok == Tok::KwI16) return static_cast<U8>(AstType::I16);
    if (tok == Tok::KwI32) return static_cast<U8>(AstType::I32);
    if (tok == Tok::KwU8) return static_cast<U8>(AstType::U8);
    if (tok == Tok::KwU16) return static_cast<U8>(AstType::U16);
    if (tok == Tok::KwU32) return static_cast<U8>(AstType::U32);
    if (tok == Tok::KwU64) return static_cast<U8>(AstType::U64);
    if (tok == Tok::KwF16) return static_cast<U8>(AstType::F16);
    if (tok == Tok::KwF32) return static_cast<U8>(AstType::F32);
    if (tok == Tok::KwF64) return static_cast<U8>(AstType::F64);
    return static_cast<U8>(AstType::Int);
}

static Bool parse_value_type(Parser* p, U8* type) noexcept {
    if (!scalar_tok(p->tok) || p->tok == Tok::KwBool) {
        if (p->tok == Tok::KwBool) { *type = static_cast<U8>(AstType::Bool); lex(p); return true; }
        if (!scalar_tok(p->tok)) return false;
    }
    *type = scalar_type_of(p->tok);
    lex(p);
    return true;
}

static U32 parse_args(Parser* p, U32 stmt, Bool sprite_call) noexcept {
    expect(p, Tok::LParen, "expected (");
    U32 argc = 0;
    p->ast->stmt_arg_begin[stmt] = p->ast->arg_count;
    if (sprite_call && p->tok == Tok::RParen) { set_error(p, "sprite call must pass a frame instance"); return 0; }
    if (p->tok != Tok::RParen) {
        for (;;) {
            U32 expr = parse_expr(p);
            if (ast_add_arg(p->ast, ast_expr_id(expr), kNoSym) != Status::Ok) set_error(p, "out of memory");
            ++argc;
            if (p->tok == Tok::Comma) { lex(p); continue; }
            break;
        }
    }
    expect(p, Tok::RParen, "expected )");
    p->ast->stmt_arg_count[stmt] = argc;
    return argc;
}

static U32 parse_stmt(Parser* p) noexcept {
    Ast* ast = p->ast;
    if (p->tok == Tok::Label) {
        lex(p);
        if (p->tok != Tok::Ident) { set_error(p, "expected label name"); return kNone; }
        SymId name = intern_ident(p);
        lex(p);
        expect(p, Tok::Semi, "expected ;");
        U32 st = ast_add_stmt(ast, AstStmtOp::Label).idx;
        ast->stmt_dst[st] = name;
        return st;
    }
    if (p->tok == Tok::Jmp) {
        lex(p);
        if (p->tok != Tok::Ident) { set_error(p, "expected label name"); return kNone; }
        SymId name = intern_ident(p);
        lex(p);
        expect(p, Tok::Semi, "expected ;");
        U32 st = ast_add_stmt(ast, AstStmtOp::Jmp).idx;
        ast->stmt_sym[st] = name;
        return st;
    }
    if (p->tok == Tok::Br) {
        lex(p);
        U32 cond = parse_expr(p);
        expect(p, Tok::Comma, "expected ,");
        if (p->tok != Tok::Ident) { set_error(p, "expected label name"); return kNone; }
        SymId then_name = intern_ident(p);
        lex(p);
        expect(p, Tok::Comma, "expected ,");
        if (p->tok != Tok::Ident) { set_error(p, "expected label name"); return kNone; }
        SymId else_name = intern_ident(p);
        lex(p);
        expect(p, Tok::Semi, "expected ;");
        U32 st = ast_add_stmt(ast, AstStmtOp::Br).idx;
        ast->stmt_a[st] = cond;
        ast->stmt_sym[st] = then_name;
        ast->stmt_dst[st] = else_name;
        return st;
    }
    if (p->tok == Tok::Store) {
        lex(p);
        U32 addr = parse_expr(p);
        expect(p, Tok::Comma, "expected ,");
        U32 off = parse_expr(p);
        expect(p, Tok::Comma, "expected ,");
        U32 value = parse_expr(p);
        expect(p, Tok::Semi, "expected ;");
        U32 st = ast_add_stmt(ast, AstStmtOp::AddrStore).idx;
        ast->stmt_a[st] = addr;
        ast->stmt_b[st] = off;
        ast->stmt_c[st] = value;
        return st;
    }
    if (p->tok == Tok::Alloc) {
        lex(p);
        if (p->tok != Tok::Ident) { set_error(p, "alloc must name a buffer"); return kNone; }
        SymId name = intern_ident(p);
        lex(p);
        U32 buf = ast_find_buf(p->ast, name).idx;
        if (buf == kNone) { set_error(p, "unknown buffer"); return kNone; }
        expect(p, Tok::Comma, "expected ,");
        U32 size = parse_expr(p);
        expect(p, Tok::Semi, "expected ;");
        U32 st = ast_add_stmt(ast, AstStmtOp::BufAlloc).idx;
        ast->stmt_c[st] = buf;
        ast->stmt_a[st] = size;
        return st;
    }
    if (p->tok == Tok::Realloc) {
        lex(p);
        if (p->tok != Tok::Ident) { set_error(p, "realloc must name a buffer"); return kNone; }
        SymId name = intern_ident(p);
        lex(p);
        U32 buf = ast_find_buf(p->ast, name).idx;
        if (buf == kNone) { set_error(p, "unknown buffer"); return kNone; }
        expect(p, Tok::Comma, "expected ,");
        U32 size = parse_expr(p);
        expect(p, Tok::Semi, "expected ;");
        U32 st = ast_add_stmt(ast, AstStmtOp::BufRealloc).idx;
        ast->stmt_c[st] = buf;
        ast->stmt_a[st] = size;
        return st;
    }
    if (p->tok == Tok::Free) {
        lex(p);
        if (p->tok != Tok::Ident) { set_error(p, "free must name a buffer"); return kNone; }
        SymId name = intern_ident(p);
        lex(p);
        U32 buf = ast_find_buf(p->ast, name).idx;
        if (buf == kNone) { set_error(p, "unknown buffer"); return kNone; }
        expect(p, Tok::Semi, "expected ;");
        U32 st = ast_add_stmt(ast, AstStmtOp::BufFree).idx;
        ast->stmt_c[st] = buf;
        return st;
    }
    if (p->tok == Tok::Var) {
        if (p->unit_kind != static_cast<U32>(AstUnitKind::Sprite)) { set_error(p, "var is only valid in a sprite"); return kNone; }
        lex(p);
        U8 var_bt = parse_bind_time(p);
        U8 var_type = static_cast<U8>(AstType::Int);
        if (!scalar_tok(p->tok)) { set_error(p, "variable must be typed"); return kNone; }
        var_type = scalar_type_of(p->tok);
        lex(p);
        SymId var = kNoSym;
        if (p->tok != Tok::Ident) { set_error(p, "expected variable name"); return kNone; }
        SymId first = intern_ident(p);
        lex(p);
        if (p->tok == Tok::Dot) {
            lex(p);
            if (p->tok != Tok::Ident) { set_error(p, "expected variable name"); return kNone; }
            var = intern_ident(p);
            lex(p);
            if (!sym_eq(first, p->ast->sprite_name[p->unit_id])) set_error(p, "var must use this sprite name");
        } else var = first;
        if (p->tok == Tok::Eq) {
            lex(p);
            if (p->tok == Tok::Minus) lex(p);
            if (ast_type_is_int(var_type) && p->tok == Tok::Int) lex(p);
            else if (ast_type_is_float(var_type) && (p->tok == Tok::Float || p->tok == Tok::Int)) lex(p);
            else if (var_type == static_cast<U8>(AstType::Bool) && (p->tok == Tok::True || p->tok == Tok::False)) lex(p);
            else if (var_type == static_cast<U8>(AstType::Addr) && p->tok == Tok::Int) lex(p);
            else { set_error(p, "variable initializer does not match its type"); return kNone; }
        }
        expect(p, Tok::Semi, "expected ;");
        U32 slot = ast_find_slot(p->ast, p->ast->sprite_name[p->unit_id], var).idx;
        if (slot != kNone) {
            p->ast->slot_type[slot] = var_type;
            p->ast->slot_bt[slot] = var_bt;
        }
        return kNone;
    }
    if (p->tok == Tok::Let) {
        lex(p);
        U8 local_bt = parse_bind_time(p);
        U8 local_type = static_cast<U8>(AstType::Int);
        SymId frame_type_name = kNoSym;
        if (scalar_tok(p->tok)) { local_type = scalar_type_of(p->tok); lex(p); }
        else if (p->tok == Tok::Stream || p->tok == Tok::Ident) {
            frame_type_name = p->tok == Tok::Stream ? sym_intern(p->ast->syms, "stream", 6) : intern_ident(p);
            lex(p);
            if (ast_find_class(p->ast, frame_type_name).idx == kNone) { set_error(p, "local variable must be typed"); return kNone; }
            local_type = static_cast<U8>(AstType::Frame);
        } else { set_error(p, "local variable must be typed"); return kNone; }
        if (p->tok != Tok::Ident) { set_error(p, "expected local name"); return kNone; }
        SymId local = intern_ident(p);
        lex(p);
        expect(p, Tok::Eq, "expected =");
        if (p->tok == Tok::Ident) {
            U32 save_i = p->i; U32 save_line = p->line; U32 save_col = p->col; Tok save_tok = p->tok;
            const Char* save_ident = p->ident; U32 save_ident_len = p->ident_len;
            SymId callee = intern_ident(p);
            lex(p);
            if (p->tok == Tok::LParen) {
                if (ast_find_sprite(p->ast, callee).idx != kNone) { set_error(p, "sprite calls must use tail"); return kNone; }
                U32 st = ast_add_stmt(ast, AstStmtOp::Call).idx;
                ast->stmt_dst[st] = local;
                ast->stmt_type[st] = local_type;
                ast->stmt_bt[st] = local_bt;
                ast->stmt_sym[st] = callee;
                parse_args(p, st, false);
                expect(p, Tok::Semi, "expected ;");
                return st;
            }
            p->i = save_i; p->line = save_line; p->col = save_col; p->tok = save_tok; p->ident = save_ident; p->ident_len = save_ident_len;
        }
        if (p->tok == Tok::Alloc) {
            lex(p);
            SymId class_name = p->tok == Tok::Stream ? sym_intern(p->ast->syms, "stream", 6) : (p->tok == Tok::Ident ? intern_ident(p) : kNoSym);
            if (sym_none(class_name)) { set_error(p, "alloc must name a sprite class"); return kNone; }
            lex(p);
            if (local_type != static_cast<U8>(AstType::Frame) || !sym_eq(frame_type_name, class_name)) { set_error(p, "alloc class must match the local type"); return kNone; }
            expect(p, Tok::Semi, "expected ;");
            U32 st = ast_add_stmt(ast, AstStmtOp::Alloc).idx;
            ast->stmt_dst[st] = local;
            ast->stmt_type[st] = static_cast<U8>(AstType::Frame);
            ast->stmt_bt[st] = local_bt;
            ast->stmt_sym[st] = class_name;
            return st;
        }
        if (p->tok == Tok::Load) {
            lex(p);
            U8 loaded = static_cast<U8>(AstType::Int);
            if (!parse_value_type(p, &loaded)) { set_error(p, "load must name a primitive type"); return kNone; }
            U32 addr = parse_expr(p);
            expect(p, Tok::Comma, "expected ,");
            U32 off = parse_expr(p);
            if (local_type != loaded) { set_error(p, "load type does not match the local type"); return kNone; }
            expect(p, Tok::Semi, "expected ;");
            U32 st = ast_add_stmt(ast, AstStmtOp::Load).idx;
            ast->stmt_dst[st] = local;
            ast->stmt_type[st] = loaded;
            ast->stmt_bt[st] = local_bt;
            ast->stmt_a[st] = addr;
            ast->stmt_b[st] = off;
            return st;
        }
        if (p->tok == Tok::Phi) {
            lex(p);
            expect(p, Tok::LParen, "expected (");
            U32 st = ast_add_stmt(ast, AstStmtOp::Phi).idx;
            ast->stmt_dst[st] = local;
            ast->stmt_type[st] = local_type;
            ast->stmt_bt[st] = local_bt;
            ast->stmt_arg_begin[st] = ast->arg_count;
            U32 argc = 0;
            if (p->tok != Tok::RParen) {
                for (;;) {
                    if (p->tok != Tok::Ident) { set_error(p, "expected predecessor label"); return kNone; }
                    SymId pred = intern_ident(p);
                    lex(p);
                    expect(p, Tok::Colon, "expected :");
                    U32 expr = parse_expr(p);
                    ast_add_arg(ast, ast_expr_id(expr), pred);
                    ++argc;
                    if (p->tok == Tok::Comma) { lex(p); continue; }
                    break;
                }
            }
            expect(p, Tok::RParen, "expected )");
            ast->stmt_arg_count[st] = argc;
            expect(p, Tok::Semi, "expected ;");
            return st;
        }
        U32 expr = parse_expr(p);
        expect(p, Tok::Semi, "expected ;");
        U32 st = ast_add_stmt(ast, AstStmtOp::Let).idx;
        ast->stmt_dst[st] = local;
        ast->stmt_type[st] = local_type;
        ast->stmt_bt[st] = local_bt;
        ast->stmt_sym[st] = frame_type_name;
        ast->stmt_a[st] = expr;
        return st;
    }
    if (p->tok == Tok::Tail) {
        lex(p);
        if (p->tok != Tok::Ident) { set_error(p, "expected sprite name"); return kNone; }
        SymId name = intern_ident(p);
        lex(p);
        if (p->tok == Tok::Dot) {
            lex(p);
            if (p->tok != Tok::Ident) { set_error(p, "expected variable name"); return kNone; }
            SymId var = intern_ident(p);
            lex(p);
            U32 slot_expr = make_slot_expr(p, sprite_frame_name(p), name, var);
            if (slot_expr == kNone) return kNone;
            U32 st = ast_add_stmt(ast, AstStmtOp::TailFrame).idx;
            ast->stmt_a[st] = slot_expr;
            parse_args(p, st, true);
            expect(p, Tok::Semi, "expected ;");
            return st;
        }
        U32 st = ast_add_stmt(ast, AstStmtOp::Tail).idx;
        ast->stmt_sym[st] = name;
        parse_args(p, st, true);
        expect(p, Tok::Semi, "expected ;");
        return st;
    }
    if (p->tok == Tok::Return || p->tok == Tok::Halt) {
        AstStmtOp op = p->tok == Tok::Return ? AstStmtOp::Return : AstStmtOp::Halt;
        lex(p);
        U32 expr = parse_expr(p);
        expect(p, Tok::Semi, "expected ;");
        U32 st = ast_add_stmt(ast, op).idx;
        ast->stmt_a[st] = expr;
        return st;
    }
    if (p->tok == Tok::Ident) {
        SymId first = intern_ident(p);
        lex(p);
        SymId second = kNoSym;
        SymId third = kNoSym;
        U32 dots = 0;
        if (p->tok == Tok::Dot) {
            lex(p);
            if (p->tok != Tok::Ident) { set_error(p, "expected variable name"); return kNone; }
            second = intern_ident(p);
            lex(p);
            dots = 1;
            if (p->tok == Tok::Dot) {
                lex(p);
                if (p->tok != Tok::Ident) { set_error(p, "expected variable name"); return kNone; }
                third = intern_ident(p);
                lex(p);
                dots = 2;
            }
        }
        if (p->tok == Tok::LParen) { set_error(p, "sprite calls must use tail; routine calls must use let"); return kNone; }
        expect(p, Tok::Eq, "expected =");
        SymId instance = sprite_frame_name(p);
        SymId sprite = p->unit_kind == static_cast<U32>(AstUnitKind::Sprite) ? p->ast->sprite_name[p->unit_id] : kNoSym;
        SymId var = first;
        if (dots == 2) {
            instance = first;
            sprite = second;
            var = third;
        } else if (dots == 1) {
            sprite = first;
            var = second;
        } else if (p->unit_kind != static_cast<U32>(AstUnitKind::Sprite)) {
            set_error(p, "store requires sprite.var");
            return kNone;
        }
        if (p->unit_kind != static_cast<U32>(AstUnitKind::Sprite) || !sym_eq(sprite, p->ast->sprite_name[p->unit_id])) {
            set_error(p, "sprite variable is private to its sprite");
            return kNone;
        }
        if (sym_none(instance)) {
            set_error(p, "sprite variable must name a frame instance");
            return kNone;
        }
        U32 slot = ast_find_slot(p->ast, sprite, var).idx;
        if (slot == kNone) { set_error(p, "unknown sprite variable"); return kNone; }
        U32 expr = parse_expr(p);
        expect(p, Tok::Semi, "expected ;");
        U32 st = ast_add_stmt(ast, AstStmtOp::Store).idx;
        ast->stmt_slot[st] = slot;
        ast->stmt_a[st] = expr;
        ast->stmt_b[st] = ast_add_local(ast, instance).idx;
        ast->expr_type[ast->stmt_b[st]] = static_cast<U8>(AstType::Frame);
        return st;
    }
    set_error(p, "expected statement");
    return kNone;
}

static Bool push_stmt_frame(Parser* p, U32* sp) noexcept {
    if (*sp >= 64) { set_error(p, "statement nesting is too deep"); return false; }
    return true;
}

static U32 start_if(Parser* p) noexcept {
    lex(p);
    U32 cond = parse_expr(p);
    expect(p, Tok::Then, "expected then");
    U32 st = ast_add_stmt(p->ast, AstStmtOp::If).idx;
    p->ast->stmt_a[st] = cond;
    return st;
}

static U32 parse_body(Parser* p) noexcept {
    p->unit_stmt_begin = p->ast->stmt_count;
    struct Frame { U32 head; U32 tail; U32 if_stmt; U8 kind; };
    Frame stack[64];
    U32 sp = 0;
    U32 result = kNone;
    if (p->tok == Tok::LBrace) {
        lex(p);
        if (!push_stmt_frame(p, &sp)) return kNone;
        stack[sp++] = Frame{kNone, kNone, kNone, 0};
    } else if (p->tok == Tok::If) {
        U32 st = start_if(p);
        if (!push_stmt_frame(p, &sp)) return kNone;
        stack[sp++] = Frame{kNone, kNone, st, 1};
    } else return parse_stmt(p);

    while (sp != 0 && p->status == Status::Ok) {
        Frame* f = &stack[sp - 1u];
        if (f->kind == 0) {
            if (p->tok == Tok::RBrace) {
                lex(p);
                result = f->head;
                --sp;
                while (sp != 0 && stack[sp - 1u].kind != 0 && p->status == Status::Ok) {
                    if (result == kNone) { set_error(p, "empty conditional branch"); break; }
                    if (stack[sp - 1u].kind == 1) {
                        p->ast->stmt_b[stack[sp - 1u].if_stmt] = result;
                        expect(p, Tok::Else, "expected else");
                        stack[sp - 1u].kind = 2;
                        break;
                    }
                    p->ast->stmt_c[stack[sp - 1u].if_stmt] = result;
                    result = stack[sp - 1u].if_stmt;
                    --sp;
                }
                continue;
            }
            if (p->tok == Tok::If) {
                U32 st = start_if(p);
                chain_stmt(p->ast, &f->head, &f->tail, st);
                if (!push_stmt_frame(p, &sp)) return kNone;
                stack[sp++] = Frame{kNone, kNone, st, 1};
                continue;
            }
            U32 st = parse_stmt(p);
            chain_stmt(p->ast, &f->head, &f->tail, st);
            continue;
        }
        if (p->tok == Tok::LBrace) {
            lex(p);
            if (!push_stmt_frame(p, &sp)) return kNone;
            stack[sp++] = Frame{kNone, kNone, kNone, 0};
            continue;
        }
        if (p->tok == Tok::If) {
            U32 st = start_if(p);
            if (!push_stmt_frame(p, &sp)) return kNone;
            stack[sp++] = Frame{kNone, kNone, st, 1};
            continue;
        }
        U32 one = parse_stmt(p);
        if (f->kind == 1) {
            if (one == kNone) set_error(p, "empty conditional branch");
            p->ast->stmt_b[f->if_stmt] = one;
            expect(p, Tok::Else, "expected else");
            f->kind = 2;
            continue;
        }
        if (one == kNone) set_error(p, "empty conditional branch");
        p->ast->stmt_c[f->if_stmt] = one;
        result = f->if_stmt;
        --sp;
        while (sp != 0 && stack[sp - 1u].kind != 0 && p->status == Status::Ok) {
            if (stack[sp - 1u].kind == 1) {
                p->ast->stmt_b[stack[sp - 1u].if_stmt] = result;
                expect(p, Tok::Else, "expected else");
                stack[sp - 1u].kind = 2;
                break;
            }
            p->ast->stmt_c[stack[sp - 1u].if_stmt] = result;
            result = stack[sp - 1u].if_stmt;
            --sp;
        }
    }
    return result;
}

static Void parse_params(Parser* p, Bool sprite) noexcept {
    expect(p, Tok::LParen, "expected (");
    if (sprite) {
        SymId class_name = kNoSym;
        if (p->tok == Tok::Stream) class_name = sym_intern(p->ast->syms, "stream", 6);
        else if (p->tok == Tok::Ident) class_name = intern_ident(p);
        else { set_error(p, "sprite must name one frame class"); return; }
        lex(p);
        p->ast->sprite_class_name[p->unit_id] = class_name;
        SymId frame_name = kNoSym;
        if (p->tok == Tok::Stream) frame_name = sym_intern(p->ast->syms, "stream", 6);
        else if (p->tok == Tok::Ident) frame_name = intern_ident(p);
        else { set_error(p, "sprite first argument must name an instance of its frame class"); return; }
        lex(p);
        ast_add_param(p->ast, frame_name);
        p->ast->param_type[p->ast->param_count - 1u] = static_cast<U8>(AstType::Frame);
        p->ast->param_class_name[p->ast->param_count - 1u] = class_name;
        p->ast->sprite_param_count[p->unit_id] += 1;
        if (p->tok == Tok::Comma) lex(p);
        else { expect(p, Tok::RParen, "expected )"); return; }
    }
    if (p->tok != Tok::RParen) {
        for (;;) {
            U8 param_bt = parse_bind_time(p);
            U8 param_type = static_cast<U8>(AstType::Int);
            SymId param_class = kNoSym;
            if (scalar_tok(p->tok)) param_type = scalar_type_of(p->tok);
            else if (sprite && (p->tok == Tok::Stream || p->tok == Tok::Ident)) {
                param_class = p->tok == Tok::Stream ? sym_intern(p->ast->syms, "stream", 6) : intern_ident(p);
                if (ast_find_class(p->ast, param_class).idx == kNone) { set_error(p, "argument must be typed"); return; }
                param_type = static_cast<U8>(AstType::Frame);
            } else { set_error(p, "argument must be typed"); return; }
            lex(p);
            if (p->tok != Tok::Ident && p->tok != Tok::Stream) { set_error(p, "expected parameter name"); return; }
            SymId name = p->tok == Tok::Stream ? sym_intern(p->ast->syms, "stream", 6) : intern_ident(p);
            lex(p);
            ast_add_param(p->ast, name);
            p->ast->param_type[p->ast->param_count - 1u] = param_type;
            p->ast->param_class_name[p->ast->param_count - 1u] = param_class;
            p->ast->param_bt[p->ast->param_count - 1u] = param_bt;
            if (sprite) p->ast->sprite_param_count[p->unit_id] += 1;
            else p->ast->routine_param_count[p->unit_id] += 1;
            if (p->tok == Tok::Comma) { lex(p); continue; }
            break;
        }
    }
    expect(p, Tok::RParen, "expected )");
}

Status frontend_parse_ast(Ast* ast, const Char* src, U32 len, ParseError* error) noexcept {
    Parser p{};
    p.ast = ast;
    p.src = src;
    p.len = len;
    p.line = 1;
    p.col = 1;
    p.error = error;
    p.status = Status::Ok;
    lex(&p);
    while (p.tok != Tok::End && p.status == Status::Ok) {
        if (p.tok == Tok::Static || p.tok == Tok::Dynamic || p.tok == Tok::Buffer || p.tok == Tok::Lazy || p.tok == Tok::Fixed) {
            U8 bt = static_cast<U8>(AstBindTime::Infer);
            if (p.tok == Tok::Static) { bt = static_cast<U8>(AstBindTime::Static); lex(&p); }
            else if (p.tok == Tok::Dynamic) { bt = static_cast<U8>(AstBindTime::Dynamic); lex(&p); }
            U8 kind = static_cast<U8>(AstBufKind::Explicit);
            if (p.tok == Tok::Lazy) { kind = static_cast<U8>(AstBufKind::Lazy); lex(&p); }
            else if (p.tok == Tok::Fixed) { kind = static_cast<U8>(AstBufKind::Fixed); lex(&p); }
            if (p.tok != Tok::Buffer) { set_error(&p, "expected buffer"); break; }
            lex(&p);
            if (p.tok != Tok::Ident) { set_error(&p, "expected buffer name"); break; }
            SymId name = intern_ident(&p);
            lex(&p);
            if (ast_find_buf(p.ast, name).idx != kNone || ast_find_class(p.ast, name).idx != kNone || ast_find_routine(p.ast, name).idx != kNone || ast_find_sprite(p.ast, name).idx != kNone) {
                set_error(&p, "duplicate name");
                break;
            }
            U32 size = 0;
            if (kind != static_cast<U8>(AstBufKind::Explicit)) {
                if (p.tok != Tok::Comma) { set_error(&p, "expected buffer size"); break; }
                lex(&p);
                if (p.tok != Tok::Int || p.int_val < 0) { set_error(&p, "expected buffer size"); break; }
                size = static_cast<U32>(p.int_val);
                lex(&p);
            }
            U32 id = ast_add_buf(p.ast, name).idx;
            if (id == kNone) { set_error(&p, "out of memory"); break; }
            p.ast->buf_bt[id] = bt;
            p.ast->buf_kind[id] = kind;
            p.ast->buf_size[id] = size;
            expect(&p, Tok::Semi, "expected ;");
        } else if (p.tok == Tok::Class) {
            lex(&p);
            SymId name = kNoSym;
            if (p.tok == Tok::Stream) name = sym_intern(p.ast->syms, "stream", 6);
            else if (p.tok == Tok::Ident) name = intern_ident(&p);
            else { set_error(&p, "expected sprite class name"); break; }
            lex(&p);
            if (ast_find_class(p.ast, name).idx != kNone) { set_error(&p, "duplicate sprite class"); break; }
            ast_add_class(p.ast, name).idx;
            expect(&p, Tok::Semi, "expected ;");
        } else if (p.tok == Tok::Routine) {
            lex(&p);
            if (!scalar_tok(p.tok)) { set_error(&p, "routine must declare a result type"); break; }
            U8 result = scalar_type_of(p.tok);
            lex(&p);
            if (p.tok != Tok::Ident) { set_error(&p, "expected routine name"); break; }
            SymId name = intern_ident(&p);
            lex(&p);
            U32 id = ast_add_routine(p.ast, name).idx;
            p.ast->routine_result[id] = result;
            p.unit_kind = static_cast<U32>(AstUnitKind::Routine);
            p.unit_id = id;
            p.ast->routine_param_begin[id] = p.ast->param_count;
            parse_params(&p, false);
            if (id >= 256) { set_error(&p, "too many routines"); break; }
            if (ast->routine_entry == nullptr) {
                ast->routine_entry = static_cast<U32*>(arena_alloc(ast->arena, sizeof(U32) * 256, 4));
                for (U32 i = 0; i < 256; ++i) ast->routine_entry[i] = kNone;
            }
            ast->routine_entry[id] = parse_body(&p);
        } else if (p.tok == Tok::Sprite) {
            lex(&p);
            if (p.tok != Tok::Ident) { set_error(&p, "expected sprite name"); break; }
            SymId name = intern_ident(&p);
            lex(&p);
            U32 id = ast_add_sprite(p.ast, name).idx;
            p.unit_kind = static_cast<U32>(AstUnitKind::Sprite);
            p.unit_id = id;
            p.ast->sprite_param_begin[id] = p.ast->param_count;
            parse_params(&p, true);
            if (id >= 256) { set_error(&p, "too many sprites"); break; }
            if (ast->sprite_entry == nullptr) {
                ast->sprite_entry = static_cast<U32*>(arena_alloc(ast->arena, sizeof(U32) * 256, 4));
                for (U32 i = 0; i < 256; ++i) ast->sprite_entry[i] = kNone;
            }
            ast->sprite_entry[id] = parse_body(&p);
        } else {
            set_error(&p, "expected class, buffer, routine, or sprite");
            break;
        }
    }
    return p.status;
}

struct PendingSlot {
    SymId sprite_name;
    SymId var_name;
    I64 init_data;
    U8 init_kind;
    U8 type;
    U8 bt;
};

Status frontend_prescan_slots_ast(Ast* ast, const Char* src, U32 len, ParseError* error) noexcept {
    if (ast == nullptr || src == nullptr || ast->syms == nullptr) return Status::BadArg;
    Parser p{};
    p.ast = ast;
    p.src = src;
    p.len = len;
    p.line = 1;
    p.col = 1;
    p.error = error;
    p.status = Status::Ok;
    lex(&p);
    U32 pending_cap = 32;
    U32 pending_n = 0;
    PendingSlot* pending = static_cast<PendingSlot*>(arena_alloc(ast->arena, sizeof(PendingSlot) * pending_cap, alignof(PendingSlot)));
    if (pending == nullptr) return Status::Full;
    SymId current_sprite = kNoSym;
    U32 depth = 0;
    while (p.tok != Tok::End && p.status == Status::Ok) {
        if (p.tok == Tok::Sprite && depth == 0) {
            lex(&p);
            if (p.tok != Tok::Ident) {
                set_error(&p, "expected sprite name");
                break;
            }
            current_sprite = intern_ident(&p);
            lex(&p);
            continue;
        }
        if (p.tok == Tok::LBrace) {
            ++depth;
            lex(&p);
            continue;
        }
        if (p.tok == Tok::RBrace) {
            if (depth > 0) --depth;
            if (depth == 0) current_sprite = kNoSym;
            lex(&p);
            continue;
        }
        if (p.tok == Tok::Var && !sym_none(current_sprite)) {
            lex(&p);
            U8 var_bt = static_cast<U8>(AstBindTime::Infer);
            if (p.tok == Tok::Static) {
                var_bt = static_cast<U8>(AstBindTime::Static);
                lex(&p);
            } else if (p.tok == Tok::Dynamic) {
                var_bt = static_cast<U8>(AstBindTime::Dynamic);
                lex(&p);
            }
            U8 var_type = static_cast<U8>(AstType::Int);
            if (scalar_tok(p.tok)) var_type = scalar_type_of(p.tok);
            else {
                set_error(&p, "variable must be typed");
                break;
            }
            lex(&p);
            if (p.tok != Tok::Ident) {
                set_error(&p, "expected variable name");
                break;
            }
            SymId first = intern_ident(&p);
            lex(&p);
            SymId var = first;
            if (p.tok == Tok::Dot) {
                lex(&p);
                if (p.tok != Tok::Ident) {
                    set_error(&p, "expected variable name");
                    break;
                }
                var = intern_ident(&p);
                lex(&p);
            }
            if (pending_n == pending_cap) {
                U32 cap = pending_cap * 2u;
                PendingSlot* next = static_cast<PendingSlot*>(arena_alloc(ast->arena, sizeof(PendingSlot) * cap, alignof(PendingSlot)));
                if (next == nullptr) return Status::Full;
                mem_copy(next, pending, sizeof(PendingSlot) * pending_n);
                pending = next;
                pending_cap = cap;
            }
            pending[pending_n].sprite_name = current_sprite;
            pending[pending_n].var_name = var;
            pending[pending_n].init_data = 0;
            pending[pending_n].init_kind = ast_type_kind(var_type);
            pending[pending_n].type = var_type;
            pending[pending_n].bt = var_bt;
            if (p.tok == Tok::Eq) {
                lex(&p);
                Bool neg = false;
                if (p.tok == Tok::Minus) {
                    neg = true;
                    lex(&p);
                }
                if ((ast_type_is_int(var_type) || var_type == static_cast<U8>(AstType::Addr)) && p.tok == Tok::Int) {
                    I64 token = p.int_val;
                    I64 init = token;
                    Bool fits = true;
                    if (neg) init = static_cast<I64>(0ull - static_cast<U64>(token));
                    if (ast_type_is_int(var_type)) {
                        if (!neg) fits = ast_literal_fits(token, static_cast<U8>(AstType::Int), var_type);
                        else if (var_type == static_cast<U8>(AstType::Int) || var_type == static_cast<U8>(AstType::I64)) fits = token >= 0 || static_cast<U64>(token) == 0x8000000000000000ull;
                        else fits = ast_literal_fits(init, static_cast<U8>(AstType::Int), var_type);
                    }
                    if (!fits) {
                        set_error(&p, "variable initializer does not match its type");
                        break;
                    }
                    pending[pending_n].init_data = init;
                    pending[pending_n].init_kind = ast_type_kind(var_type);
                    lex(&p);
                } else if (ast_type_is_float(var_type) && !neg && (p.tok == Tok::Float || p.tok == Tok::Int)) {
                    if (p.tok == Tok::Int) {
                        double fv = static_cast<double>(p.int_val);
                        mem_copy(&pending[pending_n].init_data, &fv, 8);
                    } else pending[pending_n].init_data = p.int_val;
                    pending[pending_n].init_data = ast_float_bits_as(pending[pending_n].init_data, var_type);
                    pending[pending_n].init_kind = ast_type_kind(var_type);
                    lex(&p);
                } else if (var_type == static_cast<U8>(AstType::Bool) && !neg && p.tok == Tok::True) {
                    pending[pending_n].init_data = 1;
                    lex(&p);
                } else if (var_type == static_cast<U8>(AstType::Bool) && !neg && p.tok == Tok::False) {
                    lex(&p);
                } else {
                    set_error(&p, "variable initializer does not match its type");
                    break;
                }
            }
            ++pending_n;
            continue;
        }
        lex(&p);
    }
    if (p.status != Status::Ok) return p.status;
    ast->slot_count = 0;
    for (U32 i = 0; i < pending_n; ++i) {
        if (ast_add_slot(ast, pending[i].sprite_name, pending[i].var_name) != Status::Ok) return Status::Full;
        ast->slot_init_data[i] = pending[i].init_data;
        ast->slot_init_kind[i] = pending[i].init_kind;
        ast->slot_type[i] = pending[i].type;
        ast->slot_bt[i] = pending[i].bt;
    }
    return Status::Ok;
}


static Void attach_slots(Ast* ast) noexcept {
    for (U32 s = 0; s < ast->sprite_count; ++s) {
        ast->sprite_slot_begin[s] = 0;
        ast->sprite_slot_count[s] = 0;
    }
    U32 n = ast->slot_count;
    for (U32 i = 0; i < n; ++i) {
        U32 sprite = ast_find_sprite(ast, ast->slot_owner_name[i]).idx;
        ast->slot_sprite[i] = sprite;
        if (sprite != kNone) ast->sprite_slot_count[sprite] += 1;
    }
    ast->slots_indexed = 1;
}

Status frontend_link_ast(Ast* ast, ParseError* error) noexcept {
    if (ast == nullptr) return Status::BadArg;
    for (U32 s = 0; s < ast->sprite_count; ++s) {
        if (ast->sprite_param_count[s] == 0) {
            if (error != nullptr && error->message[0] == 0) {
                const Char* msg = "sprite must name a sprite class";
                U32 n = 0;
                while (msg[n] != 0 && n + 1u < sizeof(error->message)) { error->message[n] = msg[n]; ++n; }
                error->message[n] = 0;
            }
            return Status::Parse;
        }
        U32 cls = ast_find_class(ast, ast->sprite_class_name[s]).idx;
        if (cls == kNone) {
            if (error != nullptr && error->message[0] == 0) {
                const Char* msg = "sprite must name a defined sprite class";
                U32 n = 0;
                while (msg[n] != 0 && n + 1u < sizeof(error->message)) { error->message[n] = msg[n]; ++n; }
                error->message[n] = 0;
            }
            return Status::Parse;
        }
        ast->sprite_class[s] = cls;
        ast->param_class[ast->sprite_param_begin[s]] = cls;
        for (U32 i = 1; i < ast->sprite_param_count[s]; ++i) {
            U32 at = ast->sprite_param_begin[s] + i;
            if (ast->param_type[at] != static_cast<U8>(AstType::Frame)) continue;
            U32 pcls = ast_find_class(ast, ast->param_class_name[at]).idx;
            if (pcls == kNone) {
                if (error != nullptr && error->message[0] == 0) {
                    const Char* msg = "frame argument must name a defined frame class";
                    U32 n = 0;
                    while (msg[n] != 0 && n + 1u < sizeof(error->message)) { error->message[n] = msg[n]; ++n; }
                    error->message[n] = 0;
                }
                return Status::Parse;
            }
            ast->param_class[at] = pcls;
        }
    }
    attach_slots(ast);
    return ast_layout_classes(ast);
}

Status frontend_prescan_slots(Ast* ast, const Char* src, U32 len, ParseError* error) noexcept {
    return frontend_prescan_slots_ast(ast, src, len, error);
}

Status frontend_parse(Ast* ast, const Char* src, U32 len, ParseError* error) noexcept {
    return frontend_parse_ast(ast, src, len, error);
}

} // namespace pe
