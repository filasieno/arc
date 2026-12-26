#include "pe/api.hpp"
#include "pe/bta.hpp"
#include "pe/sym.hpp"

namespace pe {

// Binding-time analysis (Jones):
// 1. Resolve labels, then walk each unit CFG and classify reachable pcs onto
//    one job list per statement opcode.
// 2. Load the opcode column first. Payload atoms load only inside that kernel.
// 3. Each kernel assumes every pc is already that opcode. Binding time is a
//    column: Static, Dynamic. Membership of a name in the static table is the
//    boolean; kernels join those columns, they do not re-decode annotations.
// 4. A static annotation is a demand that the name stay in the static table.
//    Constants enter as Static. Unannotated parameters enter as Dynamic.

enum class Bt : U8 { Static = 0, Dynamic = 1 };

struct BtaJobs {
    U32* ids[static_cast<U32>(StmtOp::Count)];
    U32 count[static_cast<U32>(StmtOp::Count)];
};

static Void bta_error(ParseError* error, const Char* msg) noexcept {
    if (error == nullptr || error->message[0] != 0) return;
    U32 n = 0;
    while (msg[n] != 0 && n + 1u < sizeof(error->message)) {
        error->message[n] = msg[n];
        ++n;
    }
    error->message[n] = 0;
}

static Bt join_bt(Bt a, Bt b) noexcept { return a == Bt::Dynamic || b == Bt::Dynamic ? Bt::Dynamic : Bt::Static; }

static U32 ncount(const Program* program) noexcept {
    return program == nullptr || program->syms == nullptr ? 0 : program->syms->sym_count;
}

static U32 nix(const Program* program, SymId name) noexcept {
    if (program == nullptr || program->syms == nullptr) return id_none();
    return sym_index(program->syms, name);
}

static Bt atom_bt(const Program* program, const U8* name_bt, const U8* slot_bt, U32 atom) noexcept {
    if (atom >= program->atom_count) return Bt::Dynamic;
    U8 op = program->atom_op[atom];
    if (op == static_cast<U8>(AtomOp::Int) || op == static_cast<U8>(AtomOp::Bool) || op == static_cast<U8>(AtomOp::Float)) return Bt::Static;
    if (op == static_cast<U8>(AtomOp::Local)) {
        U32 name = nix(program, program->atom_name[atom]);
        if (name >= ncount(program)) return Bt::Dynamic;
        return static_cast<Bt>(name_bt[name]);
    }
    if (op == static_cast<U8>(AtomOp::Slot)) {
        U32 slot = static_cast<U32>(program->atom_payload[atom]);
        if (slot >= program->slot_count) return Bt::Dynamic;
        Bt got = static_cast<Bt>(slot_bt[slot]);
        U32 frame = nix(program, program->atom_frame[atom]);
        if (frame >= ncount(program)) return Bt::Dynamic;
        return join_bt(got, static_cast<Bt>(name_bt[frame]));
    }
    if (op == static_cast<U8>(AtomOp::Buf)) {
        U32 buf = static_cast<U32>(program->atom_payload[atom]);
        if (buf >= program->buf_count) return Bt::Dynamic;
        if (program->buf_bt[buf] == static_cast<U8>(BindTime::Dynamic)) return Bt::Dynamic;
        return Bt::Static;
    }
    return Bt::Dynamic;
}

static Status collect_unit(Program* program, U32 entry, BtaJobs* jobs) noexcept {
    U8* seen = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    U32* stack = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
    if (seen == nullptr || stack == nullptr) return Status::Full;
    mem_set(seen, 0, program->stmt_count);
    for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) jobs->count[k] = 0;
    U32 sp = 0;
    if (entry != id_none()) stack[sp++] = entry;
    while (sp != 0) {
        U32 pc = stack[--sp];
        if (pc == id_none() || pc >= program->stmt_count || seen[pc]) continue;
        seen[pc] = 1;
        U8 op = program->stmt_op[pc];
        if (op >= static_cast<U8>(StmtOp::Count)) return Status::BadArg;
        jobs->ids[op][jobs->count[op]++] = pc;
        if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
            stack[sp++] = program->stmt_b[pc];
            stack[sp++] = program->stmt_c[pc];
        } else if (op == static_cast<U8>(StmtOp::Jmp)) {
            stack[sp++] = program->stmt_b[pc];
        } else if (program->stmt_next[pc] != id_none()) {
            stack[sp++] = program->stmt_next[pc];
        }
    }
    return Status::Ok;
}

static Bool kernel_const_let(Program* program, const U32* jobs, U32 count, U8* name_bt, U8* slot_bt) noexcept {
    Bool changed = false;
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Bt got = atom_bt(program, name_bt, slot_bt, program->stmt_a[pc]);
        if (stmt_has_flag(program->stmt_flags[pc], DemandDynamic)) got = Bt::Dynamic;
        U32 name = nix(program, program->stmt_dst[pc]);
        if (name < ncount(program) && static_cast<Bt>(name_bt[name]) == Bt::Static && got == Bt::Dynamic) {
            name_bt[name] = static_cast<U8>(Bt::Dynamic);
            changed = true;
        }
        program->stmt_bt[pc] = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
        (void)slot_bt;
    }
    return changed;
}

static Bool kernel_bin(Program* program, const U32* jobs, U32 count, U8* name_bt, const U8* slot_bt) noexcept {
    Bool changed = false;
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Bt got = join_bt(atom_bt(program, name_bt, slot_bt, program->stmt_a[pc]), atom_bt(program, name_bt, slot_bt, program->stmt_b[pc]));
        if (stmt_has_flag(program->stmt_flags[pc], DemandDynamic)) got = Bt::Dynamic;
        U32 name = nix(program, program->stmt_dst[pc]);
        if (name < ncount(program) && static_cast<Bt>(name_bt[name]) != got) {
            if (static_cast<Bt>(name_bt[name]) == Bt::Static || got == Bt::Dynamic) {
                name_bt[name] = static_cast<U8>(got);
                changed = true;
            }
        }
        U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
        if (program->stmt_bt[pc] != static_cast<U8>(BindTime::Dynamic) && program->stmt_bt[pc] != want) {
            program->stmt_bt[pc] = want;
            changed = true;
        }
    }
    return changed;
}

static Bool kernel_phi(Program* program, const U32* jobs, U32 count, U8* name_bt, const U8* slot_bt) noexcept {
    Bool changed = false;
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Bt got = Bt::Static;
        for (U32 a = 0; a < program->stmt_arg_count[pc]; ++a) {
            got = join_bt(got, atom_bt(program, name_bt, slot_bt, program->arg_atom[program->stmt_arg_begin[pc] + a]));
        }
        if (stmt_has_flag(program->stmt_flags[pc], DemandDynamic) || stmt_has_flag(program->stmt_flags[pc], FlagGeneralize)) got = Bt::Dynamic;
        U32 name = nix(program, program->stmt_dst[pc]);
        if (name < ncount(program) && static_cast<Bt>(name_bt[name]) != Bt::Dynamic && got == Bt::Dynamic) {
            name_bt[name] = static_cast<U8>(Bt::Dynamic);
            changed = true;
        } else if (name < ncount(program) && name_bt[name] != static_cast<U8>(got) && static_cast<Bt>(name_bt[name]) != Bt::Dynamic) {
            name_bt[name] = static_cast<U8>(got);
            changed = true;
        }
        U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
        if (program->stmt_bt[pc] != want) {
            program->stmt_bt[pc] = want;
            changed = true;
        }
    }
    return changed;
}

static U32 buf_of_atom(const Program* program, U32 atom) noexcept {
    if (atom >= program->atom_count || program->atom_op[atom] != static_cast<U8>(AtomOp::Buf)) return id_none();
    U32 buf = static_cast<U32>(program->atom_payload[atom]);
    return buf < program->buf_count ? buf : id_none();
}

static Bt buf_bt_of(const Program* program, U32 buf, const U8* live_bt) noexcept {
    if (buf >= program->buf_count) return Bt::Dynamic;
    if (program->buf_bt[buf] == static_cast<U8>(BindTime::Dynamic)) return Bt::Dynamic;
    if (live_bt != nullptr && live_bt[buf] == static_cast<U8>(Bt::Dynamic)) return Bt::Dynamic;
    return Bt::Static;
}

static Bool kernel_load(Program* program, const U32* jobs, U32 count, U8* name_bt, const U8* slot_bt, U8* live_buf) noexcept {
    Bool changed = false;
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Bt got = join_bt(atom_bt(program, name_bt, slot_bt, program->stmt_a[pc]), atom_bt(program, name_bt, slot_bt, program->stmt_b[pc]));
        U32 buf = buf_of_atom(program, program->stmt_a[pc]);
        if (buf != id_none()) got = join_bt(got, buf_bt_of(program, buf, live_buf));
        // Memory is dynamic unless both address and offset are static and the
        // loaded cell was written by a static store. Conservative: load is dynamic
        // when address or offset is dynamic; otherwise keep the join.
        if (stmt_has_flag(program->stmt_flags[pc], DemandDynamic)) got = Bt::Dynamic;
        if (got == Bt::Dynamic && buf != id_none() && program->buf_bt[buf] != static_cast<U8>(BindTime::Static) && live_buf[buf] != static_cast<U8>(Bt::Dynamic)) {
            live_buf[buf] = static_cast<U8>(Bt::Dynamic);
            changed = true;
        }
        U32 name = nix(program, program->stmt_dst[pc]);
        if (name < ncount(program) && static_cast<Bt>(name_bt[name]) != Bt::Dynamic && got == Bt::Dynamic) {
            name_bt[name] = static_cast<U8>(Bt::Dynamic);
            changed = true;
        } else if (name < ncount(program) && static_cast<Bt>(name_bt[name]) == Bt::Static && got == Bt::Static) {
        }
        program->stmt_bt[pc] = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
    }
    return changed;
}

static Bool kernel_store(Program* program, const U32* jobs, U32 count, U8* name_bt, U8* slot_bt) noexcept {
    Bool changed = false;
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        U32 slot = program->stmt_slot[pc];
        if (slot >= program->slot_count) continue;
        Bt got = atom_bt(program, name_bt, slot_bt, program->stmt_a[pc]);
        if (program->stmt_b[pc] < program->atom_count) got = join_bt(got, atom_bt(program, name_bt, slot_bt, program->stmt_b[pc]));
        if (program->slot_bt[slot] == static_cast<U8>(BindTime::Dynamic)) got = Bt::Dynamic;
        if (slot_bt[slot] != static_cast<U8>(got) && static_cast<Bt>(slot_bt[slot]) != Bt::Dynamic) {
            slot_bt[slot] = static_cast<U8>(got);
            changed = true;
        } else if (static_cast<Bt>(slot_bt[slot]) != Bt::Dynamic && got == Bt::Dynamic) {
            slot_bt[slot] = static_cast<U8>(Bt::Dynamic);
            changed = true;
        }
        U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
        if (program->stmt_bt[pc] != want) {
            program->stmt_bt[pc] = want;
            changed = true;
        }
    }
    return changed;
}

static Bool kernel_addr_store(Program* program, const U32* jobs, U32 count, U8* name_bt, const U8* slot_bt, U8* live_buf) noexcept {
    Bool changed = false;
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        U32 buf = buf_of_atom(program, program->stmt_a[pc]);
        if (buf == id_none()) {
            program->stmt_bt[pc] = static_cast<U8>(BindTime::Dynamic);
            continue;
        }
        Bt got = join_bt(buf_bt_of(program, buf, live_buf), join_bt(atom_bt(program, name_bt, slot_bt, program->stmt_b[pc]), atom_bt(program, name_bt, slot_bt, program->stmt_c[pc])));
        if (stmt_has_flag(program->stmt_flags[pc], DemandDynamic)) got = Bt::Dynamic;
        if (got == Bt::Dynamic && program->buf_bt[buf] != static_cast<U8>(BindTime::Static) && live_buf[buf] != static_cast<U8>(Bt::Dynamic)) {
            live_buf[buf] = static_cast<U8>(Bt::Dynamic);
            changed = true;
        }
        U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
        if (program->stmt_bt[pc] != want) {
            program->stmt_bt[pc] = want;
            changed = true;
        }
    }
    return changed;
}

static Bool kernel_buf_op(Program* program, const U32* jobs, U32 count, U8* name_bt, const U8* slot_bt, U8* live_buf, Bool sized) noexcept {
    Bool changed = false;
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        U32 buf = program->stmt_c[pc];
        Bt got = buf_bt_of(program, buf, live_buf);
        if (sized) got = join_bt(got, atom_bt(program, name_bt, slot_bt, program->stmt_a[pc]));
        if (stmt_has_flag(program->stmt_flags[pc], DemandDynamic)) got = Bt::Dynamic;
        if (got == Bt::Dynamic && buf < program->buf_count && program->buf_bt[buf] != static_cast<U8>(BindTime::Static) && live_buf[buf] != static_cast<U8>(Bt::Dynamic)) {
            live_buf[buf] = static_cast<U8>(Bt::Dynamic);
            changed = true;
        }
        U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
        if (program->stmt_bt[pc] != want) {
            program->stmt_bt[pc] = want;
            changed = true;
        }
    }
    return changed;
}

