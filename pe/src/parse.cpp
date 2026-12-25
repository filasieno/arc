#include "pe/ast.hpp"
#include "pe/bta.hpp"
#include "pe/frontend.hpp"
#include "pe/num.hpp"
#include "pe/parse.hpp"
#include "pe/scope.hpp"

namespace pe {

enum class Tok : U8 {
    End = 0,
    Ident,
    Int,
    Float,
    LParen,
    RParen,
    LBrace,
    RBrace,
    Comma,
    Semi,
    Eq,
    Plus,
    Minus,
    Star,
    Lt,
    Dot,
    Routine,
    Sprite,
    Stream,
    Var,
    Let,
    If,
    Then,
    Else,
    Tail,
    Return,
    Halt,
    Frame,
    Alloc,
    Class,
    KwInt,
    KwBool,
    KwAddr,
    KwI8,
    KwI16,
    KwI32,
    KwI64,
    KwU8,
    KwU16,
    KwU32,
    KwU64,
    KwF16,
    KwF32,
    KwF64,
    True,
    False,
    Label,
    Jmp,
    Br,
    Phi,
    Load,
    Store,
    Static,
    Dynamic,
    Colon,
};

struct Parser {
    Program* program;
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
    U32 tmp_seq;
    U8 expr_type;
    U32* local_name;
    U8* local_type;
    U32 local_count;
    U32 local_cap;
    Status status;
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
    struct Kw {
        const Char* text;
        Tok tok;
    };
    static const Kw kws[] = {
        {"routine", Tok::Routine},
        {"sprite", Tok::Sprite},
        {"stream", Tok::Stream},
        {"var", Tok::Var},
        {"let", Tok::Let},
        {"if", Tok::If},
        {"then", Tok::Then},
        {"else", Tok::Else},
        {"tail", Tok::Tail},
        {"alloc", Tok::Alloc},
        {"class", Tok::Class},
        {"return", Tok::Return},
        {"halt", Tok::Halt},
        {"true", Tok::True},
        {"false", Tok::False},
        {"int", Tok::KwInt},
        {"i64", Tok::KwI64},
        {"i8", Tok::KwI8},
        {"i16", Tok::KwI16},
        {"i32", Tok::KwI32},
        {"u8", Tok::KwU8},
        {"u16", Tok::KwU16},
        {"u32", Tok::KwU32},
        {"u64", Tok::KwU64},
        {"f16", Tok::KwF16},
        {"f32", Tok::KwF32},
        {"f64", Tok::KwF64},
        {"bool", Tok::KwBool},
        {"addr", Tok::KwAddr},
        {"label", Tok::Label},
        {"jmp", Tok::Jmp},
        {"br", Tok::Br},
        {"phi", Tok::Phi},
        {"load", Tok::Load},
        {"store", Tok::Store},
        {"static", Tok::Static},
        {"dynamic", Tok::Dynamic},
    };
    for (U32 i = 0; i < sizeof(kws) / sizeof(kws[0]); ++i) {
        if (mem_eq(s, n, kws[i].text, cstr_len(kws[i].text))) return kws[i].tok;
    }
    return Tok::Ident;
}

static Void skip(Parser* p) noexcept {
    while (p->i < p->len) {
        Char c = p->src[p->i];
        if (c == '/' && p->i + 1u < p->len && p->src[p->i + 1u] == '/') {
            p->i += 2;
            p->col += 2;
            while (p->i < p->len && p->src[p->i] != '\n') {
                ++p->i;
                ++p->col;
            }
            continue;
        }
        if (!is_space(c)) break;
        if (c == '\n') {
            ++p->line;
            p->col = 1;
        } else {
            ++p->col;
        }
        ++p->i;
    }
}

static Void lex(Parser* p) noexcept {
    skip(p);
    p->tok_line = p->line;
    p->tok_col = p->col;
    if (p->i >= p->len) {
        p->tok = Tok::End;
        return;
    }
    Char c = p->src[p->i];
    if (is_ident_start(c)) {
        U32 start = p->i;
        while (p->i < p->len && is_ident(p->src[p->i])) {
            ++p->i;
            ++p->col;
        }
        p->ident = p->src + start;
        p->ident_len = p->i - start;
        p->tok = keyword(p->ident, p->ident_len);
        return;
    }
    if (c >= '0' && c <= '9') {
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
            ++p->i;
            ++p->col;
            double frac = 0.1;
            double fv = static_cast<double>(v);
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
    else if (c == '=') p->tok = Tok::Eq;
    else if (c == '+') p->tok = Tok::Plus;
    else if (c == '-') p->tok = Tok::Minus;
    else if (c == '*') p->tok = Tok::Star;
    else if (c == '<') p->tok = Tok::Lt;
    else if (c == '.' ) p->tok = Tok::Dot;
    else if (c == ':') p->tok = Tok::Colon;
    else if (c == '/' || c == '%' || c == '!' || c == '~' || c == '&' || c == '|' || c == '^' || c == '>' || c == '?') p->tok = Tok::Star;
    else {
        p->tok = Tok::End;
        set_error(p, "unexpected character");
    }
}

static Bool eat(Parser* p, Tok tok) noexcept {
    if (p->tok != tok) return false;
    lex(p);
    return true;
}

static Bool expect(Parser* p, Tok tok, const Char* msg) noexcept {
    if (eat(p, tok)) return true;
    set_error(p, msg);
    return false;
}

static U32 intern_ident(Parser* p) noexcept {
    U32 id = program_intern(p->program, p->ident, p->ident_len);
    if (id == kNone) set_error(p, "out of memory");
    return id;
}

static U32 fresh_tmp(Parser* p) noexcept {
    Char buf[16];
    buf[0] = '$';
    buf[1] = 't';
    U32 n = p->tmp_seq++;
    U32 i = 2;
    Char tmp[12];
    U32 t = 0;
    if (n == 0) tmp[t++] = '0';
    while (n != 0) {
        tmp[t++] = static_cast<Char>('0' + (n % 10u));
        n /= 10u;
    }
    while (t != 0) buf[i++] = tmp[--t];
    U32 id = program_intern(p->program, buf, i);
    if (id == kNone) set_error(p, "out of memory");
    return id;
}

static Void chain_append(Program* program, U32* head, U32* tail, U32 stmt) noexcept {
    if (stmt == kNone) return;
    if (*head == kNone) *head = stmt;
    else program->stmt_next[*tail] = stmt;
    *tail = stmt;
    while (program->stmt_next[*tail] != kNone) *tail = program->stmt_next[*tail];
}

static U32 parse_expr_anf(Parser* p, U32* head, U32* tail) noexcept;

static U32 parse_primary_atom(Parser* p, U32* head, U32* tail) noexcept {
    if (p->tok == Tok::Int) {
        I64 v = p->int_val;
        lex(p);
        p->expr_type = static_cast<U8>(Type::Int);
        return program_add_atom(p->program, AtomOp::Int, v);
    }
    if (p->tok == Tok::Float) {
        I64 bits = p->int_val;
        lex(p);
        p->expr_type = static_cast<U8>(Type::F64);
        U32 atom = program_add_atom(p->program, AtomOp::Float, bits);
        program_set_atom_kind(p->program, atom, static_cast<U8>(ValKind::F64));
        return atom;
    }
    if (p->tok == Tok::True) {
        lex(p);
        p->expr_type = static_cast<U8>(Type::Bool);
        return program_add_atom(p->program, AtomOp::Bool, 1);
    }
    if (p->tok == Tok::False) {
        lex(p);
        p->expr_type = static_cast<U8>(Type::Bool);
        return program_add_atom(p->program, AtomOp::Bool, 0);
    }
    if (p->tok == Tok::LParen) {
        lex(p);
        U32 a = parse_expr_anf(p, head, tail);
        expect(p, Tok::RParen, "expected )");
        return a;
    }
    if (p->tok == Tok::Stream) {
        U32 name = program_intern(p->program, "stream", 6);
        lex(p);
        p->expr_type = static_cast<U8>(Type::Frame);
        return program_add_atom(p->program, AtomOp::Local, static_cast<I64>(name));
    }
    if (p->tok == Tok::Ident) {
        U32 name = intern_ident(p);
        lex(p);
        if (p->tok == Tok::LParen) {
            set_error(p, "routine call must bind with let");
            return kNone;
        }
        if (p->tok == Tok::Dot) {
            lex(p);
            if (p->tok != Tok::Ident) {
                set_error(p, "expected variable name");
                return kNone;
            }
            U32 var = intern_ident(p);
            lex(p);
            if (p->unit_kind != static_cast<U32>(UnitKind::Sprite) || name != p->program->sprite_name[p->unit_id]) {
                set_error(p, "sprite variable is private to its sprite");
                return kNone;
            }
            U32 slot = program_find_slot(p->program, name, var);
            if (slot == kNone) {
                set_error(p, "unknown sprite variable");
                return kNone;
            }
            p->expr_type = p->program->slot_type[slot];
            return program_add_atom(p->program, AtomOp::Slot, static_cast<I64>(slot));
        }
        if (p->unit_kind == static_cast<U32>(UnitKind::Sprite)) {
            U32 sprite_name = p->program->sprite_name[p->unit_id];
            U32 slot = program_find_slot(p->program, sprite_name, name);
            if (slot != kNone) {
                p->expr_type = p->program->slot_type[slot];
                return program_add_atom(p->program, AtomOp::Slot, static_cast<I64>(slot));
            }
        }
        p->expr_type = static_cast<U8>(Type::Int);
        return program_add_atom(p->program, AtomOp::Local, static_cast<I64>(name));
    }
    set_error(p, "expected expression");
    return kNone;
}

static U32 emit_bin(Parser* p, StmtOp op, U32 left, U32 right, U32* head, U32* tail) noexcept {
    U32 tmp = fresh_tmp(p);
    U32 st = program_add_stmt(p->program, op);
    if (st == kNone) {
        set_error(p, "out of memory");
        return kNone;
    }
    p->program->stmt_dst[st] = tmp;
    p->program->stmt_a[st] = left;
    p->program->stmt_b[st] = right;
    p->program->stmt_type[st] = (op == StmtOp::Eq || op == StmtOp::Lt) ? static_cast<U8>(Type::Bool) : p->expr_type;
    p->expr_type = p->program->stmt_type[st];
    chain_append(p->program, head, tail, st);
    return program_add_atom(p->program, AtomOp::Local, static_cast<I64>(tmp));
}

static U32 parse_mul_anf(Parser* p, U32* head, U32* tail) noexcept {
    U32 left = parse_primary_atom(p, head, tail);
    while (p->tok == Tok::Star && p->status == Status::Ok) {
        lex(p);
        U32 right = parse_primary_atom(p, head, tail);
        left = emit_bin(p, StmtOp::Mul, left, right, head, tail);
    }
    return left;
}

static U32 parse_add_anf(Parser* p, U32* head, U32* tail) noexcept {
    U32 left = parse_mul_anf(p, head, tail);
    while ((p->tok == Tok::Plus || p->tok == Tok::Minus) && p->status == Status::Ok) {
        StmtOp op = p->tok == Tok::Plus ? StmtOp::Add : StmtOp::Sub;
        lex(p);
        U32 right = parse_mul_anf(p, head, tail);
        left = emit_bin(p, op, left, right, head, tail);
    }
    return left;
}

static U32 parse_expr_anf(Parser* p, U32* head, U32* tail) noexcept {
    U32 left = parse_add_anf(p, head, tail);
    if ((p->tok == Tok::Eq || p->tok == Tok::Lt) && p->status == Status::Ok) {
        StmtOp op = p->tok == Tok::Eq ? StmtOp::Eq : StmtOp::Lt;
        lex(p);
        U32 right = parse_add_anf(p, head, tail);
        left = emit_bin(p, op, left, right, head, tail);
    }
    return left;
}

static U32 parse_stmt(Parser* p) noexcept;
static U32 parse_block_or_stmt(Parser* p) noexcept;

static U32 parse_call_args(Parser* p, U32 stmt, U32* head, U32* tail, Bool sprite_call) noexcept {
    expect(p, Tok::LParen, "expected (");
    U32 argc = 0;
    if (sprite_call && p->tok == Tok::RParen) {
        set_error(p, "sprite call must pass a frame instance");
        return 0;
    }
    if (p->tok != Tok::RParen) {
        for (;;) {
            U32 atom = parse_expr_anf(p, head, tail);
            if (program_add_arg(p->program, atom) != Status::Ok) set_error(p, "out of memory");
            ++argc;
            if (p->tok == Tok::Comma) {
                lex(p);
                continue;
            }
            break;
        }
    }
    expect(p, Tok::RParen, "expected )");
    p->program->stmt_arg_count[stmt] = argc;
    return argc;
}

static U32 resolve_store_slot(Parser* p, U32 first, Bool dotted, U32 second) noexcept {
    if (dotted) {
        if (p->unit_kind != static_cast<U32>(UnitKind::Sprite) || first != p->program->sprite_name[p->unit_id]) {
            set_error(p, "sprite variable is private to its sprite");
            return kNone;
        }
        U32 slot = program_find_slot(p->program, first, second);
        if (slot == kNone) set_error(p, "unknown sprite variable");
        return slot;
    }
    if (p->unit_kind != static_cast<U32>(UnitKind::Sprite)) {
        set_error(p, "store requires sprite.var");
        return kNone;
    }
    U32 sprite_name = p->program->sprite_name[p->unit_id];
    U32 slot = program_find_slot(p->program, sprite_name, first);
    if (slot == kNone) set_error(p, "unknown sprite variable");
    return slot;
}

static U32 parse_if(Parser* p) noexcept {
    lex(p);
    U32 head = kNone;
    U32 tail = kNone;
    U32 cond = parse_expr_anf(p, &head, &tail);
    expect(p, Tok::Then, "expected then");
    U32 then_pc = parse_block_or_stmt(p);
    expect(p, Tok::Else, "expected else");
    U32 else_pc = parse_block_or_stmt(p);
    if (then_pc == kNone || else_pc == kNone) set_error(p, "empty conditional branch");
    U32 st = program_add_stmt(p->program, StmtOp::If);
    p->program->stmt_a[st] = cond;
    p->program->stmt_b[st] = then_pc;
    p->program->stmt_c[st] = else_pc;
    if (head == kNone) return st;
    p->program->stmt_next[tail] = st;
    return head;
}

static Void type_error(ParseError* error, const Char* msg) noexcept;

static U8 parse_bind_time(Parser* p) noexcept {
    if (p->tok == Tok::Static) {
        lex(p);
        return static_cast<U8>(BindTime::Static);
    }
    if (p->tok == Tok::Dynamic) {
        lex(p);
        return static_cast<U8>(BindTime::Dynamic);
    }
    return static_cast<U8>(BindTime::Infer);
}

static Bool parse_value_type(Parser* p, U8* type) noexcept {
    if (p->tok == Tok::KwInt || p->tok == Tok::KwI64) *type = static_cast<U8>(Type::Int);
    else if (p->tok == Tok::KwBool) *type = static_cast<U8>(Type::Bool);
    else if (p->tok == Tok::KwAddr) *type = static_cast<U8>(Type::Addr);
    else if (p->tok == Tok::KwI8) *type = static_cast<U8>(Type::I8);
    else if (p->tok == Tok::KwI16) *type = static_cast<U8>(Type::I16);
    else if (p->tok == Tok::KwI32) *type = static_cast<U8>(Type::I32);
    else if (p->tok == Tok::KwU8) *type = static_cast<U8>(Type::U8);
    else if (p->tok == Tok::KwU16) *type = static_cast<U8>(Type::U16);
    else if (p->tok == Tok::KwU32) *type = static_cast<U8>(Type::U32);
    else if (p->tok == Tok::KwU64) *type = static_cast<U8>(Type::U64);
    else if (p->tok == Tok::KwF16) *type = static_cast<U8>(Type::F16);
    else if (p->tok == Tok::KwF32) *type = static_cast<U8>(Type::F32);
    else if (p->tok == Tok::KwF64) *type = static_cast<U8>(Type::F64);
    else return false;
    lex(p);
    return true;
}

static Bool scalar_tok(Tok tok) noexcept {
    return tok == Tok::KwInt || tok == Tok::KwI64 || tok == Tok::KwBool || tok == Tok::KwAddr || tok == Tok::KwI8 || tok == Tok::KwI16 || tok == Tok::KwI32 || tok == Tok::KwU8 || tok == Tok::KwU16 || tok == Tok::KwU32 || tok == Tok::KwU64 || tok == Tok::KwF16 || tok == Tok::KwF32 || tok == Tok::KwF64;
}

static U8 scalar_type_of(Tok tok) noexcept {
    if (tok == Tok::KwBool) return static_cast<U8>(Type::Bool);
    if (tok == Tok::KwAddr) return static_cast<U8>(Type::Addr);
    if (tok == Tok::KwI8) return static_cast<U8>(Type::I8);
    if (tok == Tok::KwI16) return static_cast<U8>(Type::I16);
    if (tok == Tok::KwI32) return static_cast<U8>(Type::I32);
    if (tok == Tok::KwU8) return static_cast<U8>(Type::U8);
    if (tok == Tok::KwU16) return static_cast<U8>(Type::U16);
    if (tok == Tok::KwU32) return static_cast<U8>(Type::U32);
    if (tok == Tok::KwU64) return static_cast<U8>(Type::U64);
    if (tok == Tok::KwF16) return static_cast<U8>(Type::F16);
    if (tok == Tok::KwF32) return static_cast<U8>(Type::F32);
    if (tok == Tok::KwF64) return static_cast<U8>(Type::F64);
    return static_cast<U8>(Type::Int);
}

static Bool stmt_is_cfg_term(U8 op) noexcept {
    return op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame) || op == static_cast<U8>(StmtOp::Return) || op == static_cast<U8>(StmtOp::Halt) || op == static_cast<U8>(StmtOp::Jmp) || op == static_cast<U8>(StmtOp::Br);
}

static U32 find_unit_label(const Program* program, U32 entry, U32 name) noexcept {
    U8* seen = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    U32* stack = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
    if (seen == nullptr || stack == nullptr) return kNone;
    mem_set(seen, 0, program->stmt_count);
    U32 sp = 0;
    if (entry != kNone) stack[sp++] = entry;
    U32 found = kNone;
    while (sp != 0) {
        U32 pc = stack[--sp];
        if (pc == kNone || pc >= program->stmt_count || seen[pc]) continue;
        seen[pc] = 1;
        U8 op = program->stmt_op[pc];
        if (op == static_cast<U8>(StmtOp::Label) && program->stmt_dst[pc] == name) {
            if (found != kNone && found != pc) return kNone;
            found = pc;
        }
        if (op == static_cast<U8>(StmtOp::If)) {
            if (program->stmt_b[pc] < program->stmt_count && !seen[program->stmt_b[pc]] && sp < program->stmt_count + 1u) stack[sp++] = program->stmt_b[pc];
            if (program->stmt_c[pc] < program->stmt_count && !seen[program->stmt_c[pc]] && sp < program->stmt_count + 1u) stack[sp++] = program->stmt_c[pc];
        } else if ((op == static_cast<U8>(StmtOp::Br) || op == static_cast<U8>(StmtOp::Jmp)) && program->stmt_b[pc] < program->stmt_count && program->stmt_op[program->stmt_b[pc]] == static_cast<U8>(StmtOp::Label)) {
            if (!seen[program->stmt_b[pc]] && sp < program->stmt_count + 1u) stack[sp++] = program->stmt_b[pc];
            if (op == static_cast<U8>(StmtOp::Br) && program->stmt_c[pc] < program->stmt_count && !seen[program->stmt_c[pc]] && sp < program->stmt_count + 1u) stack[sp++] = program->stmt_c[pc];
        }
        if (program->stmt_next[pc] != kNone && program->stmt_next[pc] < program->stmt_count && !seen[program->stmt_next[pc]] && sp < program->stmt_count + 1u) stack[sp++] = program->stmt_next[pc];
    }
    return found;
}

static U32 parse_stmt(Parser* p) noexcept {
    if (p->status != Status::Ok) return kNone;
    if (p->tok == Tok::Label) {
        lex(p);
        if (p->tok != Tok::Ident) {
            set_error(p, "expected label name");
            return kNone;
        }
        U32 name = intern_ident(p);
        lex(p);
        expect(p, Tok::Semi, "expected ;");
        U32 st = program_add_stmt(p->program, StmtOp::Label);
        p->program->stmt_dst[st] = name;
        return st;
    }
    if (p->tok == Tok::Jmp) {
        lex(p);
        if (p->tok != Tok::Ident) {
            set_error(p, "expected label name");
            return kNone;
        }
        U32 name = intern_ident(p);
        lex(p);
        expect(p, Tok::Semi, "expected ;");
        U32 st = program_add_stmt(p->program, StmtOp::Jmp);
        p->program->stmt_a[st] = name;
        return st;
    }
    if (p->tok == Tok::Br) {
        lex(p);
        U32 head = kNone;
        U32 tail = kNone;
        U32 cond = parse_expr_anf(p, &head, &tail);
        expect(p, Tok::Comma, "expected ,");
        if (p->tok != Tok::Ident) {
            set_error(p, "expected label name");
            return kNone;
        }
        U32 then_name = intern_ident(p);
        lex(p);
        expect(p, Tok::Comma, "expected ,");
        if (p->tok != Tok::Ident) {
            set_error(p, "expected label name");
            return kNone;
        }
        U32 else_name = intern_ident(p);
        lex(p);
        expect(p, Tok::Semi, "expected ;");
        U32 st = program_add_stmt(p->program, StmtOp::Br);
        p->program->stmt_a[st] = cond;
        if (program_set_br(p->program, st, then_name, else_name) != Status::Ok) {
            set_error(p, "out of memory");
            return kNone;
        }
        if (head == kNone) return st;
        p->program->stmt_next[tail] = st;
        return head;
    }
    if (p->tok == Tok::Store) {
        lex(p);
        U32 head = kNone;
        U32 tail = kNone;
        U32 addr = parse_expr_anf(p, &head, &tail);
        expect(p, Tok::Comma, "expected ,");
        U32 off = parse_expr_anf(p, &head, &tail);
        expect(p, Tok::Comma, "expected ,");
        U32 value = parse_expr_anf(p, &head, &tail);
        expect(p, Tok::Semi, "expected ;");
        U32 st = program_add_stmt(p->program, StmtOp::AddrStore);
        p->program->stmt_a[st] = addr;
        p->program->stmt_b[st] = off;
        p->program->stmt_c[st] = value;
        if (head == kNone) return st;
        p->program->stmt_next[tail] = st;
        return head;
    }
    if (p->tok == Tok::Var) {
        if (p->unit_kind != static_cast<U32>(UnitKind::Sprite)) {
            set_error(p, "var is only valid in a sprite");
            return kNone;
        }
        lex(p);
        U8 var_bt = parse_bind_time(p);
        U8 var_type = static_cast<U8>(Type::Int);
        if (scalar_tok(p->tok)) var_type = scalar_type_of(p->tok);
        else {
            set_error(p, "variable must be typed");
            return kNone;
        }
        lex(p);
        U32 var = kNone;
        if (p->tok == Tok::Ident) {
            U32 first = intern_ident(p);
            lex(p);
            if (p->tok == Tok::Dot) {
                lex(p);
                if (p->tok != Tok::Ident) {
                    set_error(p, "expected variable name");
                    return kNone;
                }
                U32 second = intern_ident(p);
                lex(p);
                if (program_find_slot(p->program, first, second) == kNone) set_error(p, "unknown sprite variable");
                if (first != p->program->sprite_name[p->unit_id]) set_error(p, "var must use this sprite name");
                var = second;
            } else {
                U32 sprite_name = p->program->sprite_name[p->unit_id];
                if (program_find_slot(p->program, sprite_name, first) == kNone) set_error(p, "unknown sprite variable");
                var = first;
            }
        } else {
            set_error(p, "expected variable name");
            return kNone;
        }
        if (p->tok == Tok::Eq) {
            lex(p);
            if (p->tok == Tok::Minus) lex(p);
            if (type_is_int(var_type) && p->tok == Tok::Int) lex(p);
            else if (type_is_float(var_type) && (p->tok == Tok::Float || p->tok == Tok::Int)) lex(p);
            else if (var_type == static_cast<U8>(Type::Bool) && (p->tok == Tok::True || p->tok == Tok::False)) lex(p);
            else if (var_type == static_cast<U8>(Type::Addr) && p->tok == Tok::Int) lex(p);
            else {
                set_error(p, "variable initializer does not match its type");
                return kNone;
            }
        }
        expect(p, Tok::Semi, "expected ;");
        U32 sprite_name = p->program->sprite_name[p->unit_id];
        U32 slot = program_find_slot(p->program, sprite_name, var);
        if (slot != kNone) {
            p->program->slot_type[slot] = var_type;
            p->program->slot_bt[slot] = var_bt;
        }
        return kNone;
    }
    if (p->tok == Tok::If) return parse_if(p);
    if (p->tok == Tok::Let) {
        lex(p);
        U8 local_bt = parse_bind_time(p);
        U8 local_type = static_cast<U8>(Type::Int);
        U32 frame_type_name = kNone;
        if (scalar_tok(p->tok)) local_type = scalar_type_of(p->tok);
        else if (p->tok == Tok::Stream || p->tok == Tok::Ident) {
            U32 type_name = p->tok == Tok::Stream ? program_intern(p->program, "stream", 6) : intern_ident(p);
            if (program_find_class(p->program, type_name) != kNone) {
                local_type = static_cast<U8>(Type::Frame);
                frame_type_name = type_name;
            } else if (p->tok == Tok::Ident) {
                set_error(p, "local variable must be typed");
                return kNone;
            } else {
                set_error(p, "local variable must be typed");
                return kNone;
            }
        } else {
            set_error(p, "local variable must be typed");
            return kNone;
        }
        lex(p);
        if (p->tok != Tok::Ident) {
            set_error(p, "expected local name");
            return kNone;
        }
        U32 local = intern_ident(p);
        lex(p);
        expect(p, Tok::Eq, "expected =");
        U32 head = kNone;
        U32 tail = kNone;
        if (p->tok == Tok::Ident) {
            // Lookahead for routine call: ident '('
            U32 save_i = p->i;
            U32 save_line = p->line;
            U32 save_col = p->col;
            Tok save_tok = p->tok;
            const Char* save_ident = p->ident;
            U32 save_ident_len = p->ident_len;
            U32 callee_name = intern_ident(p);
            lex(p);
            if (p->tok == Tok::LParen) {
                U32 st = program_add_stmt(p->program, StmtOp::Call);
                p->program->stmt_dst[st] = local;
                p->program->stmt_type[st] = local_type;
                p->program->stmt_bt[st] = local_bt;
                p->program->stmt_flags[st] = demand_flags(local_bt);
                p->program->stmt_c[st] = callee_name;
                p->program->stmt_arg_begin[st] = p->program->arg_count;
                parse_call_args(p, st, &head, &tail, false);
                expect(p, Tok::Semi, "expected ;");
                chain_append(p->program, &head, &tail, st);
                return head;
            }
            p->i = save_i;
            p->line = save_line;
            p->col = save_col;
            p->tok = save_tok;
            p->ident = save_ident;
            p->ident_len = save_ident_len;
        }
        if (p->tok == Tok::Alloc) {
            if (p->unit_kind != static_cast<U32>(UnitKind::Sprite)) {
                set_error(p, "alloc is only valid in a sprite");
                return kNone;
            }
            lex(p);
            U32 class_name = kNone;
            if (p->tok == Tok::Stream) class_name = program_intern(p->program, "stream", 6);
            else if (p->tok == Tok::Ident) class_name = intern_ident(p);
            else {
                set_error(p, "alloc must name a sprite class");
                return kNone;
            }
            lex(p);
            if (local_type != static_cast<U8>(Type::Frame) || frame_type_name != class_name) {
                set_error(p, "alloc class must match the local type");
                return kNone;
            }
            U32 st = program_add_stmt(p->program, StmtOp::Alloc);
            p->program->stmt_dst[st] = local;
            p->program->stmt_type[st] = static_cast<U8>(Type::Frame);
            p->program->stmt_bt[st] = local_bt;
            p->program->stmt_flags[st] = demand_flags(local_bt);
            p->program->stmt_c[st] = class_name;
            expect(p, Tok::Semi, "expected ;");
            chain_append(p->program, &head, &tail, st);
            return head;
        }
        if (p->tok == Tok::Load) {
            lex(p);
            U8 loaded = static_cast<U8>(Type::Int);
            if (!parse_value_type(p, &loaded)) {
                set_error(p, "load must name a primitive type");
                return kNone;
            }
            U32 addr = parse_expr_anf(p, &head, &tail);
            expect(p, Tok::Comma, "expected ,");
            U32 off = parse_expr_anf(p, &head, &tail);
            if (local_type != loaded) {
                set_error(p, "load type does not match the local type");
                return kNone;
            }
            expect(p, Tok::Semi, "expected ;");
            U32 st = program_add_stmt(p->program, StmtOp::Load);
            p->program->stmt_dst[st] = local;
            p->program->stmt_type[st] = loaded;
            p->program->stmt_bt[st] = local_bt;
            p->program->stmt_flags[st] = demand_flags(local_bt);
            p->program->stmt_a[st] = addr;
            p->program->stmt_b[st] = off;
            chain_append(p->program, &head, &tail, st);
            return head;
        }
        if (p->tok == Tok::Phi) {
            lex(p);
            expect(p, Tok::LParen, "expected (");
            U32 st = program_add_stmt(p->program, StmtOp::Phi);
            p->program->stmt_dst[st] = local;
            p->program->stmt_type[st] = local_type;
            p->program->stmt_bt[st] = local_bt;
            p->program->stmt_flags[st] = demand_flags(local_bt);
            p->program->stmt_arg_begin[st] = p->program->arg_count;
            U32 argc = 0;
            if (p->tok != Tok::RParen) {
                for (;;) {
                    if (p->tok != Tok::Ident) {
                        set_error(p, "expected predecessor label");
                        return kNone;
                    }
                    U32 pred = intern_ident(p);
                    lex(p);
                    expect(p, Tok::Colon, "expected :");
                    U32 atom = parse_expr_anf(p, &head, &tail);
                    if (program_add_phi_arg(p->program, atom, pred) != Status::Ok) set_error(p, "out of memory");
                    ++argc;
                    if (p->tok == Tok::Comma) {
                        lex(p);
                        continue;
                    }
                    break;
                }
            }
            expect(p, Tok::RParen, "expected )");
            p->program->stmt_arg_count[st] = argc;
            expect(p, Tok::Semi, "expected ;");
            chain_append(p->program, &head, &tail, st);
            return head;
        }
        if (p->tok == Tok::Frame) {
            set_error(p, "allocate a frame instance with alloc");
            return kNone;
        }
        U32 atom = parse_expr_anf(p, &head, &tail);
        expect(p, Tok::Semi, "expected ;");
        U32 st = program_add_stmt(p->program, StmtOp::Let);
        p->program->stmt_dst[st] = local;
        p->program->stmt_type[st] = local_type;
        p->program->stmt_bt[st] = local_bt;
        p->program->stmt_flags[st] = demand_flags(local_bt);
        p->program->stmt_c[st] = frame_type_name;
        p->program->stmt_a[st] = atom;
        chain_append(p->program, &head, &tail, st);
        return head;
    }
    if (p->tok == Tok::Tail) {
        if (p->unit_kind != static_cast<U32>(UnitKind::Sprite)) {
            set_error(p, "only a sprite may tail-call a sprite");
            return kNone;
        }
        lex(p);
        if (p->tok != Tok::Ident) {
            set_error(p, "expected sprite name");
            return kNone;
        }
        U32 name = intern_ident(p);
        lex(p);
        U32 head = kNone;
        U32 tail = kNone;
        if (p->tok == Tok::Dot) {
            lex(p);
            if (p->tok != Tok::Ident) {
                set_error(p, "expected variable name");
                return kNone;
            }
            U32 var = intern_ident(p);
            lex(p);
            if (name != p->program->sprite_name[p->unit_id]) {
                set_error(p, "sprite variable is private to its sprite");
                return kNone;
            }
            U32 slot = program_find_slot(p->program, name, var);
            if (slot == kNone) {
                set_error(p, "unknown sprite variable");
                return kNone;
            }
            U32 st = program_add_stmt(p->program, StmtOp::TailFrame);
            p->program->stmt_a[st] = program_add_atom(p->program, AtomOp::Slot, static_cast<I64>(slot));
            p->program->stmt_arg_begin[st] = p->program->arg_count;
            parse_call_args(p, st, &head, &tail, true);
            expect(p, Tok::Semi, "expected ;");
            chain_append(p->program, &head, &tail, st);
            return head;
        }
        U32 st = program_add_stmt(p->program, StmtOp::Tail);
        p->program->stmt_c[st] = name;
        p->program->stmt_arg_begin[st] = p->program->arg_count;
        parse_call_args(p, st, &head, &tail, true);
        expect(p, Tok::Semi, "expected ;");
        chain_append(p->program, &head, &tail, st);
        return head;
    }
    if (p->tok == Tok::Return) {
        if (p->unit_kind != static_cast<U32>(UnitKind::Routine)) {
            set_error(p, "return is only valid in a routine");
            return kNone;
        }
        lex(p);
        U32 head = kNone;
        U32 tail = kNone;
        U32 atom = parse_expr_anf(p, &head, &tail);
        expect(p, Tok::Semi, "expected ;");
        U32 st = program_add_stmt(p->program, StmtOp::Return);
        p->program->stmt_a[st] = atom;
        chain_append(p->program, &head, &tail, st);
        return head;
    }
    if (p->tok == Tok::Halt) {
        if (p->unit_kind != static_cast<U32>(UnitKind::Sprite)) {
            set_error(p, "halt is only valid in a sprite");
            return kNone;
        }
        lex(p);
        U32 head = kNone;
        U32 tail = kNone;
        U32 atom = parse_expr_anf(p, &head, &tail);
        expect(p, Tok::Semi, "expected ;");
        U32 st = program_add_stmt(p->program, StmtOp::Halt);
        p->program->stmt_a[st] = atom;
        chain_append(p->program, &head, &tail, st);
        return head;
    }
    if (p->tok == Tok::Ident) {
        U32 first = intern_ident(p);
        lex(p);
        Bool dotted = false;
        U32 second = kNone;
        if (p->tok == Tok::Dot) {
            lex(p);
            if (p->tok != Tok::Ident) {
                set_error(p, "expected variable name");
                return kNone;
            }
            second = intern_ident(p);
            lex(p);
            dotted = true;
        }
        if (p->tok == Tok::LParen) {
            set_error(p, "sprite calls must use tail; routine calls must use let");
            return kNone;
        }
        expect(p, Tok::Eq, "expected =");
        U32 slot = resolve_store_slot(p, first, dotted, second);
        U32 head = kNone;
        U32 tail = kNone;
        U32 atom = parse_expr_anf(p, &head, &tail);
        expect(p, Tok::Semi, "expected ;");
        U32 st = program_add_stmt(p->program, StmtOp::Store);
        p->program->stmt_dst[st] = slot;
        p->program->stmt_a[st] = atom;
        chain_append(p->program, &head, &tail, st);
        return head;
    }
    set_error(p, "expected statement");
    return kNone;
}

static U32 parse_block_or_stmt(Parser* p) noexcept {
    if (p->tok == Tok::LBrace) {
        lex(p);
        U32 head = kNone;
        U32 tail = kNone;
        while (p->tok != Tok::RBrace && p->tok != Tok::End && p->status == Status::Ok) {
            U32 st = parse_stmt(p);
            chain_append(p->program, &head, &tail, st);
        }
        expect(p, Tok::RBrace, "expected }");
        return head;
    }
    return parse_stmt(p);
}

static Void parse_params(Parser* p, Bool sprite) noexcept {
    expect(p, Tok::LParen, "expected (");
    if (sprite) {
        U32 class_name = kNone;
        if (p->tok == Tok::Stream) class_name = program_intern(p->program, "stream", 6);
        else if (p->tok == Tok::Ident) class_name = intern_ident(p);
        else {
            set_error(p, "sprite must name one frame class");
            return;
        }
        lex(p);
        p->program->sprite_class[p->unit_id] = class_name;
        U32 frame_name = kNone;
        if (p->tok == Tok::Stream) frame_name = program_intern(p->program, "stream", 6);
        else if (p->tok == Tok::Ident) frame_name = intern_ident(p);
        else {
            set_error(p, "sprite first argument must name an instance of its frame class");
            return;
        }
        lex(p);
        if (program_add_param(p->program, frame_name) != Status::Ok) set_error(p, "out of memory");
        p->program->param_type[p->program->param_count - 1u] = static_cast<U8>(Type::Frame);
        p->program->param_class[p->program->param_count - 1u] = class_name;
        p->program->sprite_param_count[p->unit_id] += 1;
        if (p->tok == Tok::Comma) lex(p);
        else {
            expect(p, Tok::RParen, "expected )");
            return;
        }
    }
    if (p->tok != Tok::RParen) {
        for (;;) {
            U8 param_bt = parse_bind_time(p);
            U8 param_type = static_cast<U8>(Type::Int);
            U32 param_class = kNone;
            if (scalar_tok(p->tok)) param_type = scalar_type_of(p->tok);
            else if (sprite && (p->tok == Tok::Stream || p->tok == Tok::Ident)) {
                param_class = p->tok == Tok::Stream ? program_intern(p->program, "stream", 6) : intern_ident(p);
                if (program_find_class(p->program, param_class) == kNone) {
                    set_error(p, "argument must be typed");
                    return;
                }
                param_type = static_cast<U8>(Type::Frame);
            } else {
                set_error(p, "argument must be typed");
                return;
            }
            lex(p);
            if (p->tok != Tok::Ident && p->tok != Tok::Stream) {
                set_error(p, "expected parameter name");
                return;
            }
            U32 name = p->tok == Tok::Stream ? program_intern(p->program, "stream", 6) : intern_ident(p);
            lex(p);
            if (program_add_param(p->program, name) != Status::Ok) set_error(p, "out of memory");
            p->program->param_type[p->program->param_count - 1u] = param_type;
            p->program->param_class[p->program->param_count - 1u] = param_class;
            p->program->param_bt[p->program->param_count - 1u] = param_bt;
            if (sprite) p->program->sprite_param_count[p->unit_id] += 1;
            else p->program->routine_param_count[p->unit_id] += 1;
            if (p->tok == Tok::Comma) {
                lex(p);
                continue;
            }
            break;
        }
    }
    expect(p, Tok::RParen, "expected )");
}

static Void parse_routine(Parser* p) noexcept {
    lex(p);
    U8 result = static_cast<U8>(Type::Int);
    if (scalar_tok(p->tok) && p->tok != Tok::KwAddr) result = scalar_type_of(p->tok);
    else if (p->tok == Tok::KwAddr) result = static_cast<U8>(Type::Addr);
    else {
        set_error(p, "routine must declare a result type");
        return;
    }
    lex(p);
    if (p->tok != Tok::Ident) {
        set_error(p, "expected routine name");
        return;
    }
    U32 name = intern_ident(p);
    lex(p);
    if (program_find_routine(p->program, name) != kNone || program_find_sprite(p->program, name) != kNone) {
        set_error(p, "duplicate name");
        return;
    }
    U32 id = program_add_routine(p->program, name);
    p->program->routine_result[id] = result;
    p->unit_kind = static_cast<U32>(UnitKind::Routine);
    p->unit_id = id;
    parse_params(p, false);
    U32 entry = parse_block_or_stmt(p);
    p->program->routine_entry[id] = entry;
}

static U32 parse_class_name(Parser* p) noexcept {
    if (p->tok == Tok::Stream) {
        U32 name = program_intern(p->program, "stream", 6);
        lex(p);
        return name;
    }
    if (p->tok == Tok::Ident) {
        U32 name = intern_ident(p);
        lex(p);
        return name;
    }
    set_error(p, "expected sprite class name");
    return kNone;
}

static Void parse_class(Parser* p) noexcept {
    lex(p);
    U32 name = parse_class_name(p);
    if (name == kNone) return;
    if (program_find_class(p->program, name) != kNone) {
        set_error(p, "duplicate sprite class");
        return;
    }
    if (program_add_class(p->program, name) == kNone) set_error(p, "out of memory");
    expect(p, Tok::Semi, "expected ;");
}

static Void parse_sprite(Parser* p) noexcept {
    lex(p);
    if (p->tok != Tok::Ident) {
        set_error(p, "expected sprite name");
        return;
    }
    U32 name = intern_ident(p);
    lex(p);
    if (program_find_routine(p->program, name) != kNone || program_find_sprite(p->program, name) != kNone) {
        set_error(p, "duplicate name");
        return;
    }
    U32 id = program_add_sprite(p->program, name);
    p->unit_kind = static_cast<U32>(UnitKind::Sprite);
    p->unit_id = id;
    parse_params(p, true);
    U32 entry = parse_block_or_stmt(p);
    p->program->sprite_entry[id] = entry;
}

struct PendingSlot {
    U32 sprite_name;
    U32 var_name;
    I64 init_data;
    U8 init_kind;
    U8 type;
    U8 bt;
};

static Status prescan_slots(Program* program, const Char* src, U32 len, ParseError* error) noexcept {
    Parser p{};
    p.program = program;
    p.src = src;
    p.len = len;
    p.line = 1;
    p.col = 1;
    p.error = error;
    p.status = Status::Ok;
    lex(&p);
    U32 pending_cap = 32;
    U32 pending_n = 0;
    PendingSlot* pending = static_cast<PendingSlot*>(arena_alloc(program->arena, sizeof(PendingSlot) * pending_cap, alignof(PendingSlot)));
    if (pending == nullptr) return Status::Full;
    U32 current_sprite = kNone;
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
            if (depth == 0) current_sprite = kNone;
            lex(&p);
            continue;
        }
        if (p.tok == Tok::Var && current_sprite != kNone) {
            lex(&p);
            U8 var_bt = static_cast<U8>(BindTime::Infer);
            if (p.tok == Tok::Static) {
                var_bt = static_cast<U8>(BindTime::Static);
                lex(&p);
            } else if (p.tok == Tok::Dynamic) {
                var_bt = static_cast<U8>(BindTime::Dynamic);
                lex(&p);
            }
            U8 var_type = static_cast<U8>(Type::Int);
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
            U32 first = intern_ident(&p);
            lex(&p);
            U32 var = first;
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
                PendingSlot* next = static_cast<PendingSlot*>(arena_alloc(program->arena, sizeof(PendingSlot) * cap, alignof(PendingSlot)));
                if (next == nullptr) return Status::Full;
                mem_copy(next, pending, sizeof(PendingSlot) * pending_n);
                pending = next;
                pending_cap = cap;
            }
            pending[pending_n].sprite_name = current_sprite;
            pending[pending_n].var_name = var;
            pending[pending_n].init_data = 0;
            pending[pending_n].init_kind = type_kind(var_type);
            pending[pending_n].type = var_type;
            pending[pending_n].bt = var_bt;
            if (p.tok == Tok::Eq) {
                lex(&p);
                Bool neg = false;
                if (p.tok == Tok::Minus) {
                    neg = true;
                    lex(&p);
                }
                if ((type_is_int(var_type) || var_type == static_cast<U8>(Type::Addr)) && p.tok == Tok::Int) {
                    I64 token = p.int_val;
                    I64 init = token;
                    Bool fits = true;
                    if (neg) init = static_cast<I64>(0ull - static_cast<U64>(token));
                    if (type_is_int(var_type)) {
                        if (!neg) fits = literal_fits(token, static_cast<U8>(Type::Int), var_type);
                        else if (var_type == static_cast<U8>(Type::Int) || var_type == static_cast<U8>(Type::I64)) fits = token >= 0 || static_cast<U64>(token) == 0x8000000000000000ull;
                        else fits = literal_fits(init, static_cast<U8>(Type::Int), var_type);
                    }
                    if (!fits) {
                        set_error(&p, "variable initializer does not match its type");
                        break;
                    }
                    pending[pending_n].init_data = init;
                    pending[pending_n].init_kind = type_kind(var_type);
                    lex(&p);
                } else if (type_is_float(var_type) && !neg && (p.tok == Tok::Float || p.tok == Tok::Int)) {
                    if (p.tok == Tok::Int) {
                        double fv = static_cast<double>(p.int_val);
                        mem_copy(&pending[pending_n].init_data, &fv, 8);
                    } else pending[pending_n].init_data = p.int_val;
                    pending[pending_n].init_data = float_bits_as(pending[pending_n].init_data, var_type);
                    pending[pending_n].init_kind = type_kind(var_type);
                    lex(&p);
                } else if (var_type == static_cast<U8>(Type::Bool) && !neg && p.tok == Tok::True) {
                    pending[pending_n].init_data = 1;
                    lex(&p);
                } else if (var_type == static_cast<U8>(Type::Bool) && !neg && p.tok == Tok::False) {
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
    program->slot_count = 0;
    for (U32 i = 0; i < pending_n; ++i) {
        if (program_add_slot(program, kNone, pending[i].var_name) != Status::Ok) return Status::Full;
        program->slot_sprite[i] = pending[i].sprite_name;
        program->slot_init_data[i] = pending[i].init_data;
        program->slot_init_kind[i] = pending[i].init_kind;
        program->slot_type[i] = pending[i].type;
        program->slot_bt[i] = pending[i].bt;
    }
    return Status::Ok;
}

static Status resolve_calls(Program* program, ParseError* error) noexcept {
    for (U32 i = 0; i < program->stmt_count; ++i) {
        U8 op = program->stmt_op[i];
        if (op == static_cast<U8>(StmtOp::Call)) {
            if (program_find_sprite(program, program->stmt_c[i]) != kNone) {
                if (error != nullptr) {
                    const Char* msg = "sprite calls must use tail";
                    U32 n = 0;
                    while (msg[n] != 0 && n + 1u < sizeof(error->message)) {
                        error->message[n] = msg[n];
                        ++n;
                    }
                    error->message[n] = 0;
                }
                return Status::Parse;
            }
            U32 routine = program_find_routine(program, program->stmt_c[i]);
            if (routine == kNone) {
                if (error != nullptr) {
                    error->message[0] = 'u';
                    error->message[1] = 'n';
                    error->message[2] = 'k';
                    error->message[3] = 'n';
                    error->message[4] = 'o';
                    error->message[5] = 'w';
                    error->message[6] = 'n';
                    error->message[7] = ' ';
                    error->message[8] = 'r';
                    error->message[9] = 'o';
                    error->message[10] = 'u';
                    error->message[11] = 't';
                    error->message[12] = 'i';
                    error->message[13] = 'n';
                    error->message[14] = 'e';
                    error->message[15] = 0;
                }
                return Status::Parse;
            }
            program->stmt_c[i] = routine;
        } else if (op == static_cast<U8>(StmtOp::Let) && program->stmt_type[i] == static_cast<U8>(Type::Frame)) {
            U32 cls = program_find_class(program, program->stmt_c[i]);
            if (cls == kNone) {
                if (error != nullptr) {
                    const Char* msg = "unknown sprite class";
                    U32 n = 0;
                    while (msg[n] != 0 && n + 1u < sizeof(error->message)) {
                        error->message[n] = msg[n];
                        ++n;
                    }
                    error->message[n] = 0;
                }
                return Status::Parse;
            }
            program->stmt_c[i] = cls;
        } else if (op == static_cast<U8>(StmtOp::Alloc)) {
            U32 cls = program_find_class(program, program->stmt_c[i]);
            if (cls == kNone) {
                if (error != nullptr) {
                    const Char* msg = "unknown sprite class";
                    U32 n = 0;
                    while (msg[n] != 0 && n + 1u < sizeof(error->message)) {
                        error->message[n] = msg[n];
                        ++n;
                    }
                    error->message[n] = 0;
                }
                return Status::Parse;
            }
            program->stmt_c[i] = cls;
        } else if (op == static_cast<U8>(StmtOp::Frame) || op == static_cast<U8>(StmtOp::Tail)) {
            U32 sprite = program_find_sprite(program, program->stmt_c[i]);
            if (sprite == kNone && op == static_cast<U8>(StmtOp::Tail)) {
                program->stmt_op[i] = static_cast<U8>(StmtOp::TailFrame);
                program->stmt_a[i] = program_add_atom(program, AtomOp::Local, static_cast<I64>(program->stmt_c[i]));
                program->stmt_c[i] = kNone;
                continue;
            }
            if (sprite == kNone) {
                if (error != nullptr) {
                    const Char* msg = "unknown sprite";
                    U32 n = 0;
                    while (msg[n] != 0 && n + 1u < sizeof(error->message)) {
                        error->message[n] = msg[n];
                        ++n;
                    }
                    error->message[n] = 0;
                }
                return Status::Parse;
            }
            program->stmt_c[i] = sprite;
        }
    }
    return Status::Ok;
}

static Status resolve_unit_labels(Program* program, U32 entry, ParseError* error) noexcept {
    U8* seen = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    U32* stack = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
    if (seen == nullptr || stack == nullptr) return Status::Full;
    mem_set(seen, 0, program->stmt_count);
    U32 sp = 0;
    if (entry != kNone) stack[sp++] = entry;
    while (sp != 0) {
        U32 pc = stack[--sp];
        if (pc == kNone || pc >= program->stmt_count || seen[pc]) continue;
        seen[pc] = 1;
        U8 op = program->stmt_op[pc];
        if (op == static_cast<U8>(StmtOp::Jmp)) {
            U32 target = kNone;
            if (program->stmt_a[pc] != kNone) target = find_unit_label(program, entry, program->stmt_a[pc]);
            if (target == kNone && program->stmt_b[pc] < program->stmt_count && program->stmt_op[program->stmt_b[pc]] == static_cast<U8>(StmtOp::Label)) target = program->stmt_b[pc];
            if (target == kNone) {
                type_error(error, "unknown jump label");
                return Status::Parse;
            }
            program->stmt_b[pc] = target;
            if (target < program->stmt_count && !seen[target] && sp < program->stmt_count + 1u) stack[sp++] = target;
        } else if (op == static_cast<U8>(StmtOp::Br)) {
            U32 then_pc = kNone;
            U32 else_pc = kNone;
            if (program->stmt_arg_count[pc] == 2) {
                then_pc = find_unit_label(program, entry, program->arg_pred[program->stmt_arg_begin[pc]]);
                else_pc = find_unit_label(program, entry, program->arg_pred[program->stmt_arg_begin[pc] + 1u]);
            } else {
                if (program->stmt_b[pc] < program->stmt_count && program->stmt_op[program->stmt_b[pc]] == static_cast<U8>(StmtOp::Label)) then_pc = program->stmt_b[pc];
                else then_pc = find_unit_label(program, entry, program->stmt_b[pc]);
                if (program->stmt_c[pc] < program->stmt_count && program->stmt_op[program->stmt_c[pc]] == static_cast<U8>(StmtOp::Label)) else_pc = program->stmt_c[pc];
                else else_pc = find_unit_label(program, entry, program->stmt_c[pc]);
            }
            if (then_pc == kNone || else_pc == kNone) {
                type_error(error, "unknown branch label");
                return Status::Parse;
            }
            program->stmt_b[pc] = then_pc;
            program->stmt_c[pc] = else_pc;
            if (then_pc < program->stmt_count && !seen[then_pc] && sp < program->stmt_count + 1u) stack[sp++] = then_pc;
            if (else_pc < program->stmt_count && !seen[else_pc] && sp < program->stmt_count + 1u) stack[sp++] = else_pc;
        } else if (op == static_cast<U8>(StmtOp::Phi)) {
            for (U32 i = 0; i < program->stmt_arg_count[pc]; ++i) {
                U32 at = program->stmt_arg_begin[pc] + i;
                U32 pred_name = program->arg_pred[at];
                U32 pred = kNone;
                if (pred_name != kNone) {
                    pred = find_unit_label(program, entry, pred_name);
                    if (pred == kNone) {
                        const Char* text = program_name(program, pred_name);
                        if (!(text[0] == 'e' && text[1] == 'n' && text[2] == 't' && text[3] == 'r' && text[4] == 'y' && text[5] == 0)) {
                            type_error(error, "unknown phi predecessor");
                            return Status::Parse;
                        }
                    }
                }
                program->arg_pred[at] = pred;
            }
        }
        if (op == static_cast<U8>(StmtOp::If)) {
            if (program->stmt_b[pc] < program->stmt_count && !seen[program->stmt_b[pc]] && sp < program->stmt_count + 1u) stack[sp++] = program->stmt_b[pc];
            if (program->stmt_c[pc] < program->stmt_count && !seen[program->stmt_c[pc]] && sp < program->stmt_count + 1u) stack[sp++] = program->stmt_c[pc];
        }
        if (program->stmt_next[pc] != kNone && program->stmt_next[pc] < program->stmt_count && !seen[program->stmt_next[pc]] && sp < program->stmt_count + 1u) {
            stack[sp++] = program->stmt_next[pc];
        }
    }
    return Status::Ok;
}

Status program_resolve_labels(Program* program, ParseError* error) noexcept {
    if (program == nullptr) return Status::BadArg;
    for (U32 r = 0; r < program->routine_count; ++r) {
        Status st = resolve_unit_labels(program, program->routine_entry[r], error);
        if (st != Status::Ok) return st;
    }
    for (U32 s = 0; s < program->sprite_count; ++s) {
        Status st = resolve_unit_labels(program, program->sprite_entry[s], error);
        if (st != Status::Ok) return st;
    }
    return Status::Ok;
}

static Void attach_slots(Program* program) noexcept {
    for (U32 s = 0; s < program->sprite_count; ++s) {
        program->sprite_slot_begin[s] = program->slot_count;
        program->sprite_slot_count[s] = 0;
    }
    U32 n = program->slot_count;
    for (U32 s = 0; s < program->sprite_count; ++s) {
        program->sprite_slot_begin[s] = 0;
        program->sprite_slot_count[s] = 0;
    }
    for (U32 i = 0; i < n; ++i) {
        U32 sprite_name = program->slot_sprite[i];
        program->slot_owner_name[i] = sprite_name;
        U32 sprite = program_find_sprite(program, sprite_name);
        program->slot_sprite[i] = sprite;
        if (sprite != kNone) program->sprite_slot_count[sprite] += 1;
    }
    for (U32 s = 0; s < program->sprite_count; ++s) program->sprite_origin[s] = s;
    program->slots_indexed = 1;
}

static Void type_error(ParseError* error, const Char* msg) noexcept {
    if (error == nullptr || error->message[0] != 0) return;
    U32 n = 0;
    while (msg[n] != 0 && n + 1u < sizeof(error->message)) {
        error->message[n] = msg[n];
        ++n;
    }
    error->message[n] = 0;
}

struct TypeEnv {
    U32* name;
    U8* type;
    U32 count;
    U32 cap;
};

static Status type_env_bind(Program* program, TypeEnv* env, U32 name, U8 type) noexcept {
    if (env->count == env->cap) {
        U32 cap = env->cap == 0 ? 8u : env->cap * 2u;
        U32* names = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * cap, 4));
        U8* types = static_cast<U8*>(arena_alloc(program->arena, cap, 1));
        if (names == nullptr || types == nullptr) return Status::Full;
        for (U32 i = 0; i < env->count; ++i) {
            names[i] = env->name[i];
            types[i] = env->type[i];
        }
        env->name = names;
        env->type = types;
        env->cap = cap;
    }
    env->name[env->count] = name;
    env->type[env->count] = type;
    env->count += 1;
    return Status::Ok;
}

