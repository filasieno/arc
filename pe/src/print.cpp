#include "pe/api.hpp"
#include "pe/mem.hpp"
#include "pe/num.hpp"
#include "pe/print.hpp"
#include "print_store.hpp"
#include "pe/sym.hpp"

namespace pe {


static Status printer_ready(Printer* printer) noexcept {
    if (printer->text_ready) return Status::Ok;
    if (printer->arena == nullptr) return Status::BadArg;
    if (piece_init(&printer->text, printer->arena) != Status::Ok) return Status::Full;
    printer->root = PieceRoot{};
    printer->saved_root = PieceRoot{};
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
    PieceRoot next{};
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
    if (program_syms(program) == nullptr || sym_none(name)) return puts(printer, "?");
    U32 n = sym_len(program_syms(program), name);
    if (n == 0) return puts(printer, "?");
    return put(printer, sym_text(program_syms(program), name), n);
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

static Status print_atom(Printer* printer, const Program* program, IrAtomId atom, IrSpriteId sprite) noexcept {
    if (!ir_atom_live(program, atom)) return puts(printer, "?");
    U8 op = ir_atom_op(program, atom);
    I64 payload = ir_atom_payload(program, atom);
    if (op == static_cast<U8>(AtomOp::Int)) {
        if (type_is_uint(ir_atom_kind(program, atom))) return put_u64(printer, static_cast<U64>(payload));
        return put_i64(printer, payload);
    }
    if (op == static_cast<U8>(AtomOp::Float)) return put_f64(printer, float_value(payload, ir_atom_kind(program, atom)));
    if (op == static_cast<U8>(AtomOp::Bool)) return puts(printer, payload ? "true" : "false");
    if (op == static_cast<U8>(AtomOp::Local)) return put_name(printer, program, ir_atom_name(program, atom));
    if (op == static_cast<U8>(AtomOp::Buf)) {
        IrBufId buf = ir_atom_buf(program, atom);
        if (!ir_buf_live(program, buf)) return puts(printer, "?");
        return put_name(printer, program, ir_buf_name(program, buf));
    }
    if (op == static_cast<U8>(AtomOp::Slot)) {
        IrSlotId slot = ir_atom_slot(program, atom);
        if (!ir_slot_live(program, slot)) return puts(printer, "?");
        SymId owner = ir_slot_owner_name(program, slot);
        (void)sprite;
        Status st = Status::Ok;
        if (!sym_none(ir_atom_frame(program, atom))) {
            st = put_name(printer, program, ir_atom_frame(program, atom));
            if (st != Status::Ok) return st;
            st = puts(printer, ".");
            if (st != Status::Ok) return st;
        }
        st = put_name(printer, program, owner);
        if (st != Status::Ok) return st;
        st = puts(printer, ".");
        if (st != Status::Ok) return st;
        return put_name(printer, program, ir_slot_name(program, slot));
    }
    return puts(printer, "?");
}

static Status print_args(Printer* printer, const Program* program, IrStmtId stmt, Bool stream, IrSpriteId sprite) noexcept {
    Status st = puts(printer, "(");
    if (st != Status::Ok) return st;
    (void)stream;
    Bool first = true;
    for (IrArgId arg = ir_stmt_arg_first(program, stmt); !ir_arg_none(arg); arg = ir_stmt_arg_next(program, stmt, arg)) {
        if (!first) {
            st = puts(printer, ", ");
            if (st != Status::Ok) return st;
        }
        first = false;
        st = print_atom(printer, program, ir_arg_atom(program, arg), sprite);
        if (st != Status::Ok) return st;
    }
    return puts(printer, ")");
}

static Status print_stmt(Printer* printer, const Program* program, IrStmtId pc, IrSpriteId sprite) noexcept;

static Status print_chain(Printer* printer, const Program* program, IrStmtId pc, IrSpriteId sprite) noexcept {
    IdBitSet* seen = id_bitset_alloc(printer->arena);
    IrStmtList* work = ir_stmt_list_alloc(printer->arena);
    if (ir_stmt_bits_init(seen, program) != Status::Ok) return Status::Full;
    if (ir_stmt_list_init(work, program) != Status::Ok) return Status::Full;
    if (!ir_stmt_none(pc) && ir_stmt_list_push(work, pc) != Status::Ok) return Status::Full;
    while (!ir_stmt_list_empty(work)) {
        pc = ir_stmt_list_pop(work);
        U32 guard = 0;
        while (!ir_stmt_none(pc) && ir_stmt_live(program, pc) && !ir_stmt_bits_marked(seen, pc) && guard++ < 1000000u) {
            ir_stmt_bits_mark(seen, pc);
            Status st = print_stmt(printer, program, pc, sprite);
            if (st != Status::Ok) return st;
            U8 op = ir_stmt_op(program, pc);
            if (op == static_cast<U8>(StmtOp::Jmp) && ir_stmt_live(program, ir_stmt_b_stmt(program, pc)) && !ir_stmt_bits_marked(seen, ir_stmt_b_stmt(program, pc))) {
                if (ir_stmt_list_push(work, ir_stmt_b_stmt(program, pc)) != Status::Ok) return Status::Full;
            }
            if (op == static_cast<U8>(StmtOp::Br)) {
                if (ir_stmt_live(program, ir_stmt_c_stmt(program, pc)) && !ir_stmt_bits_marked(seen, ir_stmt_c_stmt(program, pc))) {
                    if (ir_stmt_list_push(work, ir_stmt_c_stmt(program, pc)) != Status::Ok) return Status::Full;
                }
                if (ir_stmt_live(program, ir_stmt_b_stmt(program, pc)) && !ir_stmt_bits_marked(seen, ir_stmt_b_stmt(program, pc))) {
                    if (ir_stmt_list_push(work, ir_stmt_b_stmt(program, pc)) != Status::Ok) return Status::Full;
                }
            }
            if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame) || op == static_cast<U8>(StmtOp::Return) || op == static_cast<U8>(StmtOp::Halt) || op == static_cast<U8>(StmtOp::Jmp) || op == static_cast<U8>(StmtOp::Br)) break;
            pc = ir_stmt_next(program, pc);
        }
    }
    return Status::Ok;
}