static Bool kernel_call(Program* program, const U32* jobs, U32 count, U8* name_bt, const U8* slot_bt, const U8* routine_bt) noexcept {
    Bool changed = false;
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Bt got = Bt::Static;
        U32 routine = program->stmt_c[pc];
        if (routine < program->routine_count) got = static_cast<Bt>(routine_bt[routine]);
        for (U32 a = 0; a < program->stmt_arg_count[pc]; ++a) {
            got = join_bt(got, atom_bt(program, name_bt, slot_bt, program->arg_atom[program->stmt_arg_begin[pc] + a]));
        }
        if (stmt_has_flag(program->stmt_flags[pc], DemandDynamic)) got = Bt::Dynamic;
        U32 name = nix(program, program->stmt_dst[pc]);
        if (name < ncount(program) && static_cast<Bt>(name_bt[name]) != Bt::Dynamic && got == Bt::Dynamic) {
            name_bt[name] = static_cast<U8>(Bt::Dynamic);
            changed = true;
        } else if (name < ncount(program) && static_cast<Bt>(name_bt[name]) != Bt::Dynamic && name_bt[name] != static_cast<U8>(got)) {
            name_bt[name] = static_cast<U8>(got);
            changed = true;
        }
        U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
        if (program->stmt_bt[pc] != want) {
            program->stmt_bt[pc] = want;
            changed = true;
        }
    }
    return changed;
}

static Bool kernel_ctrl(Program* program, const U32* jobs, U32 count, U8* name_bt, const U8* slot_bt, U8* dyn_ctrl) noexcept {
    Bool changed = false;
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        if (atom_bt(program, name_bt, slot_bt, program->stmt_a[pc]) == Bt::Dynamic && dyn_ctrl[pc] == 0) {
            dyn_ctrl[pc] = 1;
            changed = true;
        }
        program->stmt_bt[pc] = dyn_ctrl[pc] ? static_cast<U8>(BindTime::Dynamic) : static_cast<U8>(BindTime::Static);
    }
    return changed;
}

static Status check_static_demands(Program* program, const U8* name_bt, const U8* slot_bt, const U8* reachable, ParseError* error) noexcept {
    for (U32 i = 0; i < program->param_count; ++i) {
        if (program->param_bt[i] != static_cast<U8>(BindTime::Static)) continue;
        U32 name = nix(program, program->param_name[i]);
        if (name < ncount(program) && name_bt[name] != static_cast<U8>(Bt::Static)) {
            bta_error(error, "static annotation expects a constant");
            return Status::Parse;
        }
    }
    for (U32 i = 0; i < program->slot_count; ++i) {
        if (program->slot_bt[i] != static_cast<U8>(BindTime::Static)) continue;
        if (slot_bt[i] != static_cast<U8>(Bt::Static)) {
            bta_error(error, "static annotation expects a constant");
            return Status::Parse;
        }
    }
    for (U32 i = 0; i < program->stmt_count; ++i) {
        if (!stmt_has_flag(program->stmt_flags[i], DemandStatic)) continue;
        if (program->stmt_bt[i] != static_cast<U8>(BindTime::Static)) {
            bta_error(error, "static annotation expects a constant");
            return Status::Parse;
        }
    }
    for (U32 b = 0; b < program->buf_count; ++b) {
        if (program->buf_bt[b] != static_cast<U8>(BindTime::Static)) continue;
        for (U32 i = 0; i < program->stmt_count; ++i) {
            U8 op = program->stmt_op[i];
            Bool uses = false;
            if ((op == static_cast<U8>(StmtOp::BufAlloc) || op == static_cast<U8>(StmtOp::BufFree) || op == static_cast<U8>(StmtOp::BufRealloc)) && program->stmt_c[i] == b) uses = true;
            if ((op == static_cast<U8>(StmtOp::Load) || op == static_cast<U8>(StmtOp::AddrStore)) && buf_of_atom(program, program->stmt_a[i]) == b) uses = true;
            if (reachable != nullptr && !reachable[i]) continue;
            if (uses && program->stmt_bt[i] == static_cast<U8>(BindTime::Dynamic)) {
                bta_error(error, "static annotation expects a constant");
                return Status::Parse;
            }
        }
    }
    (void)name_bt;
    return Status::Ok;
}

static Status lift_dynamic_joins(Program* program, U32 entry, U8* name_bt, U8* stmt_div) noexcept {
    U8* dyn = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    U32* stack = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
    U32* phi_jobs = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
    if (dyn == nullptr || stack == nullptr || phi_jobs == nullptr) return Status::Full;
    mem_set(dyn, 0, program->stmt_count);
    U32 phi_n = 0;
    U32 sp = 0;
    if (entry != id_none()) stack[sp++] = entry;
    U8* seen = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    if (seen == nullptr) return Status::Full;
    mem_set(seen, 0, program->stmt_count);
    while (sp != 0) {
        U32 pc = stack[--sp];
        if (pc == id_none() || pc >= program->stmt_count || seen[pc]) continue;
        seen[pc] = 1;
        U8 op = program->stmt_op[pc];
        if (op == static_cast<U8>(StmtOp::Phi)) phi_jobs[phi_n++] = pc;
        Bool here = dyn[pc] || ((op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) && stmt_div[pc] == static_cast<U8>(BindTime::Dynamic));
        if (here) dyn[pc] = 1;
        if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
            if (here) {
                if (program->stmt_b[pc] < program->stmt_count) dyn[program->stmt_b[pc]] = 1;
                if (program->stmt_c[pc] < program->stmt_count) dyn[program->stmt_c[pc]] = 1;
            }
            stack[sp++] = program->stmt_b[pc];
            stack[sp++] = program->stmt_c[pc];
        } else if (op == static_cast<U8>(StmtOp::Jmp)) {
            if (here && program->stmt_b[pc] < program->stmt_count) dyn[program->stmt_b[pc]] = 1;
            stack[sp++] = program->stmt_b[pc];
        } else if (program->stmt_next[pc] != id_none()) {
            if (here) dyn[program->stmt_next[pc]] = 1;
            stack[sp++] = program->stmt_next[pc];
        }
    }
    for (U32 pass = 0; pass < program->stmt_count + 2u; ++pass) {
        Bool changed = false;
        mem_set(seen, 0, program->stmt_count);
        sp = 0;
        if (entry != id_none()) stack[sp++] = entry;
        while (sp != 0) {
            U32 pc = stack[--sp];
            if (pc == id_none() || pc >= program->stmt_count || seen[pc]) continue;
            seen[pc] = 1;
            U8 op = program->stmt_op[pc];
            Bool here = dyn[pc] != 0;
            if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
                if (here || stmt_div[pc] == static_cast<U8>(BindTime::Dynamic)) {
                    if (program->stmt_b[pc] < program->stmt_count && !dyn[program->stmt_b[pc]]) {
                        dyn[program->stmt_b[pc]] = 1;
                        changed = true;
                    }
                    if (program->stmt_c[pc] < program->stmt_count && !dyn[program->stmt_c[pc]]) {
                        dyn[program->stmt_c[pc]] = 1;
                        changed = true;
                    }
                }
                stack[sp++] = program->stmt_b[pc];
                stack[sp++] = program->stmt_c[pc];
            } else if (op == static_cast<U8>(StmtOp::Jmp)) {
                if (here && program->stmt_b[pc] < program->stmt_count && !dyn[program->stmt_b[pc]]) {
                    dyn[program->stmt_b[pc]] = 1;
                    changed = true;
                }
                stack[sp++] = program->stmt_b[pc];
            } else if (program->stmt_next[pc] != id_none()) {
                if (here && !dyn[program->stmt_next[pc]]) {
                    dyn[program->stmt_next[pc]] = 1;
                    changed = true;
                }
                stack[sp++] = program->stmt_next[pc];
            }
        }
        if (!changed) break;
    }
    for (U32 i = 0; i < phi_n; ++i) {
        U32 pc = phi_jobs[i];
        if (!dyn[pc]) continue;
        stmt_div[pc] = static_cast<U8>(BindTime::Dynamic);
        U32 name = nix(program, program->stmt_dst[pc]);
        if (name < ncount(program)) name_bt[name] = static_cast<U8>(Bt::Dynamic);
    }
    return Status::Ok;
}

static Status analyze_unit(Program* program, U32 entry, U32 param_begin, U32 param_count, const U8* param_eff, U8* name_bt, U8* slot_bt, U8* routine_bt, U32 routine, U8* live_buf, ParseError* error) noexcept {
    for (U32 n = 0; n < ncount(program); ++n) name_bt[n] = static_cast<U8>(Bt::Static);
    for (U32 i = 0; i < program->stmt_count; ++i) {
        if (program->stmt_op[i] != static_cast<U8>(StmtOp::Phi) || !stmt_has_flag(program->stmt_flags[i], FlagGeneralize)) continue;
        U32 name = nix(program, program->stmt_dst[i]);
        if (name < ncount(program)) name_bt[name] = static_cast<U8>(Bt::Dynamic);
    }
    for (U32 i = 0; i < param_count; ++i) {
        U32 at = param_begin + i;
        U32 name = nix(program, program->param_name[at]);
        if (name >= ncount(program)) continue;
        if (param_eff[at] == static_cast<U8>(BindTime::Static)) name_bt[name] = static_cast<U8>(Bt::Static);
        else name_bt[name] = static_cast<U8>(Bt::Dynamic);
    }
    BtaJobs jobs{};
    for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
        jobs.ids[k] = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
        if (jobs.ids[k] == nullptr) return Status::Full;
    }
    Status collected = collect_unit(program, entry, &jobs);
    if (collected != Status::Ok) return collected;
    U8* unit_reach = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    if (unit_reach == nullptr) return Status::Full;
    mem_set(unit_reach, 0, program->stmt_count);
    for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
        for (U32 j = 0; j < jobs.count[k]; ++j) unit_reach[jobs.ids[k][j]] = 1;
    }
    U8* dyn_ctrl = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    if (dyn_ctrl == nullptr) return Status::Full;
    mem_set(dyn_ctrl, 0, program->stmt_count);
    U8* demand = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    if (demand == nullptr) return Status::Full;
    for (U32 i = 0; i < program->stmt_count; ++i) demand[i] = stmt_has_flag(program->stmt_flags[i], DemandDynamic) ? static_cast<U8>(BindTime::Dynamic) : (stmt_has_flag(program->stmt_flags[i], DemandStatic) ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Infer));

    for (U32 iter = 0; iter < program->stmt_count + ncount(program) + 4u; ++iter) {
        Bool changed = false;
        if (jobs.count[static_cast<U32>(StmtOp::Let)]) changed = kernel_const_let(program, jobs.ids[static_cast<U32>(StmtOp::Let)], jobs.count[static_cast<U32>(StmtOp::Let)], name_bt, slot_bt) || changed;
        for (U32 op = 0; op < static_cast<U32>(StmtOp::Count); ++op) {
            if (!stmt_is_bin(static_cast<U8>(op)) && !stmt_is_unary(static_cast<U8>(op)) && !stmt_is_cast(static_cast<U8>(op)) && !stmt_is_sizeof(static_cast<U8>(op)) && !stmt_is_comma(static_cast<U8>(op)) && op != static_cast<U32>(StmtOp::Select)) continue;
            if (jobs.count[op] == 0) continue;
            for (U32 i = 0; i < jobs.count[op]; ++i) {
                U32 pc = jobs.ids[op][i];
                Bt got = program->stmt_a[pc] == id_none() ? Bt::Static : atom_bt(program, name_bt, slot_bt, program->stmt_a[pc]);
                if (stmt_is_bin(static_cast<U8>(op)) || stmt_is_comma(static_cast<U8>(op)) || op == static_cast<U32>(StmtOp::Select)) got = join_bt(got, atom_bt(program, name_bt, slot_bt, program->stmt_b[pc]));
                if (op == static_cast<U32>(StmtOp::Select)) got = join_bt(got, atom_bt(program, name_bt, slot_bt, program->stmt_c[pc]));
                if (stmt_is_sizeof(static_cast<U8>(op))) got = Bt::Static;
                if (stmt_has_flag(program->stmt_flags[pc], DemandDynamic)) got = Bt::Dynamic;
                U32 name = nix(program, program->stmt_dst[pc]);
                if (name < ncount(program) && name_bt[name] != static_cast<U8>(got)) {
                    name_bt[name] = static_cast<U8>(got);
                    changed = true;
                }
                U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
                if (program->stmt_bt[pc] != want) {
                    program->stmt_bt[pc] = want;
                    changed = true;
                }
            }
        }
        if (jobs.count[static_cast<U32>(StmtOp::Phi)]) changed = kernel_phi(program, jobs.ids[static_cast<U32>(StmtOp::Phi)], jobs.count[static_cast<U32>(StmtOp::Phi)], name_bt, slot_bt) || changed;
        if (jobs.count[static_cast<U32>(StmtOp::Load)]) changed = kernel_load(program, jobs.ids[static_cast<U32>(StmtOp::Load)], jobs.count[static_cast<U32>(StmtOp::Load)], name_bt, slot_bt, live_buf) || changed;
        if (jobs.count[static_cast<U32>(StmtOp::Store)]) changed = kernel_store(program, jobs.ids[static_cast<U32>(StmtOp::Store)], jobs.count[static_cast<U32>(StmtOp::Store)], name_bt, slot_bt) || changed;
        if (jobs.count[static_cast<U32>(StmtOp::AddrStore)]) changed = kernel_addr_store(program, jobs.ids[static_cast<U32>(StmtOp::AddrStore)], jobs.count[static_cast<U32>(StmtOp::AddrStore)], name_bt, slot_bt, live_buf) || changed;
        if (jobs.count[static_cast<U32>(StmtOp::BufAlloc)]) changed = kernel_buf_op(program, jobs.ids[static_cast<U32>(StmtOp::BufAlloc)], jobs.count[static_cast<U32>(StmtOp::BufAlloc)], name_bt, slot_bt, live_buf, true) || changed;
        if (jobs.count[static_cast<U32>(StmtOp::BufRealloc)]) changed = kernel_buf_op(program, jobs.ids[static_cast<U32>(StmtOp::BufRealloc)], jobs.count[static_cast<U32>(StmtOp::BufRealloc)], name_bt, slot_bt, live_buf, true) || changed;
        if (jobs.count[static_cast<U32>(StmtOp::BufFree)]) changed = kernel_buf_op(program, jobs.ids[static_cast<U32>(StmtOp::BufFree)], jobs.count[static_cast<U32>(StmtOp::BufFree)], name_bt, slot_bt, live_buf, false) || changed;
        if (jobs.count[static_cast<U32>(StmtOp::Call)]) changed = kernel_call(program, jobs.ids[static_cast<U32>(StmtOp::Call)], jobs.count[static_cast<U32>(StmtOp::Call)], name_bt, slot_bt, routine_bt) || changed;
        if (jobs.count[static_cast<U32>(StmtOp::If)]) changed = kernel_ctrl(program, jobs.ids[static_cast<U32>(StmtOp::If)], jobs.count[static_cast<U32>(StmtOp::If)], name_bt, slot_bt, dyn_ctrl) || changed;
        if (jobs.count[static_cast<U32>(StmtOp::Br)]) changed = kernel_ctrl(program, jobs.ids[static_cast<U32>(StmtOp::Br)], jobs.count[static_cast<U32>(StmtOp::Br)], name_bt, slot_bt, dyn_ctrl) || changed;
        if (jobs.count[static_cast<U32>(StmtOp::Alloc)]) {
            for (U32 i = 0; i < jobs.count[static_cast<U32>(StmtOp::Alloc)]; ++i) {
                U32 pc = jobs.ids[static_cast<U32>(StmtOp::Alloc)][i];
                U32 name = nix(program, program->stmt_dst[pc]);
                if (name < ncount(program) && name_bt[name] != static_cast<U8>(Bt::Static)) {
                    name_bt[name] = static_cast<U8>(Bt::Static);
                    changed = true;
                }
                program->stmt_bt[pc] = static_cast<U8>(BindTime::Static);
            }
        }
        if (jobs.count[static_cast<U32>(StmtOp::Label)]) {
            for (U32 i = 0; i < jobs.count[static_cast<U32>(StmtOp::Label)]; ++i) program->stmt_bt[jobs.ids[static_cast<U32>(StmtOp::Label)][i]] = static_cast<U8>(BindTime::Static);
        }
        if (jobs.count[static_cast<U32>(StmtOp::Jmp)]) {
            for (U32 i = 0; i < jobs.count[static_cast<U32>(StmtOp::Jmp)]; ++i) program->stmt_bt[jobs.ids[static_cast<U32>(StmtOp::Jmp)][i]] = static_cast<U8>(BindTime::Static);
        }
        if (jobs.count[static_cast<U32>(StmtOp::Frame)]) {
            for (U32 i = 0; i < jobs.count[static_cast<U32>(StmtOp::Frame)]; ++i) program->stmt_bt[jobs.ids[static_cast<U32>(StmtOp::Frame)][i]] = static_cast<U8>(BindTime::Static);
        }
        if (jobs.count[static_cast<U32>(StmtOp::Halt)]) {
            for (U32 i = 0; i < jobs.count[static_cast<U32>(StmtOp::Halt)]; ++i) {
                U32 pc = jobs.ids[static_cast<U32>(StmtOp::Halt)][i];
                program->stmt_bt[pc] = atom_bt(program, name_bt, slot_bt, program->stmt_a[pc]) == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
            }
        }
        if (jobs.count[static_cast<U32>(StmtOp::Return)]) {
            for (U32 i = 0; i < jobs.count[static_cast<U32>(StmtOp::Return)]; ++i) {
                U32 pc = jobs.ids[static_cast<U32>(StmtOp::Return)][i];
                program->stmt_bt[pc] = atom_bt(program, name_bt, slot_bt, program->stmt_a[pc]) == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
            }
        }
        if (jobs.count[static_cast<U32>(StmtOp::Tail)]) {
            for (U32 i = 0; i < jobs.count[static_cast<U32>(StmtOp::Tail)]; ++i) {
                U32 pc = jobs.ids[static_cast<U32>(StmtOp::Tail)][i];
                Bt got = Bt::Static;
                for (U32 a = 0; a < program->stmt_arg_count[pc]; ++a) got = join_bt(got, atom_bt(program, name_bt, slot_bt, program->arg_atom[program->stmt_arg_begin[pc] + a]));
                program->stmt_bt[pc] = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
            }
        }
        if (jobs.count[static_cast<U32>(StmtOp::TailFrame)]) {
            for (U32 i = 0; i < jobs.count[static_cast<U32>(StmtOp::TailFrame)]; ++i) {
                U32 pc = jobs.ids[static_cast<U32>(StmtOp::TailFrame)][i];
                Bt got = atom_bt(program, name_bt, slot_bt, program->stmt_a[pc]);
                for (U32 a = 0; a < program->stmt_arg_count[pc]; ++a) got = join_bt(got, atom_bt(program, name_bt, slot_bt, program->arg_atom[program->stmt_arg_begin[pc] + a]));
                program->stmt_bt[pc] = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
            }
        }
        if (!changed) break;
    }

    for (U32 i = 0; i < program->stmt_count; ++i) {
        if (demand[i] != static_cast<U8>(BindTime::Static)) continue;
        U32 name = nix(program, program->stmt_dst[i]);
        if (name < ncount(program) && name_bt[name] != static_cast<U8>(Bt::Static)) {
            bta_error(error, "static annotation expects a constant");
            return Status::Parse;
        }
    }
    if (routine < program->routine_count) {
        Bt result = Bt::Static;
        for (U32 i = 0; i < jobs.count[static_cast<U32>(StmtOp::Return)]; ++i) {
            U32 pc = jobs.ids[static_cast<U32>(StmtOp::Return)][i];
            result = join_bt(result, atom_bt(program, name_bt, slot_bt, program->stmt_a[pc]));
        }
        if (routine_bt[routine] != static_cast<U8>(result)) routine_bt[routine] = static_cast<U8>(result);
    }
    Status lifted = lift_dynamic_joins(program, entry, name_bt, program->stmt_bt);
    if (lifted != Status::Ok) return lifted;
    return check_static_demands(program, name_bt, slot_bt, unit_reach, error);
}