static Bool type_env_get(const TypeEnv* env, U32 name, U8* type) noexcept {
    for (U32 i = env->count; i > 0; --i) {
        if (env->name[i - 1u] == name) {
            *type = env->type[i - 1u];
            return true;
        }
    }
    return false;
}

static Bool atom_type(const Program* program, U32 scope, U32 atom, U8* type) noexcept {
    if (atom >= program->atom_count) return false;
    U8 op = program->atom_op[atom];
    if (op == static_cast<U8>(AtomOp::Int)) {
        *type = program->atom_kind[atom];
        return true;
    }
    if (op == static_cast<U8>(AtomOp::Float)) {
        *type = program->atom_kind[atom];
        return true;
    }
    if (op == static_cast<U8>(AtomOp::Bool)) {
        *type = static_cast<U8>(Type::Bool);
        return true;
    }
    if (op == static_cast<U8>(AtomOp::Slot)) {
        U32 slot = static_cast<U32>(program->atom_payload[atom]);
        if (slot >= program->slot_count) return false;
        U8 frame_type = 0;
        U32 frame_class = kNone;
        if (program->atom_frame[atom] == kNone || !scope_name_type(program, scope, program->atom_frame[atom], &frame_type) || frame_type != static_cast<U8>(Type::Frame)) return false;
        if (!scope_name_class(program, scope, program->atom_frame[atom], &frame_class) || frame_class != program->slot_class[slot]) return false;
        *type = program->slot_type[slot];
        return true;
    }
    if (op == static_cast<U8>(AtomOp::Local)) return scope_name_type(program, scope, static_cast<U32>(program->atom_payload[atom]), type);
    if (op == static_cast<U8>(AtomOp::Buf)) {
        U32 buf = static_cast<U32>(program->atom_payload[atom]);
        if (buf >= program->buf_count) return false;
        *type = static_cast<U8>(Type::Buffer);
        return true;
    }
    return false;
}

