#include "pe/api.hpp"
#include "pe/num.hpp"
#include "pe/sym.hpp"

#include <stdio.h>

namespace pe {

static Bool read_file(const Char* path, ArcState* state, const Char** src, U32* len) noexcept {
    FILE* f = fopen(path, "rb");
    if (f == nullptr) return false;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return false;
    }
    long size = ftell(f);
    if (size < 0) {
        fclose(f);
        return false;
    }
    if (fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return false;
    }
    Char* buf = static_cast<Char*>(arena_alloc(arc_arena(state), static_cast<Size>(size) + 1u, 1));
    if (buf == nullptr) {
        fclose(f);
        return false;
    }
    Size n = fread(buf, 1, static_cast<Size>(size), f);
    fclose(f);
    if (n != static_cast<Size>(size)) return false;
    buf[n] = 0;
    *src = buf;
    *len = static_cast<U32>(n);
    return true;
}

static Bool parse_i64(const Char* s, I64* out) noexcept {
    if (s == nullptr || s[0] == 0) return false;
    U32 k = 0;
    I64 sign = 1;
    if (s[0] == '-') {
        sign = -1;
        k = 1;
        if (s[k] == 0) return false;
    }
    I64 v = 0;
    Bool any = false;
    while (s[k] >= '0' && s[k] <= '9') {
        v = v * 10 + (s[k] - '0');
        ++k;
        any = true;
    }
    if (!any || s[k] != 0) return false;
    *out = v * sign;
    return true;
}

static Bool parse_f64(const Char* s, double* out) noexcept {
    if (s == nullptr || s[0] == 0 || out == nullptr) return false;
    U32 k = 0;
    double sign = 1.0;
    if (s[0] == '-') {
        sign = -1.0;
        k = 1;
        if (s[k] == 0) return false;
    }
    double v = 0;
    Bool any = false;
    while (s[k] >= '0' && s[k] <= '9') {
        v = v * 10.0 + static_cast<double>(s[k] - '0');
        ++k;
        any = true;
    }
    if (s[k] == '.') {
        ++k;
        double frac = 0.1;
        while (s[k] >= '0' && s[k] <= '9') {
            v += frac * static_cast<double>(s[k] - '0');
            frac *= 0.1;
            ++k;
            any = true;
        }
    }
    if (!any || s[k] != 0) return false;
    *out = v * sign;
    return true;
}

static Bool bind_cli_value(const Char* text, U8 type, I64* data, U8* kind) noexcept {
    if (data == nullptr || kind == nullptr) return false;
    if (type_is_float(type)) {
        double fv = 0;
        if (!parse_f64(text, &fv)) return false;
        Value in{};
        mem_copy(&in.data, &fv, 8);
        in.kind = static_cast<U8>(ValKind::F64);
        Value out{};
        if (!num_cast(in, type, &out)) return false;
        *data = out.data;
        *kind = out.kind;
        return true;
    }
    I64 v = 0;
    if (!parse_i64(text, &v)) return false;
    *data = v;
    *kind = type == static_cast<U8>(Type::Bool) ? static_cast<U8>(ValKind::Bool) : type_kind(type);
    return true;
}

static Void usage() noexcept {
    fprintf(stderr, "usage: pe run <file> [args...]\n");
    fprintf(stderr, "       pe specialize <file> [--static name=value] [--dynamic name]\n");
    fprintf(stderr, "       pe division <file>\n");
    fprintf(stderr, "       pe residual <file>\n");
}

static Void mark_dynamic(ArcState* state, const Char* name, Bind* binds, U32* bind_n, AbsVal* main_args, U32 main_n) noexcept {
    U32 dot = 0;
    U32 len = cstr_len(name);
    while (dot < len && name[dot] != '.') ++dot;
    if (dot < len) {
        SymId sname = sym_find(program_syms(arc_program(state)), name, dot);
        SymId vname = sym_find(program_syms(arc_program(state)), name + dot + 1u, len - dot - 1u);
        IrSlotId slot = program_find_slot(arc_program(state), sname, vname);
        if (!ir_slot_none(slot) && *bind_n < 32) {
            binds[*bind_n].slot = slot;
            binds[*bind_n].value = 0;
            binds[*bind_n].kind = 0;
            binds[*bind_n].is_static = 0;
            ++*bind_n;
        }
        return;
    }
    SymId pname = sym_find(program_syms(arc_program(state)), name, len);
    U32 p = 0;
    for (IrParamId at = ir_sprite_value_param_first(arc_program(state), ir_main_sprite(arc_program(state))); !ir_param_none(at) && p < main_n; at = ir_sprite_value_param_next(arc_program(state), ir_main_sprite(arc_program(state)), at)) {
        SymId id = ir_param_name(arc_program(state), at);
        if (id == pname) {
            main_args[p].op = static_cast<U8>(AbsOp::Dynamic);
            main_args[p].payload = 0;
            main_args[p].atom = program_add_local(arc_program(state), pname);
        }
        p += 1;
    }
}

} // namespace pe