static Status join_call_jobs(Program* program, const U32* jobs, U32 count, U8* name_bt, const U8* slot_bt, U8* param_eff, ParseError* error) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        if (program->stmt_c[pc] >= program->routine_count) continue;
        U32 callee = program->stmt_c[pc];
        for (U32 a = 0; a < program->stmt_arg_count[pc] && a < program->routine_param_count[callee]; ++a) {
            Bt arg = atom_bt(program, name_bt, slot_bt, program->arg_atom[program->stmt_arg_begin[pc] + a]);
            U32 at = program->routine_param_begin[callee] + a;
            if (program->param_bt[at] == static_cast<U8>(BindTime::Dynamic)) continue;
            if (arg == Bt::Dynamic && program->param_bt[at] == static_cast<U8>(BindTime::Static)) {
                bta_error(error, "static annotation expects a constant");
                return Status::Parse;
            }
            if (arg == Bt::Dynamic) param_eff[at] = static_cast<U8>(BindTime::Dynamic);
        }
    }
    return Status::Ok;
}

static Status join_tail_jobs(Program* program, const U32* jobs, U32 count, U8* name_bt, const U8* slot_bt, U8* param_eff, ParseError* error) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        if (program->stmt_c[pc] >= program->sprite_count) continue;
        U32 callee = program->stmt_c[pc];
        for (U32 a = 0; a < program->stmt_arg_count[pc] && a < program->sprite_param_count[callee]; ++a) {
            Bt arg = atom_bt(program, name_bt, slot_bt, program->arg_atom[program->stmt_arg_begin[pc] + a]);
            U32 at = program->sprite_param_begin[callee] + a;
            if (program->param_bt[at] == static_cast<U8>(BindTime::Dynamic)) continue;
            if (arg == Bt::Dynamic && program->param_bt[at] == static_cast<U8>(BindTime::Static)) {
                bta_error(error, "static annotation expects a constant");
                return Status::Parse;
            }
            if (arg == Bt::Dynamic) param_eff[at] = static_cast<U8>(BindTime::Dynamic);
        }
    }
    return Status::Ok;
}

static Status join_unit_calls(Program* program, U32 entry, U8* name_bt, const U8* slot_bt, U8* param_eff, ParseError* error) noexcept {
    BtaJobs jobs{};
    for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
        jobs.ids[k] = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
        if (jobs.ids[k] == nullptr) return Status::Full;
    }
    Status collected = collect_unit(program, entry, &jobs);
    if (collected != Status::Ok) return collected;
    Status calls = join_call_jobs(program, jobs.ids[static_cast<U32>(StmtOp::Call)], jobs.count[static_cast<U32>(StmtOp::Call)], name_bt, slot_bt, param_eff, error);
    if (calls != Status::Ok) return calls;
    return join_tail_jobs(program, jobs.ids[static_cast<U32>(StmtOp::Tail)], jobs.count[static_cast<U32>(StmtOp::Tail)], name_bt, slot_bt, param_eff, error);
}

static Status enqueue_unit(U32* work, U32* work_n, U32 cap, U8* seen, U32 id) noexcept {
    if (id >= cap || seen[id]) return Status::Ok;
    seen[id] = 1;
    work[(*work_n)++] = id;
    return Status::Ok;
}

static Bool atom_is_static_bound(const Program* program, const U8* name_bt, U32 atom) noexcept {
    if (atom >= program->atom_count) return false;
    U8 op = program->atom_op[atom];
    if (op == static_cast<U8>(AtomOp::Int) || op == static_cast<U8>(AtomOp::Bool)) return true;
    if (op != static_cast<U8>(AtomOp::Local) || name_bt == nullptr) return false;
    U32 name = nix(program, program->atom_name[atom]);
    if (name >= ncount(program) || name_bt[name] != static_cast<U8>(Bt::Static)) return false;
    for (U32 i = 0; i < program->stmt_count; ++i) {
        if (nix(program, program->stmt_dst[i]) != name) continue;
        U8 sop = program->stmt_op[i];
        if (sop == static_cast<U8>(StmtOp::Phi) || sop == static_cast<U8>(StmtOp::Add) || sop == static_cast<U8>(StmtOp::Sub) || sop == static_cast<U8>(StmtOp::Mul) || sop == static_cast<U8>(StmtOp::Shl)) return false;
    }
    return true;
}

static Bool atom_is_name(const Program* program, U32 atom, U32 name) noexcept {
    return atom < program->atom_count && program->atom_op[atom] == static_cast<U8>(AtomOp::Local) && nix(program, program->atom_name[atom]) == name;
}

static Bool cfg_reaches(const Program* program, U32 start, U32 header, U32 sprite, Bool* loops, Bool* exits) noexcept {
    U8* seen = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    U32* stack = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
    if (seen == nullptr || stack == nullptr) return false;
    mem_set(seen, 0, program->stmt_count);
    U32 sp = 0;
    if (start < program->stmt_count) stack[sp++] = start;
    *loops = false;
    *exits = false;
    while (sp != 0) {
        U32 pc = stack[--sp];
        if (pc >= program->stmt_count || seen[pc]) continue;
        seen[pc] = 1;
        if (pc == header) {
            *loops = true;
            continue;
        }
        U8 op = program->stmt_op[pc];
        if (op == static_cast<U8>(StmtOp::Halt) || op == static_cast<U8>(StmtOp::Return)) {
            *exits = true;
            continue;
        }
        if (op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame)) {
            if (op == static_cast<U8>(StmtOp::Tail) && program->stmt_c[pc] == sprite) *loops = true;
            else *exits = true;
            continue;
        }
        if (op == static_cast<U8>(StmtOp::Jmp) && program->stmt_b[pc] < program->stmt_count) stack[sp++] = program->stmt_b[pc];
        else if (op == static_cast<U8>(StmtOp::Br) || op == static_cast<U8>(StmtOp::If)) {
            if (program->stmt_b[pc] < program->stmt_count) stack[sp++] = program->stmt_b[pc];
            if (program->stmt_c[pc] < program->stmt_count) stack[sp++] = program->stmt_c[pc];
        } else if (program->stmt_next[pc] != id_none()) stack[sp++] = program->stmt_next[pc];
    }
    return true;
}

static Bool branch_controls_loop_exit(const Program* program, U32 branch, U32 header, U32 sprite) noexcept {
    Bool then_loops = false;
    Bool then_exits = false;
    Bool else_loops = false;
    Bool else_exits = false;
    if (!cfg_reaches(program, program->stmt_b[branch], header, sprite, &then_loops, &then_exits)) return false;
    if (!cfg_reaches(program, program->stmt_c[branch], header, sprite, &else_loops, &else_exits)) return false;
    Bool then_pure = then_exits && !then_loops;
    Bool else_pure = else_exits && !else_loops;
    return (then_pure && else_loops) || (else_pure && then_loops);
}

static U32 phi_loop_header(const Program* program, U32 phi_pc) noexcept {
    for (U32 pc = 0; pc < program->stmt_count; ++pc) {
        if (program->stmt_op[pc] != static_cast<U8>(StmtOp::Label)) continue;
        U32 at = program->stmt_next[pc];
        while (at < program->stmt_count && program->stmt_op[at] == static_cast<U8>(StmtOp::Phi)) {
            if (at == phi_pc) return pc;
            at = program->stmt_next[at];
        }
    }
    return phi_pc;
}

static U32 sprite_of_header(const Program* program, U32 header) noexcept {
    for (U32 s = 0; s < program->sprite_count; ++s) {
        Bool loops = false;
        Bool exits = false;
        if (cfg_reaches(program, program->sprite_entry[s], header, s, &loops, &exits) && (loops || program->sprite_entry[s] == header)) return s;
    }
    return id_none();
}