static Bool type_assignable(U8 got, U8 want) noexcept {
    if (got == want) return true;
    if (literal_fits(0, got, want) && (got == static_cast<U8>(Type::Int) || type_is_float(got))) return got != want ? false : true;
    return want == static_cast<U8>(Type::Addr) && got == static_cast<U8>(Type::Frame);
}

static Void coerce_literal(Program* program, U32 atom, U8 want) noexcept {
    if (atom >= program->atom_count) return;
    U8 op = program->atom_op[atom];
    if (op != static_cast<U8>(AtomOp::Int) && op != static_cast<U8>(AtomOp::Float)) return;
    if (program->atom_kind[atom] == type_kind(want)) return;
    if (!literal_fits(program->atom_payload[atom], program->atom_kind[atom], want)) return;
    if (type_is_float(want)) {
        Value in{program->atom_payload[atom], program->atom_kind[atom]};
        Value out{};
        if (!num_cast(in, want, &out)) return;
        program->atom_op[atom] = static_cast<U8>(AtomOp::Float);
        program->atom_payload[atom] = out.data;
        program->atom_kind[atom] = out.kind;
        return;
    }
    program->atom_kind[atom] = type_kind(want);
}

static Bool atom_assignable(const Program* program, U32 scope, U32 atom, U8 want) noexcept {
    U8 got = 0;
    if (!atom_type(program, scope, atom, &got)) return false;
    if (atom < program->atom_count && (program->atom_op[atom] == static_cast<U8>(AtomOp::Int) || program->atom_op[atom] == static_cast<U8>(AtomOp::Float))) {
        return literal_fits(program->atom_payload[atom], got, want);
    }
    if (got == want) return true;
    return type_assignable(got, want);
}