int main(int argc, char** argv) {
    using namespace pe;
    if (argc < 3) {
        usage();
        return 1;
    }
    ArcState* state = arc_alloc();
    if (arc_open(state) != Status::Ok) return 1;
    const Char* src = nullptr;
    U32 n = 0;
    if (!read_file(argv[2], state, &src, &n)) {
        fprintf(stderr, "cannot read %s\n", argv[2]);
        arc_close(state);
        return 1;
    }
    Status st = arc_load(state, src, n);
    if (st != Status::Ok) {
        fprintf(stderr, "parse error %d at %u:%u: %s\n", static_cast<int>(st), arc_error(state)->line, arc_error(state)->col, arc_error(state)->message);
        arc_close(state);
        return 1;
    }
    if (cstr_eq(argv[1], "run")) {
        U32 expect = program_sprite_value_argc(arc_program(state), ir_main_sprite(arc_program(state)));
        U32 nargs = static_cast<U32>(argc - 3);
        if (nargs != expect) {
            fprintf(stderr, "expected %u arguments, got %u\n", expect, nargs);
            arc_close(state);
            return 1;
        }
        Value* args = static_cast<Value*>(arena_alloc(arc_arena(state), sizeof(Value) * (nargs + 1u), alignof(Value)));
        if (args == nullptr) {
            arc_close(state);
            return 1;
        }
        U32 i = 0;
        for (IrParamId at = ir_sprite_value_param_first(arc_program(state), ir_main_sprite(arc_program(state))); !ir_param_none(at) && i < nargs; at = ir_sprite_value_param_next(arc_program(state), ir_main_sprite(arc_program(state)), at)) {
            U8 ptype = ir_param_type(arc_program(state), at);
            if (!bind_cli_value(argv[i + 3], ptype, &args[i].data, &args[i].kind)) {
                fprintf(stderr, "bad argument %s\n", argv[i + 3]);
                arc_close(state);
                return 1;
            }
            i += 1;
        }
        Value result{};
        st = arc_run(state, args, nargs, &result);
        if (st != Status::Ok) {
            fprintf(stderr, "runtime error %d\n", static_cast<int>(st));
            arc_close(state);
            return 1;
        }
        printf("%lld\n", static_cast<long long>(result.data));
        arc_close(state);
        return 0;
    }
    if (cstr_eq(argv[1], "specialize")) {
        Bind binds[32];
        U32 bind_n = 0;
        U32 main_n = program_sprite_value_argc(arc_program(state), ir_main_sprite(arc_program(state)));
        AbsVal* main_args = static_cast<AbsVal*>(arena_alloc(arc_arena(state), sizeof(AbsVal) * (main_n + 1u), alignof(AbsVal)));
        if (main_args == nullptr) {
            arc_close(state);
            return 1;
        }
        U32 i = 0;
        for (IrParamId at = ir_sprite_value_param_first(arc_program(state), ir_main_sprite(arc_program(state))); !ir_param_none(at) && i < main_n; at = ir_sprite_value_param_next(arc_program(state), ir_main_sprite(arc_program(state)), at)) {
            main_args[i].op = static_cast<U8>(AbsOp::Dynamic);
            SymId pname = ir_param_name(arc_program(state), at);
            main_args[i].atom = program_add_local(arc_program(state), pname);
            i += 1;
        }
        for (int i = 3; i < argc; ++i) {
            if (cstr_eq(argv[i], "--static") && i + 1 < argc) {
                const Char* spec = argv[++i];
                U32 eq = 0;
                while (spec[eq] != 0 && spec[eq] != '=') ++eq;
                if (spec[eq] != '=') {
                    fprintf(stderr, "expected name=value after --static\n");
                    arc_close(state);
                    return 1;
                }
                U32 dot = 0;
                while (dot < eq && spec[dot] != '.') ++dot;
                if (dot < eq) {
                    SymId sname = sym_find(program_syms(arc_program(state)), spec, dot);
                    SymId vname = sym_find(program_syms(arc_program(state)), spec + dot + 1u, eq - dot - 1u);
                    IrSlotId slot = program_find_slot(arc_program(state), sname, vname);
                    if (!ir_slot_none(slot) && bind_n < 32) {
                        I64 v = 0;
                        U8 kind = 0;
                        if (!bind_cli_value(spec + eq + 1u, ir_slot_type(arc_program(state), slot), &v, &kind)) {
                            fprintf(stderr, "bad static value\n");
                            arc_close(state);
                            return 1;
                        }
                        binds[bind_n].slot = slot;
                        binds[bind_n].value = v;
                        binds[bind_n].kind = kind;
                        binds[bind_n].is_static = 1;
                        ++bind_n;
                    }
                } else {
                    SymId pname = sym_find(program_syms(arc_program(state)), spec, eq);
                    U32 p = 0;
                    for (IrParamId at = ir_sprite_value_param_first(arc_program(state), ir_main_sprite(arc_program(state))); !ir_param_none(at) && p < main_n; at = ir_sprite_value_param_next(arc_program(state), ir_main_sprite(arc_program(state)), at)) {
                        SymId id = ir_param_name(arc_program(state), at);
                        if (id == pname) {
                            U8 ptype = ir_param_type(arc_program(state), at);
                            I64 v = 0;
                            U8 kind = 0;
                            if (!bind_cli_value(spec + eq + 1u, ptype, &v, &kind)) {
                                fprintf(stderr, "bad static value\n");
                                arc_close(state);
                                return 1;
                            }
                            main_args[p].op = ptype == static_cast<U8>(Type::Bool) ? static_cast<U8>(AbsOp::StaticBool) : static_cast<U8>(AbsOp::StaticInt);
                            main_args[p].pad[0] = kind;
                            main_args[p].payload = v;
                            main_args[p].atom = IrAtomId{};
                        }
                        p += 1;
                    }
                }
            } else if (cstr_eq(argv[i], "--dynamic") && i + 1 < argc) {
                mark_dynamic(state, argv[++i], binds, &bind_n, main_args, main_n);
            }
        }
        Program* residual = program_alloc(arc_arena(state));
        st = arc_specialize(state, binds, bind_n, main_args, main_n, residual);
        if (st != Status::Ok) {
            fprintf(stderr, "specialize error %d\n", static_cast<int>(st));
            arc_close(state);
            return 1;
        }
        Printer* printer = printer_alloc(arc_arena(state));
        if (print_open(printer, arc_arena(state)) != Status::Ok) {
            arc_close(state);
            return 1;
        }
        st = print_program(state, residual, printer);
        if (st != Status::Ok) {
            arc_close(state);
            return 1;
        }
        fwrite(print_buf(printer), 1, print_len(printer), stdout);
        arc_close(state);
        return 0;
    }
    if (cstr_eq(argv[1], "division")) {
        Printer* printer = printer_alloc(arc_arena(state));
        if (print_open(printer, arc_arena(state)) != Status::Ok) {
            arc_close(state);
            return 1;
        }
        st = print_division(state, arc_program(state), printer);
        if (st != Status::Ok) {
            arc_close(state);
            return 1;
        }
        fwrite(print_buf(printer), 1, print_len(printer), stdout);
        arc_close(state);
        return 0;
    }
    if (cstr_eq(argv[1], "residual")) {
        Bind binds[32];
        U32 bind_n = 0;
        U32 main_n = program_sprite_value_argc(arc_program(state), ir_main_sprite(arc_program(state)));
        AbsVal* main_args = static_cast<AbsVal*>(arena_alloc(arc_arena(state), sizeof(AbsVal) * (main_n + 1u), alignof(AbsVal)));
        if (main_args == nullptr) {
            arc_close(state);
            return 1;
        }
        U32 i = 0;
        for (IrParamId at = ir_sprite_value_param_first(arc_program(state), ir_main_sprite(arc_program(state))); !ir_param_none(at) && i < main_n; at = ir_sprite_value_param_next(arc_program(state), ir_main_sprite(arc_program(state)), at)) {
            main_args[i].op = static_cast<U8>(AbsOp::Dynamic);
            SymId pname = ir_param_name(arc_program(state), at);
            main_args[i].atom = program_add_local(arc_program(state), pname);
            i += 1;
        }
        Program* residual = program_alloc(arc_arena(state));
        st = arc_specialize(state, binds, bind_n, main_args, main_n, residual);
        if (st != Status::Ok) {
            fprintf(stderr, "specialize error %d\n", static_cast<int>(st));
            arc_close(state);
            return 1;
        }
        Printer* printer = printer_alloc(arc_arena(state));
        if (print_open(printer, arc_arena(state)) != Status::Ok) {
            arc_close(state);
            return 1;
        }
        st = print_residual(state, residual, printer);
        if (st != Status::Ok) {
            arc_close(state);
            return 1;
        }
        fwrite(print_buf(printer), 1, print_len(printer), stdout);
        arc_close(state);
        return 0;
    }
    usage();
    arc_close(state);
    return 1;
}