static Bool name_controls_exit(const Program* program, U32 name, U32 header, U32 sprite) noexcept {
    U8* seen = static_cast<U8*>(arena_alloc(program->arena, ncount(program) + 1u, 1));
    U32* stack = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (ncount(program) + 1u), 4));
    if (seen == nullptr || stack == nullptr || name >= ncount(program)) return false;
    mem_set(seen, 0, ncount(program));
    U32 sp = 0;
    stack[sp++] = name;
    seen[name] = 1;
    while (sp != 0) {
        U32 cur = stack[--sp];
        for (U32 i = 0; i < program->stmt_count; ++i) {
            U8 op = program->stmt_op[i];
            if ((op == static_cast<U8>(StmtOp::Br) || op == static_cast<U8>(StmtOp::If)) && atom_is_name(program, program->stmt_a[i], cur) && branch_controls_loop_exit(program, i, header, sprite)) return true;
            if (op != static_cast<U8>(StmtOp::Let) || !atom_is_name(program, program->stmt_a[i], cur)) continue;
            U32 dst = nix(program, program->stmt_dst[i]);
            if (dst < ncount(program) && !seen[dst]) {
                seen[dst] = 1;
                stack[sp++] = dst;
            }
        }
    }
    return false;
}

static Bool phi_controls_exit(const Program* program, U32 phi_pc, const U8* name_bt) noexcept {
    U32 dst = nix(program, program->stmt_dst[phi_pc]);
    U32 header = phi_loop_header(program, phi_pc);
    U32 sprite = sprite_of_header(program, header);
    for (U32 c = 0; c < program->stmt_count; ++c) {
        U8 cop = program->stmt_op[c];
        if (cop != static_cast<U8>(StmtOp::Eq) && cop != static_cast<U8>(StmtOp::Ne) && cop != static_cast<U8>(StmtOp::Lt) && cop != static_cast<U8>(StmtOp::Gt) && cop != static_cast<U8>(StmtOp::Le) && cop != static_cast<U8>(StmtOp::Ge)) continue;
        Bool left_phi = atom_is_name(program, program->stmt_a[c], dst);
        Bool right_phi = atom_is_name(program, program->stmt_b[c], dst);
        if (!((left_phi && atom_is_static_bound(program, name_bt, program->stmt_b[c])) || (right_phi && atom_is_static_bound(program, name_bt, program->stmt_a[c])))) continue;
        if (name_controls_exit(program, nix(program, program->stmt_dst[c]), header, sprite)) return true;
    }
    return false;
}

static Bool phi_same_preds(const Program* program, U32 a, U32 b) noexcept {
    if (program->stmt_arg_count[a] == 0 || program->stmt_arg_count[a] != program->stmt_arg_count[b]) return false;
    for (U32 i = 0; i < program->stmt_arg_count[a]; ++i) {
        U32 pred = program->arg_pred[program->stmt_arg_begin[a] + i];
        Bool found = false;
        for (U32 j = 0; j < program->stmt_arg_count[b]; ++j) {
            if (program->arg_pred[program->stmt_arg_begin[b] + j] == pred) found = true;
        }
        if (!found) return false;
    }
    return true;
}

static Status mark_finite_and_dead(Program* program, const U8* reachable, U8* name_bt, U8* stmt_div) noexcept {
    U8* live_name = static_cast<U8*>(arena_alloc(program->arena, ncount(program) + 1u, 1));
    U32* phi_jobs = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
    U32* grow_jobs = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
    U32* cmp_jobs = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
    U8* phi_grows = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    U8* phi_bounded = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    if (live_name == nullptr || phi_jobs == nullptr || grow_jobs == nullptr || cmp_jobs == nullptr || phi_grows == nullptr || phi_bounded == nullptr) return Status::Full;
    mem_set(live_name, 0, ncount(program));
    U32 phi_n = 0;
    U32 grow_n = 0;
    U32 cmp_n = 0;
    for (U32 i = 0; i < program->stmt_count; ++i) {
        if (!reachable[i]) continue;
        U8 op = program->stmt_op[i];
        if (op == static_cast<U8>(StmtOp::Phi)) phi_jobs[phi_n++] = i;
        if (op == static_cast<U8>(StmtOp::Add) || op == static_cast<U8>(StmtOp::Sub)) grow_jobs[grow_n++] = i;
        if (op == static_cast<U8>(StmtOp::Eq) || op == static_cast<U8>(StmtOp::Ne) || op == static_cast<U8>(StmtOp::Lt) || op == static_cast<U8>(StmtOp::Gt) || op == static_cast<U8>(StmtOp::Le) || op == static_cast<U8>(StmtOp::Ge)) cmp_jobs[cmp_n++] = i;
        if (nix(program, program->stmt_dst[i]) != id_none() && op != static_cast<U8>(StmtOp::Store) && op != static_cast<U8>(StmtOp::Label)) live_name[nix(program, program->stmt_dst[i])] = 1;
        if (program->stmt_a[i] < program->atom_count && program->atom_op[program->stmt_a[i]] == static_cast<U8>(AtomOp::Local)) {
            U32 name = nix(program, program->atom_name[program->stmt_a[i]]);
            if (name < ncount(program)) live_name[name] = 1;
        }
        if (program->stmt_b[i] < program->atom_count && program->atom_op[program->stmt_b[i]] == static_cast<U8>(AtomOp::Local)) {
            U32 name = nix(program, program->atom_name[program->stmt_b[i]]);
            if (name < ncount(program)) live_name[name] = 1;
        }
        for (U32 a = 0; a < program->stmt_arg_count[i]; ++a) {
            U32 atom = program->arg_atom[program->stmt_arg_begin[i] + a];
            if (atom < program->atom_count && program->atom_op[atom] == static_cast<U8>(AtomOp::Local)) {
                U32 name = nix(program, program->atom_name[atom]);
                if (name < ncount(program)) live_name[name] = 1;
            }
        }
    }
    for (U32 i = 0; i < program->param_count; ++i) {
        U32 name = nix(program, program->param_name[i]);
        if (name < ncount(program)) live_name[name] = 1;
    }
    for (U32 n = 0; n < ncount(program); ++n) {
        if (!live_name[n]) name_bt[n] = static_cast<U8>(Bt::Dynamic);
    }
    for (U32 p = 0; p < phi_n; ++p) {
        U32 pc = phi_jobs[p];
        U32 dst = nix(program, program->stmt_dst[pc]);
        Bool grows = false;
        Bool bounded = false;
        for (U32 g = 0; g < grow_n; ++g) {
            U32 d = grow_jobs[g];
            if (atom_is_name(program, program->stmt_a[d], dst) || atom_is_name(program, program->stmt_b[d], dst)) grows = true;
        }
        for (U32 c = 0; c < cmp_n; ++c) {
            U32 d = cmp_jobs[c];
            Bool left_phi = atom_is_name(program, program->stmt_a[d], dst);
            Bool right_phi = atom_is_name(program, program->stmt_b[d], dst);
            if (((left_phi && atom_is_static_bound(program, name_bt, program->stmt_b[d])) || (right_phi && atom_is_static_bound(program, name_bt, program->stmt_a[d]))) && phi_controls_exit(program, pc, name_bt)) bounded = true;
        }
        phi_grows[p] = grows ? 1 : 0;
        phi_bounded[p] = bounded ? 1 : 0;
    }
    for (U32 p = 0; p < phi_n; ++p) {
        if (!phi_grows[p] || phi_bounded[p]) continue;
        U32 pc = phi_jobs[p];
        Bool finite_loop = false;
        for (U32 q = 0; q < phi_n; ++q) {
            if (p == q || !phi_bounded[q]) continue;
            if (phi_same_preds(program, pc, phi_jobs[q]) && phi_controls_exit(program, phi_jobs[q], name_bt)) finite_loop = true;
        }
        if (finite_loop) continue;
        U32 dst = nix(program, program->stmt_dst[pc]);
        stmt_div[pc] = static_cast<U8>(BindTime::Dynamic);
        program->stmt_flags[pc] |= FlagGeneralize | FlagDynamic;
        if (dst < ncount(program)) name_bt[dst] = static_cast<U8>(Bt::Dynamic);
    }
    return Status::Ok;
}

static Bool name_in_atom(const Program* program, U32 atom, const U8* dep) noexcept {
    if (atom >= program->atom_count || program->atom_op[atom] != static_cast<U8>(AtomOp::Local)) return false;
    U32 name = nix(program, program->atom_name[atom]);
    return name < ncount(program) && dep[name] != 0;
}

static Status mark_growing_params(Program* program, const U8* reach_sprite, U8* param_div, U8* name_bt, U8* stmt_div) noexcept {
    U8* dep = static_cast<U8*>(arena_alloc(program->arena, ncount(program) + 1u, 1));
    if (dep == nullptr) return Status::Full;
    for (U32 s = 0; s < program->sprite_count; ++s) {
        if (reach_sprite != nullptr && !reach_sprite[s]) continue;
        BtaJobs jobs{};
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            jobs.ids[k] = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
            if (jobs.ids[k] == nullptr) return Status::Full;
        }
        if (collect_unit(program, program->sprite_entry[s], &jobs) != Status::Ok) return Status::Full;
        for (U32 p = 1; p < program->sprite_param_count[s]; ++p) {
            U32 at = program->sprite_param_begin[s] + p;
            if (param_div[at] != static_cast<U8>(BindTime::Static)) continue;
            U32 pname = nix(program, program->param_name[at]);
            if (pname >= ncount(program)) continue;
            mem_set(dep, 0, ncount(program));
            dep[pname] = 1;
            for (U32 iter = 0; iter < ncount(program) + 1u; ++iter) {
                Bool grew_dep = false;
                for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
                    for (U32 j = 0; j < jobs.count[k]; ++j) {
                        U32 pc = jobs.ids[k][j];
                        U8 op = program->stmt_op[pc];
                        if (op == static_cast<U8>(StmtOp::Store) || op == static_cast<U8>(StmtOp::Label)) continue;
                        U32 dst = nix(program, program->stmt_dst[pc]);
                        if (dst >= ncount(program) || dep[dst]) continue;
                        Bool hit = name_in_atom(program, program->stmt_a[pc], dep) || name_in_atom(program, program->stmt_b[pc], dep);
                        if (op == static_cast<U8>(StmtOp::Phi) || op == static_cast<U8>(StmtOp::Call)) {
                            for (U32 a = 0; a < program->stmt_arg_count[pc]; ++a) {
                                if (name_in_atom(program, program->arg_atom[program->stmt_arg_begin[pc] + a], dep)) hit = true;
                            }
                        }
                        if (!hit) continue;
                        dep[dst] = 1;
                        grew_dep = true;
                    }
                }
                if (!grew_dep) break;
            }
            Bool grows = false;
            Bool mul_grows = false;
            Bool bounded = false;
            Bool self_tail = false;
            for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Add)]; ++j) {
                U32 pc = jobs.ids[static_cast<U32>(StmtOp::Add)][j];
                if (name_in_atom(program, program->stmt_a[pc], dep) || name_in_atom(program, program->stmt_b[pc], dep)) grows = true;
            }
            for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Sub)]; ++j) {
                U32 pc = jobs.ids[static_cast<U32>(StmtOp::Sub)][j];
                if (name_in_atom(program, program->stmt_a[pc], dep) || name_in_atom(program, program->stmt_b[pc], dep)) grows = true;
            }
            for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Mul)]; ++j) {
                U32 pc = jobs.ids[static_cast<U32>(StmtOp::Mul)][j];
                if (name_in_atom(program, program->stmt_a[pc], dep) || name_in_atom(program, program->stmt_b[pc], dep)) {
                    grows = true;
                    mul_grows = true;
                }
            }
            for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Shl)]; ++j) {
                U32 pc = jobs.ids[static_cast<U32>(StmtOp::Shl)][j];
                if (name_in_atom(program, program->stmt_a[pc], dep) || name_in_atom(program, program->stmt_b[pc], dep)) {
                    grows = true;
                    mul_grows = true;
                }
            }
            for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
                U8 op = static_cast<U8>(k);
                if (op != static_cast<U8>(StmtOp::Eq) && op != static_cast<U8>(StmtOp::Ne) && op != static_cast<U8>(StmtOp::Lt) && op != static_cast<U8>(StmtOp::Gt) && op != static_cast<U8>(StmtOp::Le) && op != static_cast<U8>(StmtOp::Ge)) continue;
                for (U32 j = 0; j < jobs.count[k]; ++j) {
                    U32 pc = jobs.ids[k][j];
                    Bool left = name_in_atom(program, program->stmt_a[pc], dep);
                    Bool right = name_in_atom(program, program->stmt_b[pc], dep);
                    if (((left && atom_is_static_bound(program, name_bt, program->stmt_b[pc])) || (right && atom_is_static_bound(program, name_bt, program->stmt_a[pc]))) && name_controls_exit(program, nix(program, program->stmt_dst[pc]), program->sprite_entry[s], s)) bounded = true;
                }
            }
            for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Tail)]; ++j) {
                U32 pc = jobs.ids[static_cast<U32>(StmtOp::Tail)][j];
                if (program->stmt_c[pc] != s) continue;
                if (p < program->stmt_arg_count[pc] && name_in_atom(program, program->arg_atom[program->stmt_arg_begin[pc] + p], dep)) self_tail = true;
            }
            if (mul_grows) bounded = false;
            if (grows && self_tail && !bounded) {
                param_div[at] = static_cast<U8>(BindTime::Dynamic);
                if (name_bt != nullptr) name_bt[pname] = static_cast<U8>(Bt::Dynamic);
                for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Tail)]; ++j) {
                    U32 pc = jobs.ids[static_cast<U32>(StmtOp::Tail)][j];
                    if (program->stmt_c[pc] != s) continue;
                    program->stmt_flags[pc] |= FlagGeneralize;
                    if (stmt_div != nullptr) stmt_div[pc] = static_cast<U8>(BindTime::Dynamic);
                }
            }
        }
    }
    return Status::Ok;
}