static Bool atom_is_literal(const Program* program, U32 atom) noexcept {
    if (atom >= program->atom_count) return false;
    U8 op = program->atom_op[atom];
    return op == static_cast<U8>(AtomOp::Int) || op == static_cast<U8>(AtomOp::Float);
}

static U32 local_definition(const Program* program, U32 name) noexcept {
    for (U32 pc = 0; pc < program->stmt_count; ++pc) {
        U8 op = program->stmt_op[pc];
        if (op == static_cast<U8>(StmtOp::Label) || op == static_cast<U8>(StmtOp::Store) || op == static_cast<U8>(StmtOp::AddrStore)) continue;
        if (program->stmt_dst[pc] == name) return pc;
    }
    return kNone;
}

static Bool fit_atom(Program* program, U32 scope, U32 atom, U8 want, U32 depth) noexcept {
    if (depth > program->stmt_count) return false;
    if (atom_assignable(program, scope, atom, want)) {
        coerce_literal(program, atom, want);
        return true;
    }
    if (atom >= program->atom_count || program->atom_op[atom] != static_cast<U8>(AtomOp::Local)) return false;
    U32 def = local_definition(program, static_cast<U32>(program->atom_payload[atom]));
    if (def == kNone) return false;
    U8 op = program->stmt_op[def];
    Bool integer_fit = op == static_cast<U8>(StmtOp::Mod) || op == static_cast<U8>(StmtOp::Shl) || op == static_cast<U8>(StmtOp::Shr) || op == static_cast<U8>(StmtOp::BitAnd) || op == static_cast<U8>(StmtOp::BitXor) || op == static_cast<U8>(StmtOp::BitOr) || op == static_cast<U8>(StmtOp::BitNot);
    if (op == static_cast<U8>(StmtOp::Neg) && (want == static_cast<U8>(Type::Int) || want == static_cast<U8>(Type::I64))) {
        U32 inner = program->stmt_a[def];
        if (inner < program->atom_count && program->atom_op[inner] == static_cast<U8>(AtomOp::Int) && program->atom_payload[inner] < 0 && static_cast<U64>(program->atom_payload[inner]) == 0x8000000000000000ull) {
            program->atom_kind[inner] = type_kind(want);
            program->stmt_type[def] = want;
            return true;
        }
    }
    if (stmt_is_num_fit(op) && type_is_num(want) && (!integer_fit || type_is_int(want))) {
        if (!fit_atom(program, scope, program->stmt_a[def], want, depth + 1u)) return false;
        if (stmt_is_bin(op) && !fit_atom(program, scope, program->stmt_b[def], want, depth + 1u)) return false;
        program->stmt_type[def] = want;
        return true;
    }
    if (op == static_cast<U8>(StmtOp::Select)) {
        if (!fit_atom(program, scope, program->stmt_b[def], want, depth + 1u)) return false;
        if (!fit_atom(program, scope, program->stmt_c[def], want, depth + 1u)) return false;
        program->stmt_type[def] = want;
        return true;
    }
    if (op == static_cast<U8>(StmtOp::Comma)) return fit_atom(program, scope, program->stmt_b[def], want, depth + 1u);
    return false;
}

