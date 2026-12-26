#include "pe/api.hpp"
#include "pe/mem.hpp"
#include "pe/num.hpp"
#include "pe/print.hpp"
#include "pe/sym.hpp"

namespace pe {

static Status printer_ready(Printer* printer) noexcept {
    if (printer->text_ready) return Status::Ok;
    if (printer->arena == nullptr) return Status::BadArg;
    if (piece_init(&printer->text, printer->arena) != Status::Ok) return Status::Full;
    printer->root = id_none();
    printer->saved_root = id_none();
    printer->text_ready = 1;
    return Status::Ok;
}

static Status printer_grow(Printer* printer, U32 need) noexcept {
    if (printer->len + need + 1u <= printer->cap) return Status::Ok;
    U32 cap = printer->cap == 0 ? 256u : printer->cap;
    while (printer->len + need + 1u > cap) cap *= 2u;
    Char* next = static_cast<Char*>(arena_alloc(printer->arena, cap, 1));
    if (next == nullptr) return Status::Full;
    mem_set(next, 0, cap);
    if (printer->buf != nullptr) mem_copy(next, printer->buf, printer->len);
    printer->buf = next;
    printer->cap = cap;
    return Status::Ok;
}

static Status printer_flatten(Printer* printer) noexcept {
    U32 n = piece_length(&printer->text, printer->root);
    Status st = printer_grow(printer, n);
    if (st != Status::Ok) return st;
    return piece_flatten_text(&printer->text, printer->root, printer->buf, printer->cap, &printer->len);
}

static Status put(Printer* printer, const Char* s, U32 n) noexcept {
    Status st = printer_ready(printer);
    if (st != Status::Ok) return st;
    U32 next = id_none();
    st = piece_append_text(&printer->text, printer->root, s, n, &next);
    if (st != Status::Ok) return st;
    printer->root = next;
    return printer_flatten(printer);
}

static Status puts(Printer* printer, const Char* s) noexcept { return put(printer, s, cstr_len(s)); }

static Status put_u64(Printer* printer, U64 v) noexcept {
    Char buf[32];
    U32 n = 0;
    if (v == 0) buf[n++] = '0';
    Char tmp[32];
    U32 t = 0;
    while (v != 0) {
        tmp[t++] = static_cast<Char>('0' + (v % 10u));
        v /= 10u;
    }
    while (t != 0) buf[n++] = tmp[--t];
    return put(printer, buf, n);
}

static Status put_i64(Printer* printer, I64 v) noexcept {
    if (v < 0) {
        Status st = puts(printer, "-");
        if (st != Status::Ok) return st;
        U64 mag = static_cast<U64>(-(v + 1)) + 1u;
        return put_u64(printer, mag);
    }
    return put_u64(printer, static_cast<U64>(v));
}

static Status put_name(Printer* printer, const Program* program, SymId name) noexcept {
    if (program->syms == nullptr || sym_none(name)) return puts(printer, "?");
    U32 n = sym_len(program->syms, name);
    if (n == 0 && sym_index(program->syms, name) == id_none()) return puts(printer, "?");
    return put(printer, sym_text(program->syms, name), n);
}

static Status put_type(Printer* printer, const Program* program, U8 type, SymId class_name) noexcept {
    if (type == static_cast<U8>(Type::Frame)) return put_name(printer, program, class_name);
    return puts(printer, type_name(type));
}

static Status put_bt(Printer* printer, U8 bt) noexcept {
    if (bt == static_cast<U8>(BindTime::Static)) return puts(printer, "static ");
    if (bt == static_cast<U8>(BindTime::Dynamic)) return puts(printer, "dynamic ");
    return Status::Ok;
}

static double float_value(I64 payload, U8 kind) noexcept {
    if (kind == static_cast<U8>(ValKind::F64)) {
        double d = 0;
        I64 bits = payload;
        mem_copy(&d, &bits, 8);
        return d;
    }
    Value v{payload, kind};
    Value out{};
    if (!num_cast(v, static_cast<U8>(Type::F64), &out)) return 0;
    double d = 0;
    mem_copy(&d, &out.data, 8);
    return d;
}

static Status put_f64(Printer* printer, double d) noexcept {
    if (d < 0) {
        Status st = puts(printer, "-");
        if (st != Status::Ok) return st;
        d = -d;
    }
    I64 whole = static_cast<I64>(d);
    Status st = put_i64(printer, whole);
    if (st != Status::Ok) return st;
    st = puts(printer, ".");
    if (st != Status::Ok) return st;
    double frac = d - static_cast<double>(whole);
    U32 digits = 0;
    Char buf[18];
    for (U32 i = 0; i < 16; ++i) {
        frac *= 10.0;
        U32 digit = static_cast<U32>(frac);
        if (digit > 9) digit = 9;
        buf[digits++] = static_cast<Char>('0' + digit);
        frac -= static_cast<double>(digit);
    }
    while (digits > 1 && buf[digits - 1] == '0') --digits;
    buf[digits] = 0;
    return puts(printer, buf);
}

static Status print_atom(Printer* printer, const Program* program, U32 atom, U32 sprite) noexcept {
    if (atom >= program->atom_count) return puts(printer, "?");
    U8 op = program->atom_op[atom];
    I64 payload = program->atom_payload[atom];
    if (op == static_cast<U8>(AtomOp::Int)) {
        if (type_is_uint(program->atom_kind[atom])) return put_u64(printer, static_cast<U64>(payload));
        return put_i64(printer, payload);
    }
    if (op == static_cast<U8>(AtomOp::Float)) return put_f64(printer, float_value(payload, program->atom_kind[atom]));
    if (op == static_cast<U8>(AtomOp::Bool)) return puts(printer, payload ? "true" : "false");
    if (op == static_cast<U8>(AtomOp::Local)) return put_name(printer, program, program->atom_name[atom]);
    if (op == static_cast<U8>(AtomOp::Buf)) {
        U32 buf = static_cast<U32>(payload);
        if (buf >= program->buf_count) return puts(printer, "?");
        return put_name(printer, program, program->buf_name[buf]);
    }
    if (op == static_cast<U8>(AtomOp::Slot)) {
        U32 slot = static_cast<U32>(payload);
        if (slot >= program->slot_count) return puts(printer, "?");
        SymId owner = program->slot_owner_name[slot];
        (void)sprite;
        Status st = Status::Ok;
        if (!sym_none(program->atom_frame[atom])) {
            st = put_name(printer, program, program->atom_frame[atom]);
            if (st != Status::Ok) return st;
            st = puts(printer, ".");
            if (st != Status::Ok) return st;
        }
        st = put_name(printer, program, owner);
        if (st != Status::Ok) return st;
        st = puts(printer, ".");
        if (st != Status::Ok) return st;
        return put_name(printer, program, program->slot_name[slot]);
    }
    return puts(printer, "?");
}

static Status print_args(Printer* printer, const Program* program, U32 stmt, Bool stream, U32 sprite) noexcept {
    Status st = puts(printer, "(");
    if (st != Status::Ok) return st;
    (void)stream;
    for (U32 i = 0; i < program->stmt_arg_count[stmt]; ++i) {
        if (i != 0) {
            st = puts(printer, ", ");
            if (st != Status::Ok) return st;
        }
        st = print_atom(printer, program, program->arg_atom[program->stmt_arg_begin[stmt] + i], sprite);
        if (st != Status::Ok) return st;
    }
    return puts(printer, ")");
}

static Status print_stmt(Printer* printer, const Program* program, U32 pc, U32 sprite) noexcept;

static Status print_chain(Printer* printer, const Program* program, U32 pc, U32 sprite) noexcept {
    U8* seen = static_cast<U8*>(arena_alloc(printer->arena, program->stmt_count + 1u, 1));
    U32* work = static_cast<U32*>(arena_alloc(printer->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
    if (seen == nullptr || work == nullptr) return Status::Full;
    mem_set(seen, 0, program->stmt_count);
    U32 work_n = 0;
    if (pc != id_none()) work[work_n++] = pc;
    while (work_n != 0) {
        pc = work[--work_n];
        U32 guard = 0;
        while (pc != id_none() && pc < program->stmt_count && !seen[pc] && guard++ < program->stmt_count + 1u) {
            seen[pc] = 1;
            Status st = print_stmt(printer, program, pc, sprite);
            if (st != Status::Ok) return st;
            U8 op = program->stmt_op[pc];
            if (op == static_cast<U8>(StmtOp::Jmp) && program->stmt_b[pc] < program->stmt_count && !seen[program->stmt_b[pc]]) work[work_n++] = program->stmt_b[pc];
            if (op == static_cast<U8>(StmtOp::Br)) {
                if (program->stmt_c[pc] < program->stmt_count && !seen[program->stmt_c[pc]]) work[work_n++] = program->stmt_c[pc];
                if (program->stmt_b[pc] < program->stmt_count && !seen[program->stmt_b[pc]]) work[work_n++] = program->stmt_b[pc];
            }
            if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame) || op == static_cast<U8>(StmtOp::Return) || op == static_cast<U8>(StmtOp::Halt) || op == static_cast<U8>(StmtOp::Jmp) || op == static_cast<U8>(StmtOp::Br)) break;
            pc = program->stmt_next[pc];
        }
    }
    return Status::Ok;
}

static Status print_stmt(Printer* printer, const Program* program, U32 pc, U32 sprite) noexcept {
    U8 op = program->stmt_op[pc];
    Status st = puts(printer, "  ");
    if (st != Status::Ok) return st;
    if (op == static_cast<U8>(StmtOp::Let)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        SymId frame_class = program->stmt_type[pc] == static_cast<U8>(Type::Frame) && program->stmt_c[pc] < program->class_count ? program->class_name[program->stmt_c[pc]] : SymId{0xffffffffu};
        st = put_type(printer, program, program->stmt_type[pc], frame_class);
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, program->stmt_dst[pc]);
        if (st != Status::Ok) return st;
        st = puts(printer, " = ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, program->stmt_a[pc], sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (stmt_is_unary(op)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, program->stmt_type[pc], SymId{0xffffffffu});
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, program->stmt_dst[pc]);
        if (st != Status::Ok) return st;
        st = puts(printer, " = ");
        if (st != Status::Ok) return st;
        if (op == static_cast<U8>(StmtOp::Neg)) st = puts(printer, "-");
        else if (op == static_cast<U8>(StmtOp::Not)) st = puts(printer, "!");
        else if (op == static_cast<U8>(StmtOp::BitNot)) st = puts(printer, "~");
        else st = puts(printer, "+");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, program->stmt_a[pc], sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (stmt_is_cast(op)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, program->stmt_type[pc], SymId{0xffffffffu});
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, program->stmt_dst[pc]);
        if (st != Status::Ok) return st;
        st = puts(printer, " = (");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, program->stmt_type[pc], SymId{0xffffffffu});
        if (st != Status::Ok) return st;
        st = puts(printer, ") ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, program->stmt_a[pc], sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (stmt_is_sizeof(op)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, program->stmt_type[pc], SymId{0xffffffffu});
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, program->stmt_dst[pc]);
        if (st != Status::Ok) return st;
        st = puts(printer, " = sizeof ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, program->stmt_a[pc], sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (stmt_is_comma(op)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, program->stmt_type[pc], SymId{0xffffffffu});
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, program->stmt_dst[pc]);
        if (st != Status::Ok) return st;
        st = puts(printer, " = (");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, program->stmt_a[pc], sprite);
        if (st != Status::Ok) return st;
        st = puts(printer, ", ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, program->stmt_b[pc], sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ");\n");
    }
    if (op == static_cast<U8>(StmtOp::Select)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, program->stmt_type[pc], SymId{0xffffffffu});
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, program->stmt_dst[pc]);
        if (st != Status::Ok) return st;
        st = puts(printer, " = ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, program->stmt_a[pc], sprite);
        if (st != Status::Ok) return st;
        st = puts(printer, " ? ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, program->stmt_b[pc], sprite);
        if (st != Status::Ok) return st;
        st = puts(printer, " : ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, program->stmt_c[pc], sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (stmt_is_bin(op)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, program->stmt_type[pc], SymId{0xffffffffu});
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, program->stmt_dst[pc]);
        if (st != Status::Ok) return st;
        st = puts(printer, " = ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, program->stmt_a[pc], sprite);
        if (st != Status::Ok) return st;
        if (op == static_cast<U8>(StmtOp::Add)) st = puts(printer, " + ");
        else if (op == static_cast<U8>(StmtOp::Sub)) st = puts(printer, " - ");
        else if (op == static_cast<U8>(StmtOp::Mul)) st = puts(printer, " * ");
        else if (op == static_cast<U8>(StmtOp::Div)) st = puts(printer, " / ");
        else if (op == static_cast<U8>(StmtOp::Mod)) st = puts(printer, " % ");
        else if (op == static_cast<U8>(StmtOp::Eq)) st = puts(printer, " = ");
        else if (op == static_cast<U8>(StmtOp::Ne)) st = puts(printer, " != ");
        else if (op == static_cast<U8>(StmtOp::Lt)) st = puts(printer, " < ");
        else if (op == static_cast<U8>(StmtOp::Gt)) st = puts(printer, " > ");
        else if (op == static_cast<U8>(StmtOp::Le)) st = puts(printer, " <= ");
        else if (op == static_cast<U8>(StmtOp::Ge)) st = puts(printer, " >= ");
        else if (op == static_cast<U8>(StmtOp::Shl)) st = puts(printer, " << ");
        else if (op == static_cast<U8>(StmtOp::Shr)) st = puts(printer, " >> ");
        else if (op == static_cast<U8>(StmtOp::BitAnd)) st = puts(printer, " & ");
        else if (op == static_cast<U8>(StmtOp::BitXor)) st = puts(printer, " ^ ");
        else if (op == static_cast<U8>(StmtOp::BitOr)) st = puts(printer, " | ");
        else if (op == static_cast<U8>(StmtOp::LogAnd)) st = puts(printer, " && ");
        else st = puts(printer, " || ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, program->stmt_b[pc], sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::Store)) {
        U32 slot = program->stmt_slot[pc];
        SymId owner = program->slot_owner_name[slot];
        (void)sprite;
        if (program->stmt_b[pc] < program->atom_count && program->atom_op[program->stmt_b[pc]] == static_cast<U8>(AtomOp::Local)) {
            st = put_name(printer, program, program->atom_name[program->stmt_b[pc]]);
            if (st != Status::Ok) return st;
            st = puts(printer, ".");
            if (st != Status::Ok) return st;
        }
        st = put_name(printer, program, owner);
        if (st != Status::Ok) return st;
        st = puts(printer, ".");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, program->slot_name[slot]);
        if (st != Status::Ok) return st;
        st = puts(printer, " = ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, program->stmt_a[pc], sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::Call)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, program->stmt_type[pc], SymId{0xffffffffu});
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, program->stmt_dst[pc]);
        if (st != Status::Ok) return st;
        st = puts(printer, " = ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, program->routine_name[program->stmt_c[pc]]);
        if (st != Status::Ok) return st;
        st = print_args(printer, program, pc, false, sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::Frame)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, program->stmt_dst[pc]);
        if (st != Status::Ok) return st;
        st = puts(printer, " = frame ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, program->sprite_name[program->stmt_c[pc]]);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::TailFrame)) {
        st = puts(printer, "tail ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, program->stmt_a[pc], sprite);
        if (st != Status::Ok) return st;
        st = print_args(printer, program, pc, true, sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::Tail)) {
        st = puts(printer, "tail ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, program->sprite_name[program->stmt_c[pc]]);
        if (st != Status::Ok) return st;
        st = print_args(printer, program, pc, true, sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::Alloc)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, program->class_name[program->stmt_c[pc]]);
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, program->stmt_dst[pc]);
        if (st != Status::Ok) return st;
        st = puts(printer, " = alloc ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, program->class_name[program->stmt_c[pc]]);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::Return)) {
        st = puts(printer, "return ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, program->stmt_a[pc], sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::Halt)) {
        st = puts(printer, "halt ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, program->stmt_a[pc], sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::Label)) {
        st = puts(printer, "label ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, program->stmt_dst[pc]);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::Jmp)) {
        st = puts(printer, "jmp ");
        if (st != Status::Ok) return st;
        U32 target = program->stmt_b[pc];
        SymId name = target < program->stmt_count ? program->stmt_dst[target] : SymId{0xffffffffu};
        st = put_name(printer, program, name);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::Br)) {
        st = puts(printer, "br ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, program->stmt_a[pc], sprite);
        if (st != Status::Ok) return st;
        st = puts(printer, ", ");
        if (st != Status::Ok) return st;
        U32 then_pc = program->stmt_b[pc];
        U32 else_pc = program->stmt_c[pc];
        st = put_name(printer, program, then_pc < program->stmt_count ? program->stmt_dst[then_pc] : SymId{0xffffffffu});
        if (st != Status::Ok) return st;
        st = puts(printer, ", ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, else_pc < program->stmt_count ? program->stmt_dst[else_pc] : SymId{0xffffffffu});
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::Phi)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, program->stmt_type[pc], SymId{0xffffffffu});
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, program->stmt_dst[pc]);
        if (st != Status::Ok) return st;
        st = puts(printer, " = phi(");
        if (st != Status::Ok) return st;
        for (U32 i = 0; i < program->stmt_arg_count[pc]; ++i) {
            if (i != 0) {
                st = puts(printer, ", ");
                if (st != Status::Ok) return st;
            }
            U32 pred = program->arg_pred[program->stmt_arg_begin[pc] + i];
            if (pred == id_none()) st = puts(printer, "entry");
            else st = put_name(printer, program, pred < program->stmt_count ? program->stmt_dst[pred] : SymId{0xffffffffu});
            if (st != Status::Ok) return st;
            st = puts(printer, ": ");
            if (st != Status::Ok) return st;
            st = print_atom(printer, program, program->arg_atom[program->stmt_arg_begin[pc] + i], sprite);
            if (st != Status::Ok) return st;
        }
        st = puts(printer, ");\n");
        return st;
    }
    if (op == static_cast<U8>(StmtOp::Load)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, program->stmt_type[pc], SymId{0xffffffffu});
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, program->stmt_dst[pc]);
        if (st != Status::Ok) return st;
        st = puts(printer, " = load ");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, program->stmt_type[pc], SymId{0xffffffffu});
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, program->stmt_a[pc], sprite);
        if (st != Status::Ok) return st;
        st = puts(printer, ", ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, program->stmt_b[pc], sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::BufAlloc) || op == static_cast<U8>(StmtOp::BufRealloc)) {
        st = puts(printer, op == static_cast<U8>(StmtOp::BufAlloc) ? "alloc " : "realloc ");
        if (st != Status::Ok) return st;
        U32 buf = program->stmt_c[pc];
        st = put_name(printer, program, buf < program->buf_count ? program->buf_name[buf] : SymId{0xffffffffu});
        if (st != Status::Ok) return st;
        st = puts(printer, ", ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, program->stmt_a[pc], sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::BufFree)) {
        st = puts(printer, "free ");
        if (st != Status::Ok) return st;
        U32 buf = program->stmt_c[pc];
        st = put_name(printer, program, buf < program->buf_count ? program->buf_name[buf] : SymId{0xffffffffu});
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::AddrStore)) {
        st = puts(printer, "store ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, program->stmt_a[pc], sprite);
        if (st != Status::Ok) return st;
        st = puts(printer, ", ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, program->stmt_b[pc], sprite);
        if (st != Status::Ok) return st;
        st = puts(printer, ", ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, program->stmt_c[pc], sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::If)) {
        st = puts(printer, "if ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, program->stmt_a[pc], sprite);
        if (st != Status::Ok) return st;
        st = puts(printer, " then {\n");
        if (st != Status::Ok) return st;
        st = print_chain(printer, program, program->stmt_b[pc], sprite);
        if (st != Status::Ok) return st;
        st = puts(printer, "  } else {\n");
        if (st != Status::Ok) return st;
        st = print_chain(printer, program, program->stmt_c[pc], sprite);
        if (st != Status::Ok) return st;
        return puts(printer, "  }\n");
    }
    return puts(printer, "?\n");
}

static Status print_program_tables(const Program* program, Printer* printer) noexcept {
    if (program == nullptr || printer == nullptr) return Status::BadArg;
    Status ready = printer_ready(printer);
    if (ready != Status::Ok) return ready;
    printer->saved_root = printer->root;
    printer->root = id_none();
    printer->len = 0;
    if (printer->buf != nullptr && printer->cap != 0) printer->buf[0] = 0;
    for (U32 c = 0; c < program->class_count; ++c) {
        Status st = puts(printer, "class ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, program->class_name[c]);
        if (st != Status::Ok) return st;
        st = puts(printer, ";\n");
        if (st != Status::Ok) return st;
    }
    if (program->class_count != 0) {
        Status st = puts(printer, "\n");
        if (st != Status::Ok) return st;
    }
    for (U32 b = 0; b < program->buf_count; ++b) {
        Status st = put_bt(printer, program->buf_bt[b]);
        if (st != Status::Ok) return st;
        if (program->buf_kind[b] == static_cast<U8>(BufKind::Lazy)) st = puts(printer, "lazy ");
        else if (program->buf_kind[b] == static_cast<U8>(BufKind::Fixed)) st = puts(printer, "fixed ");
        if (st != Status::Ok) return st;
        st = puts(printer, "buffer ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, program->buf_name[b]);
        if (st != Status::Ok) return st;
        if (program->buf_kind[b] != static_cast<U8>(BufKind::Explicit)) {
            st = puts(printer, ", ");
            if (st != Status::Ok) return st;
            st = put_u64(printer, program->buf_size[b]);
            if (st != Status::Ok) return st;
        }
        st = puts(printer, ";\n");
        if (st != Status::Ok) return st;
    }
    if (program->buf_count != 0) {
        Status st = puts(printer, "\n");
        if (st != Status::Ok) return st;
    }
    for (U32 r = 0; r < program->routine_count; ++r) {
        Status st = puts(printer, "routine ");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, program->routine_result[r], SymId{0xffffffffu});
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, program->routine_name[r]);
        if (st != Status::Ok) return st;
        st = puts(printer, "(");
        if (st != Status::Ok) return st;
        for (U32 i = 0; i < program->routine_param_count[r]; ++i) {
            if (i != 0) {
                st = puts(printer, ", ");
                if (st != Status::Ok) return st;
            }
            st = put_bt(printer, program->param_bt[program->routine_param_begin[r] + i]);
            if (st != Status::Ok) return st;
            st = put_type(printer, program, program->param_type[program->routine_param_begin[r] + i], SymId{0xffffffffu});
            if (st != Status::Ok) return st;
            st = puts(printer, " ");
            if (st != Status::Ok) return st;
            st = put_name(printer, program, program->param_name[program->routine_param_begin[r] + i]);
            if (st != Status::Ok) return st;
        }
        st = puts(printer, ") {\n");
        if (st != Status::Ok) return st;
        st = print_chain(printer, program, program->routine_entry[r], id_none());
        if (st != Status::Ok) return st;
        st = puts(printer, "}\n\n");
        if (st != Status::Ok) return st;
    }
    for (U32 s = 0; s < program->sprite_count; ++s) {
        Status st = puts(printer, "sprite ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, program->sprite_name[s]);
        if (st != Status::Ok) return st;
        st = puts(printer, "(");
        if (st != Status::Ok) return st;
        if (program->sprite_class[s] < program->class_count) {
            st = put_name(printer, program, program->class_name[program->sprite_class[s]]);
            if (st != Status::Ok) return st;
            st = puts(printer, " ");
            if (st != Status::Ok) return st;
        }
        for (U32 i = 0; i < program->sprite_param_count[s]; ++i) {
            if (i != 0) {
                st = puts(printer, ", ");
                if (st != Status::Ok) return st;
            }
            if (i != 0) {
                U32 at = program->sprite_param_begin[s] + i;
                U32 cls = program->param_class[at];
                SymId cname = cls < program->class_count ? program->class_name[cls] : SymId{0xffffffffu};
                st = put_bt(printer, program->param_bt[at]);
                if (st != Status::Ok) return st;
                st = put_type(printer, program, program->param_type[at], cname);
                if (st != Status::Ok) return st;
                st = puts(printer, " ");
                if (st != Status::Ok) return st;
            }
            st = put_name(printer, program, program->param_name[program->sprite_param_begin[s] + i]);
            if (st != Status::Ok) return st;
        }
        st = puts(printer, ") {\n");
        if (st != Status::Ok) return st;
        for (U32 i = 0; i < program->slot_count; ++i) {
            if (program->slot_owner_name[i] != program->sprite_name[s]) continue;
            st = puts(printer, "  var ");
            if (st != Status::Ok) return st;
            st = put_bt(printer, program->slot_bt[i]);
            if (st != Status::Ok) return st;
            st = put_type(printer, program, program->slot_type[i], SymId{0xffffffffu});
            if (st != Status::Ok) return st;
            st = puts(printer, " ");
            if (st != Status::Ok) return st;
            st = put_name(printer, program, program->slot_owner_name[i]);
            if (st != Status::Ok) return st;
            st = puts(printer, ".");
            if (st != Status::Ok) return st;
            st = put_name(printer, program, program->slot_name[i]);
            if (st != Status::Ok) return st;
            if (program->slot_init_data != nullptr && (program->slot_init_data[i] != 0 || program->slot_init_kind[i] == static_cast<U8>(ValKind::Bool))) {
                st = puts(printer, " = ");
                if (st != Status::Ok) return st;
                if (program->slot_init_kind[i] == static_cast<U8>(ValKind::Bool)) st = puts(printer, program->slot_init_data[i] ? "true" : "false");
                else if (type_is_float(program->slot_type[i])) st = put_f64(printer, float_value(program->slot_init_data[i], program->slot_init_kind[i]));
                else if (type_is_uint(program->slot_type[i])) st = put_u64(printer, static_cast<U64>(program->slot_init_data[i]));
                else st = put_i64(printer, program->slot_init_data[i]);
                if (st != Status::Ok) return st;
            }
            st = puts(printer, ";\n");
            if (st != Status::Ok) return st;
        }
        st = print_chain(printer, program, program->sprite_entry[s], s);
        if (st != Status::Ok) return st;
        st = puts(printer, "}\n\n");
        if (st != Status::Ok) return st;
    }
    return Status::Ok;
}

static const Char* stmt_op_name(U8 op) noexcept {
    if (op == static_cast<U8>(StmtOp::Let)) return "let";
    if (op == static_cast<U8>(StmtOp::Add)) return "add";
    if (op == static_cast<U8>(StmtOp::Sub)) return "sub";
    if (op == static_cast<U8>(StmtOp::Mul)) return "mul";
    if (op == static_cast<U8>(StmtOp::Eq)) return "eq";
    if (op == static_cast<U8>(StmtOp::Lt)) return "lt";
    if (op == static_cast<U8>(StmtOp::Store)) return "store";
    if (op == static_cast<U8>(StmtOp::If)) return "if";
    if (op == static_cast<U8>(StmtOp::Call)) return "call";
    if (op == static_cast<U8>(StmtOp::Tail)) return "tail";
    if (op == static_cast<U8>(StmtOp::Return)) return "return";
    if (op == static_cast<U8>(StmtOp::Halt)) return "halt";
    if (op == static_cast<U8>(StmtOp::Frame)) return "frame";
    if (op == static_cast<U8>(StmtOp::TailFrame)) return "tail-frame";
    if (op == static_cast<U8>(StmtOp::Alloc)) return "alloc";
    if (op == static_cast<U8>(StmtOp::Label)) return "label";
    if (op == static_cast<U8>(StmtOp::Jmp)) return "jmp";
    if (op == static_cast<U8>(StmtOp::Br)) return "br";
    if (op == static_cast<U8>(StmtOp::Phi)) return "phi";
    if (op == static_cast<U8>(StmtOp::Load)) return "load";
    if (op == static_cast<U8>(StmtOp::AddrStore)) return "addr-store";
    if (op == static_cast<U8>(StmtOp::Div)) return "div";
    if (op == static_cast<U8>(StmtOp::Mod)) return "mod";
    if (op == static_cast<U8>(StmtOp::Ne)) return "ne";
    if (op == static_cast<U8>(StmtOp::Gt)) return "gt";
    if (op == static_cast<U8>(StmtOp::Le)) return "le";
    if (op == static_cast<U8>(StmtOp::Ge)) return "ge";
    if (op == static_cast<U8>(StmtOp::Shl)) return "shl";
    if (op == static_cast<U8>(StmtOp::Shr)) return "shr";
    if (op == static_cast<U8>(StmtOp::BitAnd)) return "bit-and";
    if (op == static_cast<U8>(StmtOp::BitXor)) return "bit-xor";
    if (op == static_cast<U8>(StmtOp::BitOr)) return "bit-or";
    if (op == static_cast<U8>(StmtOp::LogAnd)) return "log-and";
    if (op == static_cast<U8>(StmtOp::LogOr)) return "log-or";
    if (op == static_cast<U8>(StmtOp::Neg)) return "neg";
    if (op == static_cast<U8>(StmtOp::Not)) return "not";
    if (op == static_cast<U8>(StmtOp::BitNot)) return "bit-not";
    if (op == static_cast<U8>(StmtOp::Pos)) return "pos";
    if (op == static_cast<U8>(StmtOp::Select)) return "select";
    if (op == static_cast<U8>(StmtOp::Cast)) return "cast";
    if (op == static_cast<U8>(StmtOp::Sizeof)) return "sizeof";
    if (op == static_cast<U8>(StmtOp::Comma)) return "comma";
    if (op == static_cast<U8>(StmtOp::BufAlloc)) return "buf-alloc";
    if (op == static_cast<U8>(StmtOp::BufFree)) return "buf-free";
    if (op == static_cast<U8>(StmtOp::BufRealloc)) return "buf-realloc";
    return "op";
}

static const Char* bind_name(U8 bt) noexcept {
    if (bt == static_cast<U8>(BindTime::Static)) return "Static";
    if (bt == static_cast<U8>(BindTime::Dynamic)) return "Dynamic";
    return "Infer";
}

static Status print_one_flag(Printer* printer, U32 flags, U32 bit, const Char* name, Bool* any) noexcept {
    if (!stmt_has_flag(flags, bit)) return Status::Ok;
    Status st = Status::Ok;
    if (*any) {
        st = puts(printer, "|");
        if (st != Status::Ok) return st;
    }
    *any = true;
    return puts(printer, name);
}

static Status print_flag_table(const Program* program, Printer* printer) noexcept {
    Status st = puts(printer, "flags:\n");
    if (st != Status::Ok) return st;
    for (U32 pc = 0; pc < program->stmt_count; ++pc) {
        st = puts(printer, "  ");
        if (st != Status::Ok) return st;
        st = put_u64(printer, pc);
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = puts(printer, stmt_op_name(program->stmt_op[pc]));
        if (st != Status::Ok) return st;
        st = puts(printer, " demand=");
        if (st != Status::Ok) return st;
        U32 flags = program->stmt_flags[pc];
        if (stmt_has_flag(flags, DemandStatic)) st = puts(printer, "Static");
        else if (stmt_has_flag(flags, DemandDynamic)) st = puts(printer, "Dynamic");
        else st = puts(printer, "Infer");
        if (st != Status::Ok) return st;
        st = puts(printer, " time=");
        if (st != Status::Ok) return st;
        st = puts(printer, bind_name(program->stmt_bt[pc]));
        if (st != Status::Ok) return st;
        st = puts(printer, " bits=");
        if (st != Status::Ok) return st;
        Bool any = false;
        st = print_one_flag(printer, flags, DemandStatic, "DemandStatic", &any);
        if (st != Status::Ok) return st;
        st = print_one_flag(printer, flags, DemandDynamic, "DemandDynamic", &any);
        if (st != Status::Ok) return st;
        st = print_one_flag(printer, flags, FlagStatic, "Static", &any);
        if (st != Status::Ok) return st;
        st = print_one_flag(printer, flags, FlagDynamic, "Dynamic", &any);
        if (st != Status::Ok) return st;
        st = print_one_flag(printer, flags, FlagLive, "Live", &any);
        if (st != Status::Ok) return st;
        st = print_one_flag(printer, flags, FlagUnfold, "Unfold", &any);
        if (st != Status::Ok) return st;
        st = print_one_flag(printer, flags, FlagResidualCall, "ResidualCall", &any);
        if (st != Status::Ok) return st;
        st = print_one_flag(printer, flags, FlagCompress, "Compress", &any);
        if (st != Status::Ok) return st;
        st = print_one_flag(printer, flags, FlagSpecialize, "Specialize", &any);
        if (st != Status::Ok) return st;
        st = print_one_flag(printer, flags, FlagGeneralize, "Generalize", &any);
        if (st != Status::Ok) return st;
        st = print_one_flag(printer, flags, FlagLift, "Lift", &any);
        if (st != Status::Ok) return st;
        if (!any) {
            st = puts(printer, "-");
            if (st != Status::Ok) return st;
        }
        st = puts(printer, "\n");
        if (st != Status::Ok) return st;
    }
    return Status::Ok;
}

static Status print_division_tables(const Program* program, Printer* printer) noexcept {
    if (program == nullptr || printer == nullptr) return Status::BadArg;
    Status ready = printer_ready(printer);
    if (ready != Status::Ok) return ready;
    printer->saved_root = printer->root;
    printer->root = id_none();
    printer->len = 0;
    if (printer->buf != nullptr && printer->cap != 0) printer->buf[0] = 0;
    Status st = puts(printer, "division\n");
    if (st != Status::Ok) return st;
    return print_flag_table(program, printer);
}

static Status print_residual_tables(const Program* program, Printer* printer) noexcept {
    if (program == nullptr || printer == nullptr) return Status::BadArg;
    Status st = print_program_tables(program, printer);
    if (st != Status::Ok) return st;
    return print_flag_table(program, printer);
}

Status print_program(ArcState* st, const Program* program, Printer* printer) noexcept {
    if (st == nullptr) return Status::BadArg;
    return print_program_tables(program, printer);
}

Status print_division(ArcState* st, const Program* program, Printer* printer) noexcept {
    if (st == nullptr) return Status::BadArg;
    return print_division_tables(program, printer);
}

Status print_residual(ArcState* st, const Program* program, Printer* printer) noexcept {
    if (st == nullptr) return Status::BadArg;
    return print_residual_tables(program, printer);
}

} // namespace pe