static Bool routine_is_recursive(Program* program, U32 routine) noexcept {
    if (routine >= program->routine_count) return false;
    U8* seen = static_cast<U8*>(arena_alloc(program->arena, program->routine_count + 1u, 1));
    U32* work = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->routine_count + 1u), 4));
    if (seen == nullptr || work == nullptr) return true;
    mem_set(seen, 0, program->routine_count);
    U32 n = 0;
    work[n++] = routine;
    while (n != 0) {
        U32 r = work[--n];
        if (r >= program->routine_count || seen[r]) continue;
        seen[r] = 1;
        BtaJobs jobs{};
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            jobs.ids[k] = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
            if (jobs.ids[k] == nullptr) return true;
        }
        if (collect_unit(program, program->routine_entry[r], &jobs) != Status::Ok) return true;
        for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Call)]; ++j) {
            U32 callee = program->stmt_c[jobs.ids[static_cast<U32>(StmtOp::Call)][j]];
            if (callee == routine) return true;
            if (callee < program->routine_count && !seen[callee] && n < program->routine_count) work[n++] = callee;
        }
    }
    return false;
}

static Void stamp_call_flags(Program* program, U8* stmt_div, U8* name_bt) noexcept {
    U8* recursive_routine = static_cast<U8*>(arena_alloc(program->arena, program->routine_count + 1u, 1));
    if (recursive_routine != nullptr) {
        mem_set(recursive_routine, 0, program->routine_count);
        for (U32 r = 0; r < program->routine_count; ++r) recursive_routine[r] = routine_is_recursive(program, r) ? 1 : 0;
    }
    for (U32 i = 0; i < program->stmt_count; ++i) {
        U8 op = program->stmt_op[i];
        if (op != static_cast<U8>(StmtOp::Call) && op != static_cast<U8>(StmtOp::Tail)) continue;
        program->stmt_flags[i] &= ~(FlagUnfold | FlagResidualCall);
        Bool recursive = false;
        if (op == static_cast<U8>(StmtOp::Call) && program->stmt_c[i] < program->routine_count) {
            recursive = recursive_routine != nullptr ? recursive_routine[program->stmt_c[i]] != 0 : routine_is_recursive(program, program->stmt_c[i]);
        }
        if (stmt_has_flag(program->stmt_flags[i], FlagStatic) && !recursive) program->stmt_flags[i] |= FlagUnfold;
        else {
            program->stmt_flags[i] |= FlagResidualCall;
            if (recursive && op == static_cast<U8>(StmtOp::Call)) {
                program->stmt_flags[i] = (program->stmt_flags[i] | FlagDynamic | FlagResidualCall) & ~FlagStatic;
                if (stmt_div != nullptr) stmt_div[i] = static_cast<U8>(BindTime::Dynamic);
                program->stmt_bt[i] = static_cast<U8>(BindTime::Dynamic);
                U32 dst = nix(program, program->stmt_dst[i]);
                if (name_bt != nullptr && dst < ncount(program)) name_bt[dst] = static_cast<U8>(Bt::Dynamic);
            }
        }
    }
}

static Status congruent_division(Program* program, const U8* reachable, U8* name_bt, U8* slot_bt, U8* stmt_div, ParseError* error) noexcept {
    for (U32 iter = 0; iter < program->stmt_count + ncount(program) + 2u; ++iter) {
        Bool changed = false;
        for (U32 pc = 0; pc < program->stmt_count; ++pc) {
            if (!reachable[pc]) {
                if (stmt_div[pc] != static_cast<U8>(BindTime::Dynamic)) {
                    stmt_div[pc] = static_cast<U8>(BindTime::Dynamic);
                    changed = true;
                }
                continue;
            }
            if (stmt_div[pc] != static_cast<U8>(BindTime::Static) && stmt_div[pc] != static_cast<U8>(BindTime::Dynamic)) {
                stmt_div[pc] = static_cast<U8>(BindTime::Dynamic);
                changed = true;
            }
            if (stmt_div[pc] != static_cast<U8>(BindTime::Static)) continue;
            U8 op = program->stmt_op[pc];
            if (op == static_cast<U8>(StmtOp::Label) || op == static_cast<U8>(StmtOp::Jmp) || op == static_cast<U8>(StmtOp::Alloc) || op == static_cast<U8>(StmtOp::Frame) || op == static_cast<U8>(StmtOp::BufFree)) continue;
            Bt args = Bt::Static;
            if (program->stmt_a[pc] != id_none()) args = join_bt(args, atom_bt(program, name_bt, slot_bt, program->stmt_a[pc]));
            if (program->stmt_b[pc] != id_none() && op != static_cast<U8>(StmtOp::Br) && op != static_cast<U8>(StmtOp::If)) {
                args = join_bt(args, atom_bt(program, name_bt, slot_bt, program->stmt_b[pc]));
            }
            if (op == static_cast<U8>(StmtOp::Phi) || op == static_cast<U8>(StmtOp::Call) || op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame)) {
                for (U32 a = 0; a < program->stmt_arg_count[pc]; ++a) args = join_bt(args, atom_bt(program, name_bt, slot_bt, program->arg_atom[program->stmt_arg_begin[pc] + a]));
            }
            if (args == Bt::Dynamic) {
                if (stmt_has_flag(program->stmt_flags[pc], DemandStatic)) {
                    bta_error(error, "static annotation expects a constant");
                    return Status::Parse;
                }
                stmt_div[pc] = static_cast<U8>(BindTime::Dynamic);
                SymId name = program->stmt_dst[pc];
                if (op != static_cast<U8>(StmtOp::Store) && op != static_cast<U8>(StmtOp::Label) && nix(program, name) != id_none()) name_bt[nix(program, name)] = static_cast<U8>(Bt::Dynamic);
                if (op == static_cast<U8>(StmtOp::Store) && program->stmt_slot[pc] < program->slot_count) slot_bt[program->stmt_slot[pc]] = static_cast<U8>(Bt::Dynamic);
                changed = true;
            }
        }
        if (!changed) break;
    }
    return Status::Ok;
}

static Status mark_units_from_main(Program* program, U8* reach_sprite, U8* reach_routine, U8* reachable) noexcept {
    U32* sprite_work = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->sprite_count + 1u), 4));
    U32* routine_work = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->routine_count + 1u), 4));
    if (sprite_work == nullptr || routine_work == nullptr) return Status::Full;
    mem_set(reach_sprite, 0, program->sprite_count);
    mem_set(reach_routine, 0, program->routine_count);
    if (reachable != nullptr) mem_set(reachable, 0, program->stmt_count);
    U32 sprite_n = 0;
    U32 routine_n = 0;
    U32 main = program->main_sprite;
    if (main >= program->sprite_count) {
        IrSpriteId found = program_find_sprite(program, program->syms == nullptr ? SymId{0xffffffffu} : sym_find(program->syms, "main", 4));
        if (!ir_sprite_none(found)) {
            ir_set_main_sprite(program, found);
            main = program->main_sprite;
        }
    }
    if (main < program->sprite_count) {
        reach_sprite[main] = 1;
        sprite_work[sprite_n++] = main;
    }
    while (sprite_n != 0 || routine_n != 0) {
        U32 entry = id_none();
        if (routine_n != 0) entry = program->routine_entry[routine_work[--routine_n]];
        else entry = program->sprite_entry[sprite_work[--sprite_n]];
        BtaJobs jobs{};
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            jobs.ids[k] = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
            if (jobs.ids[k] == nullptr) return Status::Full;
        }
        if (collect_unit(program, entry, &jobs) != Status::Ok) return Status::Full;
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            for (U32 j = 0; j < jobs.count[k]; ++j) {
                if (reachable != nullptr) reachable[jobs.ids[k][j]] = 1;
            }
        }
        for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Call)]; ++j) {
            U32 callee = program->stmt_c[jobs.ids[static_cast<U32>(StmtOp::Call)][j]];
            if (callee < program->routine_count && !reach_routine[callee]) {
                reach_routine[callee] = 1;
                routine_work[routine_n++] = callee;
            }
        }
        for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Tail)]; ++j) {
            U32 callee = program->stmt_c[jobs.ids[static_cast<U32>(StmtOp::Tail)][j]];
            if (callee < program->sprite_count && !reach_sprite[callee]) {
                reach_sprite[callee] = 1;
                sprite_work[sprite_n++] = callee;
            }
        }
        for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Frame)]; ++j) {
            U32 callee = program->stmt_c[jobs.ids[static_cast<U32>(StmtOp::Frame)][j]];
            if (callee < program->sprite_count && !reach_sprite[callee]) {
                reach_sprite[callee] = 1;
                sprite_work[sprite_n++] = callee;
            }
        }
        if (jobs.count[static_cast<U32>(StmtOp::TailFrame)] != 0) {
            for (U32 t = 0; t < program->sprite_count; ++t) {
                if (!reach_sprite[t]) {
                    reach_sprite[t] = 1;
                    sprite_work[sprite_n++] = t;
                }
            }
        }
    }
    return Status::Ok;
}