static Bool addr_type(U8 type) noexcept { return type == static_cast<U8>(Type::Addr) || type == static_cast<U8>(Type::Frame) || type == static_cast<U8>(Type::Buffer); }

static Status type_env_copy(Program* program, TypeEnv* dst, const TypeEnv* src) noexcept {
    *dst = TypeEnv{};
    for (U32 i = 0; i < src->count; ++i) {
        if (type_env_bind(program, dst, src->name[i], src->type[i]) != Status::Ok) return Status::Full;
    }
    return Status::Ok;
}

static Status typecheck_one(Program* program, U32 pc, U32 scope, U8 result, ParseError* error, U32* next_a, U32* next_b, Bool* stop) noexcept {
    *next_a = kNone;
    *next_b = kNone;
    *stop = false;
    U8 op = program->stmt_op[pc];
    if (op == static_cast<U8>(StmtOp::Label)) {
        *next_a = program->stmt_next[pc];
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
        U8 cond = 0;
        if (!atom_type(program, scope, program->stmt_a[pc], &cond) || cond != static_cast<U8>(Type::Bool)) {
            type_error(error, "condition must be bool");
            return Status::Parse;
        }
        *next_a = program->stmt_b[pc];
        *next_b = program->stmt_c[pc];
        *stop = true;
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::Jmp)) {
        if (program->stmt_b[pc] >= program->stmt_count) {
            type_error(error, "unknown jump label");
            return Status::Parse;
        }
        *next_a = program->stmt_b[pc];
        *stop = true;
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::Let) || stmt_is_bin(op) || stmt_is_unary(op) || stmt_is_cast(op) || stmt_is_sizeof(op) || stmt_is_comma(op) || op == static_cast<U8>(StmtOp::Select) || op == static_cast<U8>(StmtOp::Call) || op == static_cast<U8>(StmtOp::Alloc) || op == static_cast<U8>(StmtOp::Load) || op == static_cast<U8>(StmtOp::Phi)) {
        if (op == static_cast<U8>(StmtOp::Let)) {
            U8 got = 0;
                if (atom_type(program, scope, program->stmt_a[pc], &got) && got == static_cast<U8>(Type::Buffer)) {
                    type_error(error, "buffer handle cannot be captured");
                    return Status::Parse;
                }
                if (!fit_atom(program, scope, program->stmt_a[pc], program->stmt_type[pc], 0)) {
                    type_error(error, "local initializer does not match its type");
                    return Status::Parse;
                }
        }
        if (stmt_is_unary(op)) {
            U8 a = 0;
            if (!atom_type(program, scope, program->stmt_a[pc], &a)) {
                type_error(error, "unknown value");
                return Status::Parse;
            }
            if (op == static_cast<U8>(StmtOp::Not) && a != static_cast<U8>(Type::Bool)) {
                type_error(error, "logical operand must be bool");
                return Status::Parse;
            }
            if (op == static_cast<U8>(StmtOp::BitNot) && !type_is_int(a)) {
                type_error(error, "bitwise operand must be integer");
                return Status::Parse;
            }
            if ((op == static_cast<U8>(StmtOp::Neg) || op == static_cast<U8>(StmtOp::Pos)) && !type_is_num(a)) {
                type_error(error, "arithmetic operand must be numeric");
                return Status::Parse;
            }
            program->stmt_type[pc] = op == static_cast<U8>(StmtOp::Not) ? static_cast<U8>(Type::Bool) : a;
        }
        if (op == static_cast<U8>(StmtOp::Select)) {
            U8 cond = 0;
            U8 yes = 0;
            U8 no = 0;
            if (!atom_type(program, scope, program->stmt_a[pc], &cond) || cond != static_cast<U8>(Type::Bool) || !atom_type(program, scope, program->stmt_b[pc], &yes) || !atom_type(program, scope, program->stmt_c[pc], &no)) {
                type_error(error, "conditional expression types do not match");
                return Status::Parse;
            }
            U8 want = yes;
            if (yes != no) {
                if (fit_atom(program, scope, program->stmt_c[pc], yes, 0)) want = yes;
                else if (fit_atom(program, scope, program->stmt_b[pc], no, 0)) want = no;
                else {
                    type_error(error, "conditional expression types do not match");
                    return Status::Parse;
                }
            }
            program->stmt_type[pc] = want;
        }
        if (stmt_is_cast(op)) {
            U8 from = 0;
            if (!atom_type(program, scope, program->stmt_a[pc], &from)) {
                type_error(error, "unknown value");
                return Status::Parse;
            }
            Bool ident_addr = from == program->stmt_type[pc] && (from == static_cast<U8>(Type::Addr) || from == static_cast<U8>(Type::Frame));
            Bool from_ok = type_is_num(from) || from == static_cast<U8>(Type::Bool) || ident_addr;
            Bool want_ok = type_is_num(program->stmt_type[pc]) || program->stmt_type[pc] == static_cast<U8>(Type::Bool) || ident_addr;
            if (!from_ok || !want_ok) {
                type_error(error, "cast types are incompatible");
                return Status::Parse;
            }
        }
        if (stmt_is_sizeof(op)) {
            U8 from = 0;
            if (program->stmt_a[pc] != kNone && !atom_type(program, scope, program->stmt_a[pc], &from)) {
                type_error(error, "unknown value");
                return Status::Parse;
            }
            program->stmt_type[pc] = static_cast<U8>(Type::Int);
        }
        if (stmt_is_comma(op)) {
            U8 left = 0;
            U8 right = 0;
            if (!atom_type(program, scope, program->stmt_a[pc], &left) || !atom_type(program, scope, program->stmt_b[pc], &right)) {
                type_error(error, "unknown value");
                return Status::Parse;
            }
            program->stmt_type[pc] = right;
        }
        if (op == static_cast<U8>(StmtOp::LogAnd) || op == static_cast<U8>(StmtOp::LogOr)) {
            U8 a = 0;
            U8 b = 0;
            if (!atom_type(program, scope, program->stmt_a[pc], &a) || !atom_type(program, scope, program->stmt_b[pc], &b) || a != static_cast<U8>(Type::Bool) || b != static_cast<U8>(Type::Bool)) {
                type_error(error, "logical operands must be bool");
                return Status::Parse;
            }
            program->stmt_type[pc] = static_cast<U8>(Type::Bool);
        }
        if (stmt_is_bin(op) && op != static_cast<U8>(StmtOp::Eq) && op != static_cast<U8>(StmtOp::Ne) && op != static_cast<U8>(StmtOp::LogAnd) && op != static_cast<U8>(StmtOp::LogOr)) {
            U8 a = 0;
            U8 b = 0;
            Bool integer_only = op == static_cast<U8>(StmtOp::Mod) || op == static_cast<U8>(StmtOp::Shl) || op == static_cast<U8>(StmtOp::Shr) || op == static_cast<U8>(StmtOp::BitAnd) || op == static_cast<U8>(StmtOp::BitXor) || op == static_cast<U8>(StmtOp::BitOr);
                if (!atom_type(program, scope, program->stmt_a[pc], &a) || !atom_type(program, scope, program->stmt_b[pc], &b) || (integer_only ? (!type_is_int(a) || !type_is_int(b)) : (!type_is_num(a) || !type_is_num(b)))) {
                    type_error(error, integer_only ? "integer operands required" : "arithmetic operands must be numeric");
                    return Status::Parse;
                }
                U8 want = 0;
                if (!atom_is_literal(program, program->stmt_a[pc]) && type_is_num(a) && fit_atom(program, scope, program->stmt_b[pc], a, 0)) want = a;
                else if (!atom_is_literal(program, program->stmt_b[pc]) && type_is_num(b) && fit_atom(program, scope, program->stmt_a[pc], b, 0)) want = b;
                else if (a == b && type_is_num(a)) want = a;
                else if (fit_atom(program, scope, program->stmt_a[pc], a, 0) && fit_atom(program, scope, program->stmt_b[pc], a, 0)) want = a;
                else {
                    type_error(error, "arithmetic operands must have the same numeric type");
                    return Status::Parse;
                }
                if (!stmt_is_cmp(op)) program->stmt_type[pc] = want;
                else program->stmt_type[pc] = static_cast<U8>(Type::Bool);
        }
        if (op == static_cast<U8>(StmtOp::Eq) || op == static_cast<U8>(StmtOp::Ne)) {
            U8 a = 0;
            U8 b = 0;
                if (!atom_type(program, scope, program->stmt_a[pc], &a) || !atom_type(program, scope, program->stmt_b[pc], &b)) {
                    type_error(error, "equality operands must have the same primitive type");
                    return Status::Parse;
                }
                U8 want = a;
                if (atom_is_literal(program, program->stmt_a[pc])) want = b;
                if (!fit_atom(program, scope, program->stmt_a[pc], want, 0) || !fit_atom(program, scope, program->stmt_b[pc], want, 0)) {
                    type_error(error, "equality operands must have the same primitive type");
                    return Status::Parse;
                }
            }
            if (op == static_cast<U8>(StmtOp::Call)) {
            U32 routine = program->stmt_c[pc];
            if (routine >= program->routine_count || program->stmt_arg_count[pc] != program->routine_param_count[routine]) {
                type_error(error, "routine call does not match its arguments");
                return Status::Parse;
            }
            for (U32 i = 0; i < program->stmt_arg_count[pc]; ++i) {
                U8 got = 0;
                U8 want = program->param_type[program->routine_param_begin[routine] + i];
                    if (!fit_atom(program, scope, program->arg_atom[program->stmt_arg_begin[pc] + i], want, 0)) {
                        type_error(error, "argument type does not match");
                        return Status::Parse;
                    }
                }
                if (program->stmt_type[pc] != program->routine_result[routine]) {
                type_error(error, "routine result does not match the local type");
                return Status::Parse;
            }
        }
        if (op == static_cast<U8>(StmtOp::Load)) {
            U8 addr = 0;
            U8 off = 0;
            if (!atom_type(program, scope, program->stmt_a[pc], &addr) || !addr_type(addr)) {
                type_error(error, "load address must be addr, frame, or buffer");
                return Status::Parse;
            }
            if (!fit_atom(program, scope, program->stmt_b[pc], static_cast<U8>(Type::Int), 0) || !atom_type(program, scope, program->stmt_b[pc], &off) || !type_is_int(off)) {
                type_error(error, "load offset must be int");
                return Status::Parse;
            }
        }
        if (op == static_cast<U8>(StmtOp::Phi)) {
            if (program->stmt_arg_count[pc] == 0) {
                type_error(error, "phi must name at least one predecessor");
                return Status::Parse;
            }
            for (U32 i = 0; i < program->stmt_arg_count[pc]; ++i) {
                U8 got = 0;
                if (!fit_atom(program, scope, program->arg_atom[program->stmt_arg_begin[pc] + i], program->stmt_type[pc], 0)) {
                    type_error(error, "phi argument type does not match");
                    return Status::Parse;
                }
            }
        }
        *next_a = program->stmt_next[pc];
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::Store)) {
        U8 got = 0;
        U32 slot = program->stmt_dst[pc];
            if (slot >= program->slot_count || !fit_atom(program, scope, program->stmt_a[pc], program->slot_type[slot], 0)) {
                type_error(error, "store type does not match the variable");
                return Status::Parse;
            }
        U8 frame_type = 0;
        U32 frame_class = kNone;
        if (program->stmt_b[pc] >= program->atom_count || program->atom_op[program->stmt_b[pc]] != static_cast<U8>(AtomOp::Local)) {
            type_error(error, "sprite variable must name a frame instance");
            return Status::Parse;
        }
        U32 frame_name = static_cast<U32>(program->atom_payload[program->stmt_b[pc]]);
        if (!atom_type(program, scope, program->stmt_b[pc], &frame_type) || frame_type != static_cast<U8>(Type::Frame) || !scope_name_class(program, scope, frame_name, &frame_class) || frame_class != program->slot_class[slot]) {
            type_error(error, "sprite variable must name a frame instance");
            return Status::Parse;
        }
        *next_a = program->stmt_next[pc];
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::AddrStore)) {
        U8 addr = 0;
        U8 off = 0;
        U8 value = 0;
        if (!atom_type(program, scope, program->stmt_a[pc], &addr) || !addr_type(addr)) {
            type_error(error, "store address must be addr, frame, or buffer");
            return Status::Parse;
        }
        if (!fit_atom(program, scope, program->stmt_b[pc], static_cast<U8>(Type::Int), 0) || !atom_type(program, scope, program->stmt_b[pc], &off) || !type_is_int(off)) {
            type_error(error, "store offset must be int");
            return Status::Parse;
        }
        if (!atom_type(program, scope, program->stmt_c[pc], &value)) {
            type_error(error, "unknown value");
            return Status::Parse;
        }
        if (value == static_cast<U8>(Type::Buffer)) {
            type_error(error, "buffer handle cannot be stored");
            return Status::Parse;
        }
        if (!fit_atom(program, scope, program->stmt_c[pc], value, 0)) {
            type_error(error, "unknown value");
            return Status::Parse;
        }
        program->stmt_type[pc] = value;
        *next_a = program->stmt_next[pc];
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame)) {
        if (op == static_cast<U8>(StmtOp::Tail)) {
            U32 sprite = program->stmt_c[pc];
            if (sprite >= program->sprite_count || program->stmt_arg_count[pc] != program->sprite_param_count[sprite]) {
                type_error(error, "sprite call does not match its arguments");
                return Status::Parse;
            }
            for (U32 i = 0; i < program->stmt_arg_count[pc]; ++i) {
                U8 got = 0;
                U8 want = program->param_type[program->sprite_param_begin[sprite] + i];
                    if (!fit_atom(program, scope, program->arg_atom[program->stmt_arg_begin[pc] + i], want, 0)) {
                        type_error(error, "argument type does not match");
                        return Status::Parse;
                    }
                }
            } else {
            U8 target = 0;
            if (!atom_type(program, scope, program->stmt_a[pc], &target) || target != static_cast<U8>(Type::Frame)) {
                type_error(error, "tail target must be a frame instance");
                return Status::Parse;
            }
            if (program->stmt_arg_count[pc] == 0) {
                type_error(error, "sprite call must pass a frame instance");
                return Status::Parse;
            }
            U8 first = 0;
            if (!atom_type(program, scope, program->arg_atom[program->stmt_arg_begin[pc]], &first) || first != static_cast<U8>(Type::Frame)) {
                type_error(error, "argument type does not match");
                return Status::Parse;
            }
        }
        *stop = true;
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::BufAlloc) || op == static_cast<U8>(StmtOp::BufRealloc)) {
        U8 size = 0;
        if (program->stmt_c[pc] >= program->buf_count) {
            type_error(error, "unknown buffer");
            return Status::Parse;
        }
        if (!fit_atom(program, scope, program->stmt_a[pc], static_cast<U8>(Type::Int), 0) || !atom_type(program, scope, program->stmt_a[pc], &size) || !type_is_int(size)) {
            type_error(error, "buffer size must be int");
            return Status::Parse;
        }
        *next_a = program->stmt_next[pc];
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::BufFree)) {
        if (program->stmt_c[pc] >= program->buf_count) {
            type_error(error, "unknown buffer");
            return Status::Parse;
        }
        *next_a = program->stmt_next[pc];
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::Return) || op == static_cast<U8>(StmtOp::Halt)) {
        U8 got = 0;
        if (!atom_type(program, scope, program->stmt_a[pc], &got)) {
            type_error(error, "unknown value");
            return Status::Parse;
        }
        if (got == static_cast<U8>(Type::Buffer)) {
            type_error(error, "buffer handle cannot be captured");
            return Status::Parse;
        }
        if (op == static_cast<U8>(StmtOp::Return) && !fit_atom(program, scope, program->stmt_a[pc], result, 0)) {
            type_error(error, "return type does not match the routine");
            return Status::Parse;
        }
        *stop = true;
        return Status::Ok;
    }
    type_error(error, "unknown statement");
    return Status::Parse;
}

