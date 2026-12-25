#include "pe/api.hpp"
#include "pe/num.hpp"

#include <stdio.h>

namespace pe {

static Bool read_file(const Char* path, Session* session, const Char** src, U32* len) noexcept {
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
    Char* buf = static_cast<Char*>(arena_alloc(&session->arena, static_cast<Size>(size) + 1u, 1));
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

static Void mark_dynamic(Session* session, const Char* name, Bind* binds, U32* bind_n, AbsVal* main_args, U32 main_n) noexcept {
    U32 dot = 0;
    U32 len = cstr_len(name);
    while (dot < len && name[dot] != '.') ++dot;
    if (dot < len) {
        U32 sname = program_find_name(&session->program, name, dot);
        U32 vname = program_find_name(&session->program, name + dot + 1u, len - dot - 1u);
        U32 slot = program_find_slot(&session->program, sname, vname);
        if (slot != kNone && *bind_n < 32) {
            binds[*bind_n].slot = slot;
            binds[*bind_n].value = 0;
            binds[*bind_n].kind = 0;
            binds[*bind_n].is_static = 0;
            ++*bind_n;
        }
        return;
    }
    U32 pname = program_find_name(&session->program, name, len);
    for (U32 p = 0; p < main_n; ++p) {
        U32 at = program_sprite_value_param(&session->program, session->program.main_sprite, p);
        U32 id = at == kNone ? kNone : session->program.param_name[at];
        if (id == pname) {
            main_args[p].op = static_cast<U8>(AbsOp::Dynamic);
            main_args[p].payload = 0;
            main_args[p].atom = program_add_atom(&session->program, AtomOp::Local, static_cast<I64>(pname));
        }
    }
}

} // namespace pe

int main(int argc, char** argv) {
    using namespace pe;
    if (argc < 3) {
        usage();
        return 1;
    }
    Session session{};
    if (session_open(&session) != Status::Ok) return 1;
    const Char* src = nullptr;
    U32 n = 0;
    if (!read_file(argv[2], &session, &src, &n)) {
        fprintf(stderr, "cannot read %s\n", argv[2]);
        session_close(&session);
        return 1;
    }
    Status st = session_load(&session, src, n);
    if (st != Status::Ok) {
        fprintf(stderr, "parse error %d at %u:%u: %s\n", static_cast<int>(st), session.error.line, session.error.col, session.error.message);
        session_close(&session);
        return 1;
    }
    if (cstr_eq(argv[1], "run")) {
        U32 expect = program_sprite_value_argc(&session.program, session.program.main_sprite);
        U32 nargs = static_cast<U32>(argc - 3);
        if (nargs != expect) {
            fprintf(stderr, "expected %u arguments, got %u\n", expect, nargs);
            session_close(&session);
            return 1;
        }
        Value* args = static_cast<Value*>(arena_alloc(&session.arena, sizeof(Value) * (nargs + 1u), alignof(Value)));
        if (args == nullptr) {
            session_close(&session);
            return 1;
        }
        for (U32 i = 0; i < nargs; ++i) {
            U32 at = program_sprite_value_param(&session.program, session.program.main_sprite, i);
            U8 ptype = at == kNone ? static_cast<U8>(Type::Int) : session.program.param_type[at];
            if (!bind_cli_value(argv[i + 3], ptype, &args[i].data, &args[i].kind)) {
                fprintf(stderr, "bad argument %s\n", argv[i + 3]);
                session_close(&session);
                return 1;
            }
        }
        Value result{};
        st = session_run(&session, args, nargs, &result);
        if (st != Status::Ok) {
            fprintf(stderr, "runtime error %d\n", static_cast<int>(st));
            session_close(&session);
            return 1;
        }
        printf("%lld\n", static_cast<long long>(result.data));
        session_close(&session);
        return 0;
    }
    if (cstr_eq(argv[1], "specialize")) {
        Bind binds[32];
        U32 bind_n = 0;
        U32 main_n = program_sprite_value_argc(&session.program, session.program.main_sprite);
        AbsVal* main_args = static_cast<AbsVal*>(arena_alloc(&session.arena, sizeof(AbsVal) * (main_n + 1u), alignof(AbsVal)));
        if (main_args == nullptr) {
            session_close(&session);
            return 1;
        }
        for (U32 i = 0; i < main_n; ++i) {
            main_args[i].op = static_cast<U8>(AbsOp::Dynamic);
            U32 at = program_sprite_value_param(&session.program, session.program.main_sprite, i);
            U32 pname = at == kNone ? 0 : session.program.param_name[at];
            main_args[i].atom = program_add_atom(&session.program, AtomOp::Local, static_cast<I64>(pname));
        }
        for (int i = 3; i < argc; ++i) {
            if (cstr_eq(argv[i], "--static") && i + 1 < argc) {
                const Char* spec = argv[++i];
                U32 eq = 0;
                while (spec[eq] != 0 && spec[eq] != '=') ++eq;
                if (spec[eq] != '=') {
                    fprintf(stderr, "expected name=value after --static\n");
                    session_close(&session);
                    return 1;
                }
                U32 dot = 0;
                while (dot < eq && spec[dot] != '.') ++dot;
                if (dot < eq) {
                    U32 sname = program_find_name(&session.program, spec, dot);
                    U32 vname = program_find_name(&session.program, spec + dot + 1u, eq - dot - 1u);
                    U32 slot = program_find_slot(&session.program, sname, vname);
                    if (slot != kNone && bind_n < 32) {
                        I64 v = 0;
                        U8 kind = 0;
                        if (!bind_cli_value(spec + eq + 1u, session.program.slot_type[slot], &v, &kind)) {
                            fprintf(stderr, "bad static value\n");
                            session_close(&session);
                            return 1;
                        }
                        binds[bind_n].slot = slot;
                        binds[bind_n].value = v;
                        binds[bind_n].kind = kind;
                        binds[bind_n].is_static = 1;
                        ++bind_n;
                    }
                } else {
                    U32 pname = program_find_name(&session.program, spec, eq);
                    for (U32 p = 0; p < main_n; ++p) {
                        U32 at = program_sprite_value_param(&session.program, session.program.main_sprite, p);
                        U32 id = at == kNone ? kNone : session.program.param_name[at];
                        if (id == pname) {
                            U8 ptype = session.program.param_type[at];
                            I64 v = 0;
                            U8 kind = 0;
                            if (!bind_cli_value(spec + eq + 1u, ptype, &v, &kind)) {
                                fprintf(stderr, "bad static value\n");
                                session_close(&session);
                                return 1;
                            }
                            main_args[p].op = ptype == static_cast<U8>(Type::Bool) ? static_cast<U8>(AbsOp::StaticBool) : static_cast<U8>(AbsOp::StaticInt);
                            main_args[p].pad[0] = kind;
                            main_args[p].payload = v;
                            main_args[p].atom = kNone;
                        }
                    }
                }
            } else if (cstr_eq(argv[i], "--dynamic") && i + 1 < argc) {
                mark_dynamic(&session, argv[++i], binds, &bind_n, main_args, main_n);
            }
        }
        Program residual{};
        st = session_specialize(&session, binds, bind_n, main_args, main_n, &residual);
        if (st != Status::Ok) {
            fprintf(stderr, "specialize error %d\n", static_cast<int>(st));
            session_close(&session);
            return 1;
        }
        Printer printer{};
        printer.arena = &session.arena;
        st = print_program(&residual, &printer);
        if (st != Status::Ok) {
            session_close(&session);
            return 1;
        }
        fwrite(printer.buf, 1, printer.len, stdout);
        session_close(&session);
        return 0;
    }
    if (cstr_eq(argv[1], "division")) {
        Printer printer{};
        printer.arena = &session.arena;
        st = print_division(&session.program, &printer);
        if (st != Status::Ok) {
            session_close(&session);
            return 1;
        }
        fwrite(printer.buf, 1, printer.len, stdout);
        session_close(&session);
        return 0;
    }
    if (cstr_eq(argv[1], "residual")) {
        Bind binds[32];
        U32 bind_n = 0;
        U32 main_n = program_sprite_value_argc(&session.program, session.program.main_sprite);
        AbsVal* main_args = static_cast<AbsVal*>(arena_alloc(&session.arena, sizeof(AbsVal) * (main_n + 1u), alignof(AbsVal)));
        if (main_args == nullptr) {
            session_close(&session);
            return 1;
        }
        for (U32 i = 0; i < main_n; ++i) {
            main_args[i].op = static_cast<U8>(AbsOp::Dynamic);
            U32 at = program_sprite_value_param(&session.program, session.program.main_sprite, i);
            U32 pname = at == kNone ? 0 : session.program.param_name[at];
            main_args[i].atom = program_add_atom(&session.program, AtomOp::Local, static_cast<I64>(pname));
        }
        Program residual{};
        st = session_specialize(&session, binds, bind_n, main_args, main_n, &residual);
        if (st != Status::Ok) {
            fprintf(stderr, "specialize error %d\n", static_cast<int>(st));
            session_close(&session);
            return 1;
        }
        Printer printer{};
        printer.arena = &session.arena;
        st = print_residual(&residual, &printer);
        if (st != Status::Ok) {
            session_close(&session);
            return 1;
        }
        fwrite(printer.buf, 1, printer.len, stdout);
        session_close(&session);
        return 0;
    }
    usage();
    session_close(&session);
    return 1;
}