Status program_bta_tables(Program* program, ParseError* error) noexcept {
    if (program == nullptr) return Status::BadArg;
    U8* name_bt = static_cast<U8*>(arena_alloc(program->arena, ncount(program) + 1u, 1));
    U8* slot_bt = static_cast<U8*>(arena_alloc(program->arena, program->slot_count + 1u, 1));
    U8* routine_bt = static_cast<U8*>(arena_alloc(program->arena, program->routine_count + 1u, 1));
    U8* param_eff = static_cast<U8*>(arena_alloc(program->arena, program->param_count + 1u, 1));
    U8* seen_sprite = static_cast<U8*>(arena_alloc(program->arena, program->sprite_count + 1u, 1));
    U8* seen_routine = static_cast<U8*>(arena_alloc(program->arena, program->routine_count + 1u, 1));
    U8* reachable = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    U8* live_buf = static_cast<U8*>(arena_alloc(program->arena, program->buf_count + 1u, 1));
    U32 work_cap = (program->sprite_count + program->routine_count + 2u) * (program->stmt_count + 2u);
    U32* sprite_work = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * work_cap, 4));
    U32* routine_work = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * work_cap, 4));
    if (name_bt == nullptr || slot_bt == nullptr || routine_bt == nullptr || param_eff == nullptr || seen_sprite == nullptr || seen_routine == nullptr || reachable == nullptr || live_buf == nullptr || sprite_work == nullptr || routine_work == nullptr) return Status::Full;
    for (U32 i = 0; i < program->buf_count; ++i) live_buf[i] = program->buf_bt[i] == static_cast<U8>(BindTime::Dynamic) ? static_cast<U8>(Bt::Dynamic) : static_cast<U8>(Bt::Static);
    mem_set(seen_sprite, 0, program->sprite_count);
    mem_set(seen_routine, 0, program->routine_count);
    mem_set(reachable, 0, program->stmt_count);
    for (U32 i = 0; i < program->stmt_count; ++i) program->stmt_bt[i] = static_cast<U8>(BindTime::Dynamic);
    for (U32 i = 0; i < program->slot_count; ++i) {
        if (program->slot_bt[i] == static_cast<U8>(BindTime::Static)) slot_bt[i] = static_cast<U8>(Bt::Static);
        else slot_bt[i] = static_cast<U8>(Bt::Dynamic);
        if (program->slot_bt[i] == static_cast<U8>(BindTime::Infer)) slot_bt[i] = static_cast<U8>(Bt::Static);
    }
    for (U32 i = 0; i < program->param_count; ++i) {
        if (program->param_bt[i] == static_cast<U8>(BindTime::Dynamic)) param_eff[i] = static_cast<U8>(BindTime::Dynamic);
        else if (program->param_bt[i] == static_cast<U8>(BindTime::Static)) param_eff[i] = static_cast<U8>(BindTime::Static);
        else if (program->param_type[i] == static_cast<U8>(Type::Frame)) param_eff[i] = static_cast<U8>(BindTime::Static);
        else param_eff[i] = static_cast<U8>(BindTime::Dynamic);
    }
    for (U32 r = 0; r < program->routine_count; ++r) {
        routine_bt[r] = static_cast<U8>(Bt::Static);
        for (U32 i = 0; i < program->routine_param_count[r]; ++i) {
            U32 at = program->routine_param_begin[r] + i;
            if (program->param_bt[at] == static_cast<U8>(BindTime::Dynamic)) param_eff[at] = static_cast<U8>(BindTime::Dynamic);
            else param_eff[at] = static_cast<U8>(BindTime::Static);
        }
    }
    for (U32 s = 0; s < program->sprite_count; ++s) {
        for (U32 i = 0; i < program->sprite_param_count[s]; ++i) {
            U32 at = program->sprite_param_begin[s] + i;
            if (program->param_type[at] == static_cast<U8>(Type::Frame) && program->param_bt[at] != static_cast<U8>(BindTime::Dynamic)) {
                param_eff[at] = static_cast<U8>(BindTime::Static);
            }
        }
    }

    U32 sprite_n = 0;
    U32 routine_n = 0;
    U32 main = program->main_sprite;
    if (main >= program->sprite_count) {
        IrSpriteId found = program_find_sprite(program, program->syms == nullptr ? SymId{0xffffffffu} : sym_find(program->syms, "main", 4));
        if (!ir_sprite_none(found)) {
            ir_set_main_sprite(program, found);
            main = program->main_sprite;
        }
    }
    if (main < program->sprite_count) enqueue_unit(sprite_work, &sprite_n, program->sprite_count, seen_sprite, main);
    U32 guard = 0;
    while ((sprite_n != 0 || routine_n != 0) && guard++ < program->sprite_count + program->routine_count + program->stmt_count + 8u) {
        while (routine_n != 0) {
            U32 r = routine_work[--routine_n];
            seen_routine[r] = 2;
            Status st = analyze_unit(program, program->routine_entry[r], program->routine_param_begin[r], program->routine_param_count[r], param_eff, name_bt, slot_bt, routine_bt, r, live_buf, error);
            if (st != Status::Ok) return st;
            BtaJobs jobs{};
            for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
                jobs.ids[k] = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
                if (jobs.ids[k] == nullptr) return Status::Full;
            }
            if (collect_unit(program, program->routine_entry[r], &jobs) != Status::Ok) return Status::Full;
            for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
                for (U32 j = 0; j < jobs.count[k]; ++j) reachable[jobs.ids[k][j]] = 1;
            }
            st = join_call_jobs(program, jobs.ids[static_cast<U32>(StmtOp::Call)], jobs.count[static_cast<U32>(StmtOp::Call)], name_bt, slot_bt, param_eff, error);
            if (st != Status::Ok) return st;
            for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Call)]; ++j) {
                U32 callee = program->stmt_c[jobs.ids[static_cast<U32>(StmtOp::Call)][j]];
                if (callee < program->routine_count && seen_routine[callee] != 2) {
                    seen_routine[callee] = 1;
                    routine_work[routine_n++] = callee;
                }
            }
        }
        if (sprite_n == 0) break;
        U32 s = sprite_work[--sprite_n];
        seen_sprite[s] = 2;
        Status st = analyze_unit(program, program->sprite_entry[s], program->sprite_param_begin[s], program->sprite_param_count[s], param_eff, name_bt, slot_bt, routine_bt, id_none(), live_buf, error);
        if (st != Status::Ok) return st;
        BtaJobs jobs{};
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            jobs.ids[k] = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
            if (jobs.ids[k] == nullptr) return Status::Full;
        }
        if (collect_unit(program, program->sprite_entry[s], &jobs) != Status::Ok) return Status::Full;
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            for (U32 j = 0; j < jobs.count[k]; ++j) reachable[jobs.ids[k][j]] = 1;
        }
        U8* before_param = static_cast<U8*>(arena_alloc(program->arena, program->param_count + 1u, 1));
        if (before_param == nullptr) return Status::Full;
        for (U32 i = 0; i < program->param_count; ++i) before_param[i] = param_eff[i];
        st = join_unit_calls(program, program->sprite_entry[s], name_bt, slot_bt, param_eff, error);
        if (st != Status::Ok) return st;
        for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Call)]; ++j) {
            U32 callee = program->stmt_c[jobs.ids[static_cast<U32>(StmtOp::Call)][j]];
            if (callee >= program->routine_count) continue;
            Bool lifted = false;
            for (U32 a = 0; a < program->routine_param_count[callee]; ++a) {
                U32 at = program->routine_param_begin[callee] + a;
                if (before_param[at] != param_eff[at]) lifted = true;
            }
            if (seen_routine[callee] != 2 || lifted) {
                seen_routine[callee] = 1;
                routine_work[routine_n++] = callee;
            }
        }
        for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Tail)]; ++j) {
            U32 callee = program->stmt_c[jobs.ids[static_cast<U32>(StmtOp::Tail)][j]];
            if (callee >= program->sprite_count) continue;
            Bool lifted = false;
            for (U32 a = 0; a < program->sprite_param_count[callee]; ++a) {
                U32 at = program->sprite_param_begin[callee] + a;
                if (before_param[at] != param_eff[at]) lifted = true;
            }
            if (seen_sprite[callee] != 2 || lifted) {
                seen_sprite[callee] = 1;
                sprite_work[sprite_n++] = callee;
            }
        }
        if (jobs.count[static_cast<U32>(StmtOp::TailFrame)] != 0) {
            for (U32 t = 0; t < program->sprite_count; ++t) {
                if (seen_sprite[t] != 2) {
                    seen_sprite[t] = 1;
                    sprite_work[sprite_n++] = t;
                }
            }
        }
        for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Frame)]; ++j) {
            U32 callee = program->stmt_c[jobs.ids[static_cast<U32>(StmtOp::Frame)][j]];
            if (callee < program->sprite_count && seen_sprite[callee] != 2) {
                seen_sprite[callee] = 1;
                sprite_work[sprite_n++] = callee;
            }
        }
    }
    Status finite = mark_finite_and_dead(program, reachable, name_bt, program->stmt_bt);
    if (finite != Status::Ok) return finite;
    Status growing = mark_growing_params(program, seen_sprite, param_eff, name_bt, program->stmt_bt);
    if (growing != Status::Ok) return growing;
    for (U32 s = 0; s < program->sprite_count; ++s) {
        if (!seen_sprite[s]) continue;
        Status st = analyze_unit(program, program->sprite_entry[s], program->sprite_param_begin[s], program->sprite_param_count[s], param_eff, name_bt, slot_bt, routine_bt, id_none(), live_buf, error);
        if (st != Status::Ok) return st;
        BtaJobs jobs{};
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            jobs.ids[k] = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
            if (jobs.ids[k] == nullptr) return Status::Full;
        }
        if (collect_unit(program, program->sprite_entry[s], &jobs) != Status::Ok) return Status::Full;
        for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Call)]; ++j) {
            U32 pc = jobs.ids[static_cast<U32>(StmtOp::Call)][j];
            U32 callee = program->stmt_c[pc];
            if (callee >= program->routine_count) continue;
            Bool all_static = true;
            U8* saved = static_cast<U8*>(arena_alloc(program->arena, program->routine_param_count[callee] + 1u, 1));
            U8* saved_stmt = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
            U8* saved_name = static_cast<U8*>(arena_alloc(program->arena, ncount(program) + 1u, 1));
            if (saved == nullptr || saved_stmt == nullptr || saved_name == nullptr) return Status::Full;
            for (U32 i = 0; i < program->stmt_count; ++i) saved_stmt[i] = program->stmt_bt[i];
            for (U32 i = 0; i < ncount(program); ++i) saved_name[i] = name_bt[i];
            for (U32 a = 0; a < program->stmt_arg_count[pc] && a < program->routine_param_count[callee]; ++a) {
                U32 at = program->routine_param_begin[callee] + a;
                saved[a] = param_eff[at];
                Bt arg = atom_bt(program, name_bt, slot_bt, program->arg_atom[program->stmt_arg_begin[pc] + a]);
                if (arg != Bt::Static) all_static = false;
                param_eff[at] = arg == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
            }
            if (all_static) {
                Status analyzed = analyze_unit(program, program->routine_entry[callee], program->routine_param_begin[callee], program->routine_param_count[callee], param_eff, name_bt, slot_bt, routine_bt, callee, live_buf, error);
                if (analyzed != Status::Ok) return analyzed;
                Bool ret_static = true;
                BtaJobs callee_jobs{};
                for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
                    callee_jobs.ids[k] = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
                    if (callee_jobs.ids[k] == nullptr) return Status::Full;
                }
                if (collect_unit(program, program->routine_entry[callee], &callee_jobs) != Status::Ok) return Status::Full;
                for (U32 r = 0; r < callee_jobs.count[static_cast<U32>(StmtOp::Return)]; ++r) {
                    if (program->stmt_bt[callee_jobs.ids[static_cast<U32>(StmtOp::Return)][r]] != static_cast<U8>(BindTime::Static)) ret_static = false;
                }
                for (U32 i = 0; i < program->stmt_count; ++i) program->stmt_bt[i] = saved_stmt[i];
                for (U32 i = 0; i < ncount(program); ++i) name_bt[i] = saved_name[i];
                if (ret_static) {
                    program->stmt_bt[pc] = static_cast<U8>(BindTime::Static);
                    program->stmt_flags[pc] |= FlagSpecialize;
                    U32 dst = nix(program, program->stmt_dst[pc]);
                    if (dst < ncount(program)) name_bt[dst] = static_cast<U8>(Bt::Static);
                } else {
                    program->stmt_bt[pc] = static_cast<U8>(BindTime::Dynamic);
                    U32 dst = nix(program, program->stmt_dst[pc]);
                    if (dst < ncount(program)) name_bt[dst] = static_cast<U8>(Bt::Dynamic);
                }
            }
            for (U32 a = 0; a < program->stmt_arg_count[pc] && a < program->routine_param_count[callee]; ++a) {
                param_eff[program->routine_param_begin[callee] + a] = saved[a];
            }
        }
    }
    Status cong = congruent_division(program, reachable, name_bt, slot_bt, program->stmt_bt, error);
    if (cong != Status::Ok) return cong;
    stamp_stmt_flags(program, program->stmt_bt);
    stamp_call_flags(program, program->stmt_bt, name_bt);
    cong = congruent_division(program, reachable, name_bt, slot_bt, program->stmt_bt, error);
    if (cong != Status::Ok) return cong;
    stamp_stmt_flags(program, program->stmt_bt);
    stamp_call_flags(program, program->stmt_bt, name_bt);
    return check_static_demands(program, name_bt, slot_bt, reachable, error);
}

Void stamp_stmt_flags(Program* program, const U8* stmt_div) noexcept {
    if (program == nullptr || stmt_div == nullptr) return;
    for (U32 i = 0; i < program->stmt_count; ++i) {
        U32 keep = program->stmt_flags[i] & (DemandStatic | DemandDynamic | FlagGeneralize | FlagUnfold | FlagResidualCall | FlagCompress | FlagSpecialize | FlagLift);
        U32 flags = keep;
        if (stmt_div[i] == static_cast<U8>(BindTime::Static)) flags |= FlagStatic | FlagLive;
        else flags |= FlagDynamic | FlagLive;
        if (stmt_has_flag(keep, DemandDynamic)) flags |= FlagDynamic;
        program->stmt_flags[i] = flags;
        program->stmt_bt[i] = stmt_div[i] == static_cast<U8>(BindTime::Static) ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
    }
}

static Bt div_atom(const Program* program, const U8* name_bt, const U8* slot_div, U32 atom) noexcept {
    if (atom >= program->atom_count) return Bt::Dynamic;
    U8 op = program->atom_op[atom];
    if (op == static_cast<U8>(AtomOp::Int) || op == static_cast<U8>(AtomOp::Bool) || op == static_cast<U8>(AtomOp::Float)) return Bt::Static;
    if (op == static_cast<U8>(AtomOp::Local)) {
        U32 name = nix(program, program->atom_name[atom]);
        if (name >= ncount(program)) return Bt::Dynamic;
        return static_cast<Bt>(name_bt[name]);
    }
    if (op == static_cast<U8>(AtomOp::Slot)) {
        U32 slot = static_cast<U32>(program->atom_payload[atom]);
        if (slot >= program->slot_count) return Bt::Dynamic;
        Bt got = slot_div[slot] == static_cast<U8>(BindTime::Static) ? Bt::Static : Bt::Dynamic;
        U32 frame = nix(program, program->atom_frame[atom]);
        if (frame >= ncount(program)) return Bt::Dynamic;
        return join_bt(got, static_cast<Bt>(name_bt[frame]));
    }
    if (op == static_cast<U8>(AtomOp::Buf)) {
        U32 buf = static_cast<U32>(program->atom_payload[atom]);
        if (buf >= program->buf_count) return Bt::Dynamic;
        if (program->buf_bt[buf] == static_cast<U8>(BindTime::Dynamic)) return Bt::Dynamic;
        return Bt::Static;
    }
    return Bt::Dynamic;
}