static Status bind_unit_defs(Program* program, U32 entry, TypeEnv* env) noexcept {
    U8* seen = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    U32* stack = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
    if (seen == nullptr || stack == nullptr) return Status::Full;
    mem_set(seen, 0, program->stmt_count);
    U32 sp = 0;
    if (entry != kNone) stack[sp++] = entry;
    while (sp != 0) {
        U32 pc = stack[--sp];
        if (pc == kNone || pc >= program->stmt_count || seen[pc]) continue;
        seen[pc] = 1;
        U8 op = program->stmt_op[pc];
        if (program->stmt_dst[pc] != kNone && op != static_cast<U8>(StmtOp::Label) && op != static_cast<U8>(StmtOp::Store)) {
            U8 have = 0;
            if (!type_env_get(env, program->stmt_dst[pc], &have)) {
                if (type_env_bind(program, env, program->stmt_dst[pc], program->stmt_type[pc]) != Status::Ok) return Status::Full;
            }
        }
        if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
            stack[sp++] = program->stmt_b[pc];
            stack[sp++] = program->stmt_c[pc];
        } else if (op == static_cast<U8>(StmtOp::Jmp)) {
            stack[sp++] = program->stmt_b[pc];
        } else if (program->stmt_next[pc] != kNone) {
            stack[sp++] = program->stmt_next[pc];
        }
    }
    return Status::Ok;
}