static Status print_stmt(Printer* printer, const Program* program, IrStmtId pc, IrSpriteId sprite) noexcept {
    U8 op = ir_stmt_op(program, pc);
    Status st = puts(printer, "  ");
    if (st != Status::Ok) return st;
    if (op == static_cast<U8>(StmtOp::Let)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        SymId frame_class = ir_stmt_type(program, pc) == static_cast<U8>(Type::Frame) && ir_class_live(program, ir_stmt_c_class(program, pc)) ? ir_class_name(program, ir_stmt_c_class(program, pc)) : SymId{};
        st = put_type(printer, program, ir_stmt_type(program, pc), frame_class);
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_stmt_dst(program, pc));
        if (st != Status::Ok) return st;
        st = puts(printer, " = ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, ir_stmt_a_atom(program, pc), sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (stmt_is_unary(op)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, ir_stmt_type(program, pc), SymId{});
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_stmt_dst(program, pc));
        if (st != Status::Ok) return st;
        st = puts(printer, " = ");
        if (st != Status::Ok) return st;
        if (op == static_cast<U8>(StmtOp::Neg)) st = puts(printer, "-");
        else if (op == static_cast<U8>(StmtOp::Not)) st = puts(printer, "!");
        else if (op == static_cast<U8>(StmtOp::BitNot)) st = puts(printer, "~");
        else st = puts(printer, "+");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, ir_stmt_a_atom(program, pc), sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (stmt_is_cast(op)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, ir_stmt_type(program, pc), SymId{});
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_stmt_dst(program, pc));
        if (st != Status::Ok) return st;
        st = puts(printer, " = (");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, ir_stmt_type(program, pc), SymId{});
        if (st != Status::Ok) return st;
        st = puts(printer, ") ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, ir_stmt_a_atom(program, pc), sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (stmt_is_sizeof(op)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, ir_stmt_type(program, pc), SymId{});
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_stmt_dst(program, pc));
        if (st != Status::Ok) return st;
        st = puts(printer, " = sizeof ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, ir_stmt_a_atom(program, pc), sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (stmt_is_comma(op)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, ir_stmt_type(program, pc), SymId{});
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_stmt_dst(program, pc));
        if (st != Status::Ok) return st;
        st = puts(printer, " = (");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, ir_stmt_a_atom(program, pc), sprite);
        if (st != Status::Ok) return st;
        st = puts(printer, ", ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, ir_stmt_b_atom(program, pc), sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ");\n");
    }
    if (op == static_cast<U8>(StmtOp::Select)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, ir_stmt_type(program, pc), SymId{});
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_stmt_dst(program, pc));
        if (st != Status::Ok) return st;
        st = puts(printer, " = ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, ir_stmt_a_atom(program, pc), sprite);
        if (st != Status::Ok) return st;
        st = puts(printer, " ? ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, ir_stmt_b_atom(program, pc), sprite);
        if (st != Status::Ok) return st;
        st = puts(printer, " : ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, ir_stmt_c_atom(program, pc), sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (stmt_is_bin(op)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, ir_stmt_type(program, pc), SymId{});
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_stmt_dst(program, pc));
        if (st != Status::Ok) return st;
        st = puts(printer, " = ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, ir_stmt_a_atom(program, pc), sprite);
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
        st = print_atom(printer, program, ir_stmt_b_atom(program, pc), sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::Store)) {
        IrSlotId slot = ir_stmt_slot(program, pc);
        SymId owner = ir_slot_owner_name(program, slot);
        (void)sprite;
        if (ir_atom_live(program, ir_stmt_b_atom(program, pc)) && ir_atom_op(program, ir_stmt_b_atom(program, pc)) == static_cast<U8>(AtomOp::Local)) {
            st = put_name(printer, program, ir_atom_name(program, ir_stmt_b_atom(program, pc)));
            if (st != Status::Ok) return st;
            st = puts(printer, ".");
            if (st != Status::Ok) return st;
        }
        st = put_name(printer, program, owner);
        if (st != Status::Ok) return st;
        st = puts(printer, ".");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_slot_name(program, slot));
        if (st != Status::Ok) return st;
        st = puts(printer, " = ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, ir_stmt_a_atom(program, pc), sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::Call)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, ir_stmt_type(program, pc), SymId{});
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_stmt_dst(program, pc));
        if (st != Status::Ok) return st;
        st = puts(printer, " = ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_routine_name(program, ir_stmt_c_routine(program, pc)));
        if (st != Status::Ok) return st;
        st = print_args(printer, program, pc, false, sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::Frame)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_stmt_dst(program, pc));
        if (st != Status::Ok) return st;
        st = puts(printer, " = frame ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_sprite_name(program, ir_stmt_c_sprite(program, pc)));
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::TailFrame)) {
        st = puts(printer, "tail ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, ir_stmt_a_atom(program, pc), sprite);
        if (st != Status::Ok) return st;
        st = print_args(printer, program, pc, true, sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::Tail)) {
        st = puts(printer, "tail ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_sprite_name(program, ir_stmt_c_sprite(program, pc)));
        if (st != Status::Ok) return st;
        st = print_args(printer, program, pc, true, sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::Alloc)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_class_name(program, ir_stmt_c_class(program, pc)));
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_stmt_dst(program, pc));
        if (st != Status::Ok) return st;
        st = puts(printer, " = alloc ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_class_name(program, ir_stmt_c_class(program, pc)));
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::Return)) {
        st = puts(printer, "return ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, ir_stmt_a_atom(program, pc), sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::Halt)) {
        st = puts(printer, "halt ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, ir_stmt_a_atom(program, pc), sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::Label)) {
        st = puts(printer, "label ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_stmt_dst(program, pc));
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::Jmp)) {
        st = puts(printer, "jmp ");
        if (st != Status::Ok) return st;
        IrStmtId target = ir_stmt_b_stmt(program, pc);
        SymId name = ir_stmt_live(program, target) ? ir_stmt_dst(program, target) : SymId{};
        st = put_name(printer, program, name);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::Br)) {
        st = puts(printer, "br ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, ir_stmt_a_atom(program, pc), sprite);
        if (st != Status::Ok) return st;
        st = puts(printer, ", ");
        if (st != Status::Ok) return st;
        IrStmtId then_pc = ir_stmt_b_stmt(program, pc);
        IrStmtId else_pc = ir_stmt_c_stmt(program, pc);
        st = put_name(printer, program, ir_stmt_live(program, then_pc) ? ir_stmt_dst(program, then_pc) : SymId{});
        if (st != Status::Ok) return st;
        st = puts(printer, ", ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_stmt_live(program, else_pc) ? ir_stmt_dst(program, else_pc) : SymId{});
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::Phi)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, ir_stmt_type(program, pc), SymId{});
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_stmt_dst(program, pc));
        if (st != Status::Ok) return st;
        st = puts(printer, " = phi(");
        if (st != Status::Ok) return st;
        Bool first_phi = true;
        for (IrArgId arg = ir_stmt_arg_first(program, pc); !ir_arg_none(arg); arg = ir_stmt_arg_next(program, pc, arg)) {
            if (!first_phi) {
                st = puts(printer, ", ");
                if (st != Status::Ok) return st;
            }
            first_phi = false;
            IrStmtId pred = ir_arg_pred(program, arg);
            if (ir_stmt_none(pred)) st = puts(printer, "entry");
            else st = put_name(printer, program, ir_stmt_live(program, pred) ? ir_stmt_dst(program, pred) : SymId{});
            if (st != Status::Ok) return st;
            st = puts(printer, ": ");
            if (st != Status::Ok) return st;
            st = print_atom(printer, program, ir_arg_atom(program, arg), sprite);
            if (st != Status::Ok) return st;
        }
        st = puts(printer, ");\n");
        return st;
    }
    if (op == static_cast<U8>(StmtOp::Load)) {
        st = puts(printer, "let ");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, ir_stmt_type(program, pc), SymId{});
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_stmt_dst(program, pc));
        if (st != Status::Ok) return st;
        st = puts(printer, " = load ");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, ir_stmt_type(program, pc), SymId{});
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, ir_stmt_a_atom(program, pc), sprite);
        if (st != Status::Ok) return st;
        st = puts(printer, ", ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, ir_stmt_b_atom(program, pc), sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::BufAlloc) || op == static_cast<U8>(StmtOp::BufRealloc)) {
        st = puts(printer, op == static_cast<U8>(StmtOp::BufAlloc) ? "alloc " : "realloc ");
        if (st != Status::Ok) return st;
        IrBufId buf = ir_stmt_c_buf(program, pc);
        st = put_name(printer, program, ir_buf_live(program, buf) ? ir_buf_name(program, buf) : SymId{});
        if (st != Status::Ok) return st;
        st = puts(printer, ", ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, ir_stmt_a_atom(program, pc), sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::BufFree)) {
        st = puts(printer, "free ");
        if (st != Status::Ok) return st;
        IrBufId buf = ir_stmt_c_buf(program, pc);
        st = put_name(printer, program, ir_buf_live(program, buf) ? ir_buf_name(program, buf) : SymId{});
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::AddrStore)) {
        st = puts(printer, "store ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, ir_stmt_a_atom(program, pc), sprite);
        if (st != Status::Ok) return st;
        st = puts(printer, ", ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, ir_stmt_b_atom(program, pc), sprite);
        if (st != Status::Ok) return st;
        st = puts(printer, ", ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, ir_stmt_c_atom(program, pc), sprite);
        if (st != Status::Ok) return st;
        return puts(printer, ";\n");
    }
    if (op == static_cast<U8>(StmtOp::If)) {
        st = puts(printer, "if ");
        if (st != Status::Ok) return st;
        st = print_atom(printer, program, ir_stmt_a_atom(program, pc), sprite);
        if (st != Status::Ok) return st;
        st = puts(printer, " then {\n");
        if (st != Status::Ok) return st;
        st = print_chain(printer, program, ir_stmt_b_stmt(program, pc), sprite);
        if (st != Status::Ok) return st;
        st = puts(printer, "  } else {\n");
        if (st != Status::Ok) return st;
        st = print_chain(printer, program, ir_stmt_c_stmt(program, pc), sprite);
        if (st != Status::Ok) return st;
        return puts(printer, "  }\n");
    }
    return puts(printer, "?\n");
}

static Status print_unit_tables(Printer* printer, const Program* program) noexcept {
    if (program == nullptr || printer == nullptr) return Status::BadArg;
    Status ready = printer_ready(printer);
    if (ready != Status::Ok) return ready;
    printer->saved_root = printer->root;
    printer->root = PieceRoot{};
    printer->len = 0;
    if (printer->buf != nullptr && printer->cap != 0) printer->buf[0] = 0;
    for (IrClassId c = ir_class_first(program); !ir_class_none(c); c = ir_next_class(program, c)) {
        Status st = puts(printer, "class ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_class_name(program, c));
        if (st != Status::Ok) return st;
        st = puts(printer, ";\n");
        if (st != Status::Ok) return st;
    }
    if (!ir_class_none(ir_class_first(program))) {
        Status st = puts(printer, "\n");
        if (st != Status::Ok) return st;
    }
    for (IrBufId b = ir_buf_first(program); !ir_buf_none(b); b = ir_next_buf(program, b)) {
        Status st = put_bt(printer, ir_buf_bt(program, b));
        if (st != Status::Ok) return st;
        if (ir_buf_kind(program, b) == static_cast<U8>(BufKind::Lazy)) st = puts(printer, "lazy ");
        else if (ir_buf_kind(program, b) == static_cast<U8>(BufKind::Fixed)) st = puts(printer, "fixed ");
        if (st != Status::Ok) return st;
        st = puts(printer, "buffer ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_buf_name(program, b));
        if (st != Status::Ok) return st;
        if (ir_buf_kind(program, b) != static_cast<U8>(BufKind::Explicit)) {
            st = puts(printer, ", ");
            if (st != Status::Ok) return st;
            st = put_u64(printer, ir_buf_size(program, b));
            if (st != Status::Ok) return st;
        }
        st = puts(printer, ";\n");
        if (st != Status::Ok) return st;
    }
    if (!ir_buf_none(ir_buf_first(program))) {
        Status st = puts(printer, "\n");
        if (st != Status::Ok) return st;
    }
    for (IrRoutineId r = ir_routine_first(program); !ir_routine_none(r); r = ir_next_routine(program, r)) {
        Status st = puts(printer, "routine ");
        if (st != Status::Ok) return st;
        st = put_type(printer, program, ir_routine_result(program, r), SymId{});
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_routine_name(program, r));
        if (st != Status::Ok) return st;
        st = puts(printer, "(");
        if (st != Status::Ok) return st;
        Bool first_param = true;
        for (IrParamId p = ir_routine_param_first(program, r); !ir_param_none(p); p = ir_routine_param_next(program, r, p)) {
            if (!first_param) {
                st = puts(printer, ", ");
                if (st != Status::Ok) return st;
            }
            first_param = false;
            st = put_bt(printer, ir_param_bt(program, p));
            if (st != Status::Ok) return st;
            st = put_type(printer, program, ir_param_type(program, p), SymId{});
            if (st != Status::Ok) return st;
            st = puts(printer, " ");
            if (st != Status::Ok) return st;
            st = put_name(printer, program, ir_param_name(program, p));
            if (st != Status::Ok) return st;
        }
        st = puts(printer, ") {\n");
        if (st != Status::Ok) return st;
        st = print_chain(printer, program, ir_routine_entry(program, r), IrSpriteId{});
        if (st != Status::Ok) return st;
        st = puts(printer, "}\n\n");
        if (st != Status::Ok) return st;
    }
    for (IrSpriteId s = ir_sprite_first(program); !ir_sprite_none(s); s = ir_next_sprite(program, s)) {
        Status st = puts(printer, "sprite ");
        if (st != Status::Ok) return st;
        st = put_name(printer, program, ir_sprite_name(program, s));
        if (st != Status::Ok) return st;
        st = puts(printer, "(");
        if (st != Status::Ok) return st;
        if (ir_class_live(program, ir_sprite_class(program, s))) {
            st = put_name(printer, program, ir_class_name(program, ir_sprite_class(program, s)));
            if (st != Status::Ok) return st;
            st = puts(printer, " ");
            if (st != Status::Ok) return st;
        }
        Bool first_param = true;
        for (IrParamId p = ir_sprite_param_first(program, s); !ir_param_none(p); p = ir_sprite_param_next(program, s, p)) {
            if (!first_param) {
                st = puts(printer, ", ");
                if (st != Status::Ok) return st;
            }
            if (!first_param) {
                IrClassId cls = ir_param_class(program, p);
                SymId cname = ir_class_live(program, cls) ? ir_class_name(program, cls) : SymId{};
                st = put_bt(printer, ir_param_bt(program, p));
                if (st != Status::Ok) return st;
                st = put_type(printer, program, ir_param_type(program, p), cname);
                if (st != Status::Ok) return st;
                st = puts(printer, " ");
                if (st != Status::Ok) return st;
            }
            first_param = false;
            st = put_name(printer, program, ir_param_name(program, p));
            if (st != Status::Ok) return st;
        }
        st = puts(printer, ") {\n");
        if (st != Status::Ok) return st;
        for (IrSlotId slot = ir_slot_first(program); !ir_slot_none(slot); slot = ir_next_slot(program, slot)) {
            if (!sym_eq(ir_slot_owner_name(program, slot), ir_sprite_name(program, s))) continue;
            st = puts(printer, "  var ");
            if (st != Status::Ok) return st;
            st = put_bt(printer, ir_slot_bt(program, slot));
            if (st != Status::Ok) return st;
            st = put_type(printer, program, ir_slot_type(program, slot), SymId{});
            if (st != Status::Ok) return st;
            st = puts(printer, " ");
            if (st != Status::Ok) return st;
            st = put_name(printer, program, ir_slot_owner_name(program, slot));
            if (st != Status::Ok) return st;
            st = puts(printer, ".");
            if (st != Status::Ok) return st;
            st = put_name(printer, program, ir_slot_name(program, slot));
            if (st != Status::Ok) return st;
            if (ir_slot_init_data(program, slot) != 0 || ir_slot_init_kind(program, slot) == static_cast<U8>(ValKind::Bool)) {
                st = puts(printer, " = ");
                if (st != Status::Ok) return st;
                if (ir_slot_init_kind(program, slot) == static_cast<U8>(ValKind::Bool)) st = puts(printer, ir_slot_init_data(program, slot) ? "true" : "false");
                else if (type_is_float(ir_slot_type(program, slot))) st = put_f64(printer, float_value(ir_slot_init_data(program, slot), ir_slot_init_kind(program, slot)));
                else if (type_is_uint(ir_slot_type(program, slot))) st = put_u64(printer, static_cast<U64>(ir_slot_init_data(program, slot)));
                else st = put_i64(printer, ir_slot_init_data(program, slot));
                if (st != Status::Ok) return st;
            }
            st = puts(printer, ";\n");
            if (st != Status::Ok) return st;
        }
        st = print_chain(printer, program, ir_sprite_entry(program, s), s);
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
    U32 pc_n = 0;
    for (IrStmtId pc = ir_stmt_first(program); !ir_stmt_none(pc); pc = ir_next_stmt(program, pc)) {
        st = puts(printer, "  ");
        if (st != Status::Ok) return st;
        st = put_u64(printer, pc_n++);
        if (st != Status::Ok) return st;
        st = puts(printer, " ");
        if (st != Status::Ok) return st;
        st = puts(printer, stmt_op_name(ir_stmt_op(program, pc)));
        if (st != Status::Ok) return st;
        st = puts(printer, " demand=");
        if (st != Status::Ok) return st;
        U32 flags = ir_stmt_flags(program, pc);
        if (stmt_has_flag(flags, DemandStatic)) st = puts(printer, "Static");
        else if (stmt_has_flag(flags, DemandDynamic)) st = puts(printer, "Dynamic");
        else st = puts(printer, "Infer");
        if (st != Status::Ok) return st;
        st = puts(printer, " time=");
        if (st != Status::Ok) return st;
        st = puts(printer, bind_name(ir_stmt_bt(program, pc)));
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

static Status print_program_tables(ArcState* st, Printer* printer) noexcept {
    if (st == nullptr) return Status::BadArg;
    return print_unit_tables(printer, arc_program(st));
}

static Status print_residual_program_tables(ArcState* st, Printer* printer) noexcept {
    if (st == nullptr) return Status::BadArg;
    return print_unit_tables(printer, arc_residual(st));
}

static Status print_division_tables(ArcState* st, Printer* printer) noexcept {
    if (st == nullptr || printer == nullptr) return Status::BadArg;
    const Program* program = arc_program(st);
    if (program == nullptr) return Status::BadArg;
    Status ready = printer_ready(printer);
    if (ready != Status::Ok) return ready;
    printer->saved_root = printer->root;
    printer->root = PieceRoot{};
    printer->len = 0;
    if (printer->buf != nullptr && printer->cap != 0) printer->buf[0] = 0;
    Status printed = puts(printer, "division\n");
    if (printed != Status::Ok) return printed;
    return print_flag_table(program, printer);
}

static Status print_residual_tables(ArcState* st, Printer* printer) noexcept {
    if (st == nullptr) return Status::BadArg;
    const Program* program = arc_residual(st);
    if (program == nullptr) return Status::BadArg;
    Status printed = print_residual_program_tables(st, printer);
    if (printed != Status::Ok) return printed;
    return print_flag_table(program, printer);
}

Printer* printer_alloc(Arena* arena) noexcept {
    if (arena == nullptr) return nullptr;
    return static_cast<Printer*>(arena_alloc(arena, sizeof(Printer), alignof(Printer)));
}

Status print_open(Printer* printer, Arena* arena) noexcept {
    if (printer == nullptr || arena == nullptr) return Status::BadArg;
    mem_set(printer, 0, sizeof(Printer));
    printer->arena = arena;
    printer->root = PieceRoot{};
    printer->saved_root = PieceRoot{};
    return Status::Ok;
}

const Char* print_buf(const Printer* printer) noexcept { return printer == nullptr ? nullptr : printer->buf; }
U32 print_len(const Printer* printer) noexcept { return printer == nullptr ? 0 : printer->len; }
PieceRoot print_root(const Printer* printer) noexcept { return printer == nullptr ? PieceRoot{} : printer->root; }
PieceRoot print_saved_root(const Printer* printer) noexcept { return printer == nullptr ? PieceRoot{} : printer->saved_root; }
Status print_flatten(const Printer* printer, PieceRoot root, Char* out, U32 cap, U32* len) noexcept {
    if (printer == nullptr) return Status::BadArg;
    return piece_flatten_text(&printer->text, root, out, cap, len);
}

Status print_program(ArcState* st, Printer* printer) noexcept {
    if (st == nullptr) return Status::BadArg;
    return print_program_tables(st, printer);
}

Status print_division(ArcState* st, Printer* printer) noexcept {
    if (st == nullptr) return Status::BadArg;
    return print_division_tables(st, printer);
}

Status print_residual(ArcState* st, Printer* printer) noexcept {
    if (st == nullptr) return Status::BadArg;
    return print_residual_tables(st, printer);
}

Status print_residual_program(ArcState* st, Printer* printer) noexcept {
    if (st == nullptr) return Status::BadArg;
    return print_residual_program_tables(st, printer);
}

} // namespace pe