static Status analyze_division_unit(const Program* program, U32 entry, U32 param_begin, U32 param_count, const U8* param_div, U8* slot_div, U8* stmt_div, U8* name_bt, U8* live_buf) noexcept {
    for (U32 n = 0; n < ncount(program); ++n) name_bt[n] = static_cast<U8>(Bt::Static);
    for (U32 i = 0; i < program->stmt_count; ++i) {
        if (program->stmt_op[i] != static_cast<U8>(StmtOp::Phi) || !stmt_has_flag(program->stmt_flags[i], FlagGeneralize)) continue;
        U32 name = nix(program, program->stmt_dst[i]);
        if (name < ncount(program)) name_bt[name] = static_cast<U8>(Bt::Dynamic);
    }
    for (U32 i = 0; i < param_count; ++i) {
        U32 at = param_begin + i;
        U32 name = nix(program, program->param_name[at]);
        if (name < ncount(program)) name_bt[name] = param_div[at] == static_cast<U8>(BindTime::Static) ? static_cast<U8>(Bt::Static) : static_cast<U8>(Bt::Dynamic);
    }
    BtaJobs jobs{};
    for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
        jobs.ids[k] = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
        if (jobs.ids[k] == nullptr) return Status::Full;
    }
    Status collected = collect_unit(const_cast<Program*>(program), entry, &jobs);
    if (collected != Status::Ok) return collected;
    for (U32 iter = 0; iter < program->stmt_count + ncount(program) + 4u; ++iter) {
        Bool changed = false;
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            for (U32 j = 0; j < jobs.count[k]; ++j) {
                U32 pc = jobs.ids[k][j];
                U8 op = program->stmt_op[pc];
                Bt got = Bt::Static;
                if (op == static_cast<U8>(StmtOp::Let)) got = div_atom(program, name_bt, slot_div, program->stmt_a[pc]);
                else if (stmt_is_unary(op) || stmt_is_cast(op)) got = div_atom(program, name_bt, slot_div, program->stmt_a[pc]);
                else if (stmt_is_sizeof(op)) got = Bt::Static;
                else if (stmt_is_comma(op)) got = join_bt(div_atom(program, name_bt, slot_div, program->stmt_a[pc]), div_atom(program, name_bt, slot_div, program->stmt_b[pc]));
                else if (op == static_cast<U8>(StmtOp::Select)) got = join_bt(div_atom(program, name_bt, slot_div, program->stmt_a[pc]), join_bt(div_atom(program, name_bt, slot_div, program->stmt_b[pc]), div_atom(program, name_bt, slot_div, program->stmt_c[pc])));
                else if (stmt_is_bin(op)) {
                    got = join_bt(div_atom(program, name_bt, slot_div, program->stmt_a[pc]), div_atom(program, name_bt, slot_div, program->stmt_b[pc]));
                } else if (op == static_cast<U8>(StmtOp::Load)) {
                    got = join_bt(div_atom(program, name_bt, slot_div, program->stmt_a[pc]), div_atom(program, name_bt, slot_div, program->stmt_b[pc]));
                    U32 buf = buf_of_atom(program, program->stmt_a[pc]);
                    if (buf != id_none()) {
                        got = join_bt(got, buf_bt_of(program, buf, live_buf));
                        if (got == Bt::Dynamic && live_buf != nullptr && program->buf_bt[buf] != static_cast<U8>(BindTime::Static) && live_buf[buf] != static_cast<U8>(Bt::Dynamic)) {
                            live_buf[buf] = static_cast<U8>(Bt::Dynamic);
                            changed = true;
                        }
                    } else {
                        for (U32 s = 0; s < program->slot_count; ++s) {
                            if (slot_div[s] != static_cast<U8>(BindTime::Static)) got = Bt::Dynamic;
                        }
                    }
                } else if (op == static_cast<U8>(StmtOp::Phi) || op == static_cast<U8>(StmtOp::Call)) {
                    got = stmt_has_flag(program->stmt_flags[pc], FlagGeneralize) ? Bt::Dynamic : Bt::Static;
                    for (U32 a = 0; a < program->stmt_arg_count[pc]; ++a) got = join_bt(got, div_atom(program, name_bt, slot_div, program->arg_atom[program->stmt_arg_begin[pc] + a]));
                    if (op == static_cast<U8>(StmtOp::Call) && program->stmt_c[pc] < program->routine_count) {
                        U32 callee = program->stmt_c[pc];
                        BtaJobs ret_jobs{};
                        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
                            ret_jobs.ids[k] = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
                            if (ret_jobs.ids[k] == nullptr) return Status::Full;
                        }
                        if (collect_unit(const_cast<Program*>(program), program->routine_entry[callee], &ret_jobs) != Status::Ok) return Status::Full;
                        for (U32 r = 0; r < ret_jobs.count[static_cast<U32>(StmtOp::Return)]; ++r) {
                            if (stmt_div[ret_jobs.ids[static_cast<U32>(StmtOp::Return)][r]] == static_cast<U8>(BindTime::Dynamic)) got = Bt::Dynamic;
                        }
                    }
                } else if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br) || op == static_cast<U8>(StmtOp::Halt) || op == static_cast<U8>(StmtOp::Return)) {
                    got = div_atom(program, name_bt, slot_div, program->stmt_a[pc]);
                } else if (op == static_cast<U8>(StmtOp::Store)) {
                    got = join_bt(div_atom(program, name_bt, slot_div, program->stmt_a[pc]), div_atom(program, name_bt, slot_div, program->stmt_b[pc]));
                    U32 slot = program->stmt_slot[pc];
                    if (slot < program->slot_count && program->slot_bt[slot] == static_cast<U8>(BindTime::Dynamic)) got = Bt::Dynamic;
                    if (slot < program->slot_count && slot_div[slot] == static_cast<U8>(BindTime::Static) && got == Bt::Dynamic) {
                        slot_div[slot] = static_cast<U8>(BindTime::Dynamic);
                        changed = true;
                    }
                } else if (op == static_cast<U8>(StmtOp::AddrStore)) {
                    got = join_bt(div_atom(program, name_bt, slot_div, program->stmt_a[pc]), join_bt(div_atom(program, name_bt, slot_div, program->stmt_b[pc]), div_atom(program, name_bt, slot_div, program->stmt_c[pc])));
                    U32 buf = buf_of_atom(program, program->stmt_a[pc]);
                    if (buf == id_none()) got = Bt::Dynamic;
                    else {
                        got = join_bt(got, buf_bt_of(program, buf, live_buf));
                        if (got == Bt::Dynamic && live_buf != nullptr && program->buf_bt[buf] != static_cast<U8>(BindTime::Static) && live_buf[buf] != static_cast<U8>(Bt::Dynamic)) {
                            live_buf[buf] = static_cast<U8>(Bt::Dynamic);
                            changed = true;
                        }
                    }
                } else if (op == static_cast<U8>(StmtOp::BufAlloc) || op == static_cast<U8>(StmtOp::BufRealloc)) {
                    got = div_atom(program, name_bt, slot_div, program->stmt_a[pc]);
                    U32 buf = program->stmt_c[pc];
                    if (buf < program->buf_count) got = join_bt(got, buf_bt_of(program, buf, live_buf));
                    if (got == Bt::Dynamic && buf < program->buf_count && live_buf != nullptr && program->buf_bt[buf] != static_cast<U8>(BindTime::Static) && live_buf[buf] != static_cast<U8>(Bt::Dynamic)) {
                        live_buf[buf] = static_cast<U8>(Bt::Dynamic);
                        changed = true;
                    }
                } else if (op == static_cast<U8>(StmtOp::BufFree)) {
                    got = Bt::Static;
                    U32 buf = program->stmt_c[pc];
                    if (buf < program->buf_count) got = buf_bt_of(program, buf, live_buf);
                    if (got == Bt::Dynamic && buf < program->buf_count && live_buf != nullptr && program->buf_bt[buf] != static_cast<U8>(BindTime::Static) && live_buf[buf] != static_cast<U8>(Bt::Dynamic)) {
                        live_buf[buf] = static_cast<U8>(Bt::Dynamic);
                        changed = true;
                    }
                } else if (op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame)) {
                    got = op == static_cast<U8>(StmtOp::TailFrame) ? div_atom(program, name_bt, slot_div, program->stmt_a[pc]) : Bt::Static;
                    for (U32 a = 0; a < program->stmt_arg_count[pc]; ++a) got = join_bt(got, div_atom(program, name_bt, slot_div, program->arg_atom[program->stmt_arg_begin[pc] + a]));
                } else if (op == static_cast<U8>(StmtOp::Label) || op == static_cast<U8>(StmtOp::Jmp) || op == static_cast<U8>(StmtOp::Alloc) || op == static_cast<U8>(StmtOp::Frame)) {
                    got = Bt::Static;
                } else if (op >= static_cast<U8>(StmtOp::Count)) {
                    return Status::BadArg;
                }
                if (stmt_has_flag(program->stmt_flags[pc], DemandDynamic)) got = Bt::Dynamic;
                U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
                if (stmt_div[pc] != want) {
                    stmt_div[pc] = want;
                    changed = true;
                }
                if (!sym_none(program->stmt_dst[pc]) && op != static_cast<U8>(StmtOp::Store) && op != static_cast<U8>(StmtOp::Label)) {
                    U32 name = nix(program, program->stmt_dst[pc]);
                    if (name < ncount(program) && name_bt[name] == static_cast<U8>(Bt::Static) && got == Bt::Dynamic) {
                        name_bt[name] = static_cast<U8>(Bt::Dynamic);
                        changed = true;
                    }
                }
            }
        }
        if (!changed) break;
    }
    return lift_dynamic_joins(const_cast<Program*>(program), entry, name_bt, stmt_div);
}