static Status typecheck_chain(Program* program, U32 pc, U32 scope, U8 result, ParseError* error) noexcept {
    U32* stack_pc = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
    U8* seen = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    if (stack_pc == nullptr || seen == nullptr) return Status::Full;
    mem_set(seen, 0, program->stmt_count);
    U32 sp = 0;
    if (pc != kNone) stack_pc[sp++] = pc;
    while (sp != 0) {
        --sp;
        U32 at = stack_pc[sp];
        U32 guard = 0;
        while (at != kNone && guard++ < program->stmt_count + 1u) {
            if (at >= program->stmt_count) {
                type_error(error, "unknown statement");
                return Status::Parse;
            }
            if (seen[at]) break;
            seen[at] = 1;
            U32 next_a = kNone;
            U32 next_b = kNone;
            Bool stop = false;
            Status st = typecheck_one(program, at, scope, result, error, &next_a, &next_b, &stop);
            if (st != Status::Ok) return st;
            if (next_b != kNone) {
                if (sp >= program->stmt_count) return Status::Full;
                stack_pc[sp++] = next_b;
            }
            if (stop) {
                at = next_a;
                continue;
            }
            at = next_a;
        }
    }
    return Status::Ok;
}

Status ir_typecheck(Program* program, ParseError* error) noexcept {
    for (U32 r = 0; r < program->routine_count; ++r) {
        Status st = typecheck_chain(program, program->routine_entry[r], scope_unit(program, static_cast<U8>(UnitKind::Routine), r), program->routine_result[r], error);
        if (st != Status::Ok) return st;
    }
    for (U32 s = 0; s < program->sprite_count; ++s) {
        Status st = typecheck_chain(program, program->sprite_entry[s], scope_unit(program, static_cast<U8>(UnitKind::Sprite), s), static_cast<U8>(Type::Int), error);
        if (st != Status::Ok) return st;
    }
    for (U32 lit = 0; lit < program->atom_count; ++lit) {
        if (program->atom_op[lit] != static_cast<U8>(AtomOp::Int)) continue;
        U8 type = program->atom_kind[lit];
        if ((type != static_cast<U8>(Type::Int) && type != static_cast<U8>(Type::I64)) || program->atom_payload[lit] >= 0) continue;
        Bool used = false;
        Bool allowed = false;
        for (U32 pc = 0; pc < program->stmt_count; ++pc) {
            if (program->stmt_a[pc] == lit || program->stmt_b[pc] == lit || program->stmt_c[pc] == lit) used = true;
            for (U32 a = 0; a < program->stmt_arg_count[pc]; ++a) {
                if (program->arg_atom[program->stmt_arg_begin[pc] + a] == lit) used = true;
            }
            if (program->stmt_a[pc] != lit) continue;
            U8 op = program->stmt_op[pc];
            U8 stype = program->stmt_type[pc];
            if (op == static_cast<U8>(StmtOp::Neg) && (stype == static_cast<U8>(Type::Int) || stype == static_cast<U8>(Type::I64)) && static_cast<U64>(program->atom_payload[lit]) == 0x8000000000000000ull) allowed = true;
            if (op == static_cast<U8>(StmtOp::Cast) && type_is_uint(stype) && literal_fits(program->atom_payload[lit], static_cast<U8>(Type::Int), stype)) allowed = true;
        }
        if (used && !allowed) {
            type_error(error, "integer literal is out of range");
            return Status::Parse;
        }
    }
    return Status::Ok;
}

Status parse_program(Program* program, const Char* src, U32 len, ParseError* error) noexcept {
    if (program == nullptr || src == nullptr) return Status::BadArg;
    if (error != nullptr) {
        error->line = 0;
        error->col = 0;
        error->message[0] = 0;
    }
    Status pre = prescan_slots(program, src, len, error);
    if (pre != Status::Ok) return pre;
    Ast ast{};
    if (ast_init(&ast, program) != Status::Ok) return Status::Full;
    Status parsed = frontend_parse(&ast, src, len, error);
    if (parsed != Status::Ok) return parsed;
    for (U32 s = 0; s < program->sprite_count; ++s) {
        if (program->sprite_param_count[s] == 0) {
            if (error != nullptr) {
                const Char* msg = "sprite must name a sprite class";
                U32 n = 0;
                while (msg[n] != 0 && n + 1u < sizeof(error->message)) {
                    error->message[n] = msg[n];
                    ++n;
                }
                error->message[n] = 0;
            }
            return Status::Parse;
        }
        U32 class_name = program->sprite_class[s];
        U32 cls = program_find_class(program, class_name);
        if (cls == kNone) {
            if (error != nullptr) {
                const Char* msg = "sprite must name a defined sprite class";
                U32 n = 0;
                while (msg[n] != 0 && n + 1u < sizeof(error->message)) {
                    error->message[n] = msg[n];
                    ++n;
                }
                error->message[n] = 0;
            }
            return Status::Parse;
        }
        program->sprite_class[s] = cls;
        program->param_class[program->sprite_param_begin[s]] = cls;
        for (U32 i = 1; i < program->sprite_param_count[s]; ++i) {
            U32 at = program->sprite_param_begin[s] + i;
            if (program->param_type[at] != static_cast<U8>(Type::Frame)) continue;
            U32 pcls = program_find_class(program, program->param_class[at]);
            if (pcls == kNone) {
                if (error != nullptr) {
                    const Char* msg = "frame argument must name a defined frame class";
                    U32 n = 0;
                    while (msg[n] != 0 && n + 1u < sizeof(error->message)) {
                        error->message[n] = msg[n];
                        ++n;
                    }
                    error->message[n] = 0;
                }
                return Status::Parse;
            }
            program->param_class[at] = pcls;
        }
    }
    attach_slots(program);
    Status laid = program_layout_classes(program);
    if (laid != Status::Ok) return laid;
    Status ast_checked = ast_typecheck(&ast, error);
    if (ast_checked != Status::Ok) return ast_checked;
    Status lowered = ast_lower(&ast, program, error);
    if (lowered != Status::Ok) return lowered;
    Status calls = resolve_calls(program, error);
    if (calls != Status::Ok) return calls;
    Status labels_again = program_resolve_labels(program, error);
    if (labels_again != Status::Ok) return labels_again;
    Status named = scope_build(program, error);
    if (named != Status::Ok) return named;
#if defined(PE_DEBUG)
    Status checked = ir_typecheck(program, error);
    if (checked != Status::Ok) return checked;
#endif
    Status timed = program_bta(program, error);
    if (timed != Status::Ok) return timed;
    U32 main_name = program_find_name(program, "main", 4);
    program->main_sprite = program_find_sprite(program, main_name);
    return program_validate(program);
}

} // namespace pe