Status program_division(Program* program, const U8* main_div, U32 main_argc, U8* param_div, U8* slot_div, U8* stmt_div) noexcept {
    if (program == nullptr || param_div == nullptr || slot_div == nullptr || stmt_div == nullptr) return Status::BadArg;
    for (U32 i = 0; i < program->param_count; ++i) {
        if (program->param_bt[i] == static_cast<U8>(BindTime::Dynamic)) param_div[i] = static_cast<U8>(BindTime::Dynamic);
        else if (program->param_bt[i] == static_cast<U8>(BindTime::Static)) param_div[i] = static_cast<U8>(BindTime::Static);
        else param_div[i] = static_cast<U8>(BindTime::Static);
    }
    U32 main = program->main_sprite;
    if (main >= program->sprite_count) {
        IrSpriteId found = program_find_sprite(program, program->syms == nullptr ? SymId{0xffffffffu} : sym_find(program->syms, "main", 4));
        if (!ir_sprite_none(found)) {
            ir_set_main_sprite(program, found);
            main = program->main_sprite;
        }
    }
    if (main < program->sprite_count) {
        param_div[program->sprite_param_begin[main]] = static_cast<U8>(BindTime::Static);
        U32 value_i = 0;
        for (U32 p = 1; p < program->sprite_param_count[main]; ++p) {
            U32 at = program->sprite_param_begin[main] + p;
            if (program->param_type[at] == static_cast<U8>(Type::Frame)) {
                if (program->param_bt[at] == static_cast<U8>(BindTime::Dynamic)) param_div[at] = static_cast<U8>(BindTime::Dynamic);
                else param_div[at] = static_cast<U8>(BindTime::Static);
                continue;
            }
            if (value_i >= main_argc) return Status::BadArg;
            if (program->param_bt[at] == static_cast<U8>(BindTime::Dynamic)) param_div[at] = static_cast<U8>(BindTime::Dynamic);
            else if (program->param_bt[at] == static_cast<U8>(BindTime::Static)) param_div[at] = static_cast<U8>(BindTime::Static);
            else param_div[at] = main_div[value_i];
            ++value_i;
        }
        if (value_i != main_argc) return Status::BadArg;
    }
    for (U32 i = 0; i < program->slot_count; ++i) {
        slot_div[i] = program->slot_bt[i] == static_cast<U8>(BindTime::Dynamic) ? static_cast<U8>(BindTime::Dynamic) : static_cast<U8>(BindTime::Static);
    }
    for (U32 i = 0; i < program->stmt_count; ++i) stmt_div[i] = static_cast<U8>(BindTime::Static);
    U8* name_bt = static_cast<U8*>(arena_alloc(program->arena, ncount(program) + 1u, 1));
    U8* live_buf = static_cast<U8*>(arena_alloc(program->arena, program->buf_count + 1u, 1));
    if (name_bt == nullptr || live_buf == nullptr) return Status::Full;
    for (U32 i = 0; i < program->buf_count; ++i) live_buf[i] = program->buf_bt[i] == static_cast<U8>(BindTime::Dynamic) ? static_cast<U8>(Bt::Dynamic) : static_cast<U8>(Bt::Static);

    U8* reach_sprite = static_cast<U8*>(arena_alloc(program->arena, program->sprite_count + 1u, 1));
    U8* reach_routine = static_cast<U8*>(arena_alloc(program->arena, program->routine_count + 1u, 1));
    U8* reachable = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    if (reach_sprite == nullptr || reach_routine == nullptr || reachable == nullptr) return Status::Full;
    Status reached = mark_units_from_main(program, reach_sprite, reach_routine, reachable);
    if (reached != Status::Ok) return reached;
    for (U32 pass = 0; pass < program->sprite_count + program->routine_count + 4u; ++pass) {
        Bool lifted = false;
        for (U32 r = 0; r < program->routine_count; ++r) {
            if (!reach_routine[r]) continue;
            Status st = analyze_division_unit(program, program->routine_entry[r], program->routine_param_begin[r], program->routine_param_count[r], param_div, slot_div, stmt_div, name_bt, live_buf);
            if (st != Status::Ok) return st;
        }
        for (U32 s = 0; s < program->sprite_count; ++s) {
            if (!reach_sprite[s]) continue;
            Status st = analyze_division_unit(program, program->sprite_entry[s], program->sprite_param_begin[s], program->sprite_param_count[s], param_div, slot_div, stmt_div, name_bt, live_buf);
            if (st != Status::Ok) return st;
        }
        for (U32 s = 0; s < program->sprite_count; ++s) {
            if (!reach_sprite[s]) continue;
            analyze_division_unit(program, program->sprite_entry[s], program->sprite_param_begin[s], program->sprite_param_count[s], param_div, slot_div, stmt_div, name_bt, live_buf);
            U8* seen = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
            U32* stack = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
            if (seen == nullptr || stack == nullptr) return Status::Full;
            mem_set(seen, 0, program->stmt_count);
            U32 sp = 0;
            stack[sp++] = program->sprite_entry[s];
            while (sp != 0) {
                U32 pc = stack[--sp];
                if (pc >= program->stmt_count || seen[pc]) continue;
                seen[pc] = 1;
                U8 op = program->stmt_op[pc];
                if (op == static_cast<U8>(StmtOp::Tail) && program->stmt_c[pc] < program->sprite_count) {
                    U32 callee = program->stmt_c[pc];
                    for (U32 a = 0; a < program->stmt_arg_count[pc] && a < program->sprite_param_count[callee]; ++a) {
                        Bt arg = div_atom(program, name_bt, slot_div, program->arg_atom[program->stmt_arg_begin[pc] + a]);
                        U32 at = program->sprite_param_begin[callee] + a;
                        if (program->param_bt[at] == static_cast<U8>(BindTime::Dynamic)) continue;
                        if (arg == Bt::Dynamic && program->param_bt[at] == static_cast<U8>(BindTime::Static)) return Status::BadArg;
                        if (arg == Bt::Dynamic && param_div[at] != static_cast<U8>(BindTime::Dynamic)) {
                            param_div[at] = static_cast<U8>(BindTime::Dynamic);
                            lifted = true;
                        }
                    }
                } else if (op == static_cast<U8>(StmtOp::Call) && program->stmt_c[pc] < program->routine_count) {
                    U32 callee = program->stmt_c[pc];
                    for (U32 a = 0; a < program->stmt_arg_count[pc] && a < program->routine_param_count[callee]; ++a) {
                        Bt arg = div_atom(program, name_bt, slot_div, program->arg_atom[program->stmt_arg_begin[pc] + a]);
                        U32 at = program->routine_param_begin[callee] + a;
                        if (program->param_bt[at] == static_cast<U8>(BindTime::Dynamic)) continue;
                        if (arg == Bt::Dynamic && program->param_bt[at] == static_cast<U8>(BindTime::Static)) return Status::BadArg;
                        if (arg == Bt::Dynamic && param_div[at] != static_cast<U8>(BindTime::Dynamic)) {
                            param_div[at] = static_cast<U8>(BindTime::Dynamic);
                            lifted = true;
                        }
                    }
                }
                if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
                    stack[sp++] = program->stmt_b[pc];
                    stack[sp++] = program->stmt_c[pc];
                } else if (op == static_cast<U8>(StmtOp::Jmp)) stack[sp++] = program->stmt_b[pc];
                else if (program->stmt_next[pc] != id_none()) stack[sp++] = program->stmt_next[pc];
            }
        }
        for (U32 r = 0; r < program->routine_count; ++r) {
            if (!reach_routine[r]) continue;
            analyze_division_unit(program, program->routine_entry[r], program->routine_param_begin[r], program->routine_param_count[r], param_div, slot_div, stmt_div, name_bt, live_buf);
            U8* seen = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
            U32* stack = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
            if (seen == nullptr || stack == nullptr) return Status::Full;
            mem_set(seen, 0, program->stmt_count);
            U32 sp = 0;
            stack[sp++] = program->routine_entry[r];
            while (sp != 0) {
                U32 pc = stack[--sp];
                if (pc >= program->stmt_count || seen[pc]) continue;
                seen[pc] = 1;
                if (program->stmt_op[pc] == static_cast<U8>(StmtOp::Call) && program->stmt_c[pc] < program->routine_count) {
                    U32 callee = program->stmt_c[pc];
                    for (U32 a = 0; a < program->stmt_arg_count[pc] && a < program->routine_param_count[callee]; ++a) {
                        Bt arg = div_atom(program, name_bt, slot_div, program->arg_atom[program->stmt_arg_begin[pc] + a]);
                        U32 at = program->routine_param_begin[callee] + a;
                        if (program->param_bt[at] == static_cast<U8>(BindTime::Dynamic)) continue;
                        if (arg == Bt::Dynamic && program->param_bt[at] == static_cast<U8>(BindTime::Static)) return Status::BadArg;
                        if (arg == Bt::Dynamic && param_div[at] != static_cast<U8>(BindTime::Dynamic)) {
                            param_div[at] = static_cast<U8>(BindTime::Dynamic);
                            lifted = true;
                        }
                    }
                }
                U8 op = program->stmt_op[pc];
                if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
                    stack[sp++] = program->stmt_b[pc];
                    stack[sp++] = program->stmt_c[pc];
                } else if (op == static_cast<U8>(StmtOp::Jmp)) stack[sp++] = program->stmt_b[pc];
                else if (program->stmt_next[pc] != id_none()) stack[sp++] = program->stmt_next[pc];
            }
        }
        if (!lifted) break;
    }
    for (U32 s = 0; s < program->sprite_count; ++s) {
        if (!reach_sprite[s]) continue;
        analyze_division_unit(program, program->sprite_entry[s], program->sprite_param_begin[s], program->sprite_param_count[s], param_div, slot_div, stmt_div, name_bt, live_buf);
        BtaJobs jobs{};
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            jobs.ids[k] = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
            if (jobs.ids[k] == nullptr) return Status::Full;
        }
        if (collect_unit(program, program->sprite_entry[s], &jobs) != Status::Ok) return Status::Full;
        for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Call)]; ++j) {
            U32 pc = jobs.ids[static_cast<U32>(StmtOp::Call)][j];
            U32 callee = program->stmt_c[pc];
            if (callee >= program->routine_count || !reach_routine[callee]) continue;
            Bool all_static = true;
            U8* saved = static_cast<U8*>(arena_alloc(program->arena, program->routine_param_count[callee] + 1u, 1));
            U8* saved_stmt = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
            U8* saved_name = static_cast<U8*>(arena_alloc(program->arena, ncount(program) + 1u, 1));
            if (saved == nullptr || saved_stmt == nullptr || saved_name == nullptr) return Status::Full;
            for (U32 i = 0; i < program->stmt_count; ++i) saved_stmt[i] = stmt_div[i];
            for (U32 i = 0; i < ncount(program); ++i) saved_name[i] = name_bt[i];
            for (U32 a = 0; a < program->stmt_arg_count[pc] && a < program->routine_param_count[callee]; ++a) {
                U32 at = program->routine_param_begin[callee] + a;
                saved[a] = param_div[at];
                Bt arg = div_atom(program, name_bt, slot_div, program->arg_atom[program->stmt_arg_begin[pc] + a]);
                if (arg != Bt::Static) all_static = false;
                param_div[at] = arg == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
            }
            if (all_static) {
                analyze_division_unit(program, program->routine_entry[callee], program->routine_param_begin[callee], program->routine_param_count[callee], param_div, slot_div, stmt_div, name_bt, live_buf);
                Bool ret_static = true;
                BtaJobs callee_jobs{};
                for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
                    callee_jobs.ids[k] = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
                    if (callee_jobs.ids[k] == nullptr) return Status::Full;
                }
                if (collect_unit(program, program->routine_entry[callee], &callee_jobs) != Status::Ok) return Status::Full;
                for (U32 r = 0; r < callee_jobs.count[static_cast<U32>(StmtOp::Return)]; ++r) {
                    if (stmt_div[callee_jobs.ids[static_cast<U32>(StmtOp::Return)][r]] != static_cast<U8>(BindTime::Static)) ret_static = false;
                }
                for (U32 i = 0; i < program->stmt_count; ++i) stmt_div[i] = saved_stmt[i];
                for (U32 i = 0; i < ncount(program); ++i) name_bt[i] = saved_name[i];
                if (ret_static) {
                    stmt_div[pc] = static_cast<U8>(BindTime::Static);
                    program->stmt_flags[pc] |= FlagSpecialize;
                    U32 dst = nix(program, program->stmt_dst[pc]);
                    if (dst < ncount(program)) name_bt[dst] = static_cast<U8>(Bt::Static);
                }
            }
            for (U32 a = 0; a < program->stmt_arg_count[pc] && a < program->routine_param_count[callee]; ++a) {
                param_div[program->routine_param_begin[callee] + a] = saved[a];
            }
        }
    }
    U8* slot_bt = static_cast<U8*>(arena_alloc(program->arena, program->slot_count + 1u, 1));
    U8* saved_div = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    if (slot_bt == nullptr || saved_div == nullptr) return Status::Full;
    for (U32 i = 0; i < program->slot_count; ++i) slot_bt[i] = slot_div[i] == static_cast<U8>(BindTime::Static) ? static_cast<U8>(Bt::Static) : static_cast<U8>(Bt::Dynamic);
    for (U32 i = 0; i < program->stmt_count; ++i) saved_div[i] = stmt_div[i];
    for (U32 n = 0; n < ncount(program); ++n) name_bt[n] = static_cast<U8>(Bt::Static);
    for (U32 s = 0; s < program->sprite_count; ++s) {
        if (!reach_sprite[s]) continue;
        U8* unit_bt = static_cast<U8*>(arena_alloc(program->arena, ncount(program) + 1u, 1));
        if (unit_bt == nullptr) return Status::Full;
        analyze_division_unit(program, program->sprite_entry[s], program->sprite_param_begin[s], program->sprite_param_count[s], param_div, slot_div, stmt_div, unit_bt, live_buf);
        BtaJobs jobs{};
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            jobs.ids[k] = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
            if (jobs.ids[k] == nullptr) return Status::Full;
        }
        if (collect_unit(program, program->sprite_entry[s], &jobs) != Status::Ok) return Status::Full;
        for (U32 i = 0; i < program->sprite_param_count[s]; ++i) {
            U32 name = nix(program, program->param_name[program->sprite_param_begin[s] + i]);
            if (name < ncount(program)) name_bt[name] = unit_bt[name];
        }
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            for (U32 j = 0; j < jobs.count[k]; ++j) {
                U32 dst = nix(program, program->stmt_dst[jobs.ids[k][j]]);
                if (dst < ncount(program) && unit_bt[dst] == static_cast<U8>(Bt::Dynamic)) name_bt[dst] = static_cast<U8>(Bt::Dynamic);
            }
        }
    }
    for (U32 r = 0; r < program->routine_count; ++r) {
        if (!reach_routine[r]) continue;
        U8* unit_bt = static_cast<U8*>(arena_alloc(program->arena, ncount(program) + 1u, 1));
        if (unit_bt == nullptr) return Status::Full;
        analyze_division_unit(program, program->routine_entry[r], program->routine_param_begin[r], program->routine_param_count[r], param_div, slot_div, stmt_div, unit_bt, live_buf);
        BtaJobs jobs{};
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            jobs.ids[k] = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
            if (jobs.ids[k] == nullptr) return Status::Full;
        }
        if (collect_unit(program, program->routine_entry[r], &jobs) != Status::Ok) return Status::Full;
        for (U32 i = 0; i < program->routine_param_count[r]; ++i) {
            U32 name = nix(program, program->param_name[program->routine_param_begin[r] + i]);
            if (name < ncount(program)) name_bt[name] = unit_bt[name];
        }
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            for (U32 j = 0; j < jobs.count[k]; ++j) {
                U32 dst = nix(program, program->stmt_dst[jobs.ids[k][j]]);
                if (dst < ncount(program) && unit_bt[dst] == static_cast<U8>(Bt::Dynamic)) name_bt[dst] = static_cast<U8>(Bt::Dynamic);
            }
        }
    }
    for (U32 i = 0; i < program->stmt_count; ++i) stmt_div[i] = saved_div[i];
    for (U32 i = 0; i < program->stmt_count; ++i) {
        if (stmt_div[i] != static_cast<U8>(BindTime::Static)) continue;
        U32 dst = nix(program, program->stmt_dst[i]);
        if (dst < ncount(program) && program->stmt_op[i] != static_cast<U8>(StmtOp::Store) && program->stmt_op[i] != static_cast<U8>(StmtOp::Label)) name_bt[dst] = static_cast<U8>(Bt::Static);
    }
    Status finite = mark_finite_and_dead(program, reachable, name_bt, stmt_div);
    if (finite != Status::Ok) return finite;
    Status growing = mark_growing_params(program, reach_sprite, param_div, name_bt, stmt_div);
    if (growing != Status::Ok) return growing;
    U8* poly_static = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    if (poly_static == nullptr) return Status::Full;
    for (U32 i = 0; i < program->stmt_count; ++i) poly_static[i] = (program->stmt_op[i] == static_cast<U8>(StmtOp::Call) && stmt_div[i] == static_cast<U8>(BindTime::Static)) ? 1 : 0;
    for (U32 s = 0; s < program->sprite_count; ++s) {
        if (!reach_sprite[s]) continue;
        Status st = analyze_division_unit(program, program->sprite_entry[s], program->sprite_param_begin[s], program->sprite_param_count[s], param_div, slot_div, stmt_div, name_bt, live_buf);
        if (st != Status::Ok) return st;
    }
    for (U32 i = 0; i < program->stmt_count; ++i) {
        if (!poly_static[i]) continue;
        stmt_div[i] = static_cast<U8>(BindTime::Static);
        U32 dst = nix(program, program->stmt_dst[i]);
        if (dst < ncount(program)) name_bt[dst] = static_cast<U8>(Bt::Static);
    }
    for (U32 i = 0; i < program->slot_count; ++i) slot_bt[i] = slot_div[i] == static_cast<U8>(BindTime::Static) ? static_cast<U8>(Bt::Static) : static_cast<U8>(Bt::Dynamic);
    Status cong = congruent_division(program, reachable, name_bt, slot_bt, stmt_div, nullptr);
    if (cong != Status::Ok) return cong;
    stamp_stmt_flags(program, stmt_div);
    stamp_call_flags(program, stmt_div, name_bt);
    cong = congruent_division(program, reachable, name_bt, slot_bt, stmt_div, nullptr);
    if (cong != Status::Ok) return cong;
    stamp_stmt_flags(program, stmt_div);
    stamp_call_flags(program, stmt_div, name_bt);
    for (U32 i = 0; i < program->stmt_count; ++i) {
        if (stmt_has_flag(program->stmt_flags[i], DemandStatic) && stmt_div[i] != static_cast<U8>(BindTime::Static)) return Status::BadArg;
        if (!stmt_has_flag(program->stmt_flags[i], FlagDynamic)) continue;
        Bool lift = false;
        if (program->stmt_a[i] < program->atom_count) {
            U8 aop = program->atom_op[program->stmt_a[i]];
            if (aop == static_cast<U8>(AtomOp::Int) || aop == static_cast<U8>(AtomOp::Bool) || aop == static_cast<U8>(AtomOp::Float)) lift = true;
        }
        if (program->stmt_b[i] < program->atom_count) {
            U8 bop = program->atom_op[program->stmt_b[i]];
            if (bop == static_cast<U8>(AtomOp::Int) || bop == static_cast<U8>(AtomOp::Bool) || bop == static_cast<U8>(AtomOp::Float)) lift = true;
        }
        if (lift) program->stmt_flags[i] |= FlagLift;
    }
    return Status::Ok;
}

Status program_bta(Program* program, ParseError* error) noexcept { return program_bta_tables(program, error); }

Status program_bta(ArcState* st, ParseError* error) noexcept {
    if (st == nullptr) return Status::BadArg;
    return program_bta_tables(&st->program, error);
}

Status program_check(Program* program) noexcept { return program_bta(program, nullptr); }

} // namespace pe
