#include "pe/api.hpp"
#include "pe/bta.hpp"
#include "pe/sym.hpp"
#include "ir_store.hpp"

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
    return program == nullptr || program_syms(program) == nullptr ? 0 : program_syms(program)->sym_count;
}

static U32 nix(const Program* program, SymId name) noexcept {
    if (program == nullptr || program_syms(program) == nullptr) return id_none();
    return sym_index(program_syms(program), name);
}

static Bt atom_bt(const Program* program, const U8* name_bt, const U8* slot_bt, U32 atom) noexcept {
    if (atom >= ir_atom_count(program)) return Bt::Dynamic;
    U8 op = ir_atom_op(program, IrStore::make_atom(atom));
    if (op == static_cast<U8>(AtomOp::Int) || op == static_cast<U8>(AtomOp::Bool) || op == static_cast<U8>(AtomOp::Float)) return Bt::Static;
    if (op == static_cast<U8>(AtomOp::Local)) {
        U32 name = nix(program, ir_atom_name(program, IrStore::make_atom(atom)));
        if (name >= ncount(program)) return Bt::Dynamic;
        return static_cast<Bt>(name_bt[name]);
    }
    if (op == static_cast<U8>(AtomOp::Slot)) {
        U32 slot = static_cast<U32>(ir_atom_payload(program, IrStore::make_atom(atom)));
        if (slot >= ir_slot_count(program)) return Bt::Dynamic;
        Bt got = static_cast<Bt>(slot_bt[slot]);
        U32 frame = nix(program, ir_atom_frame(program, IrStore::make_atom(atom)));
        if (frame >= ncount(program)) return Bt::Dynamic;
        return join_bt(got, static_cast<Bt>(name_bt[frame]));
    }
    if (op == static_cast<U8>(AtomOp::Buf)) {
        U32 buf = static_cast<U32>(ir_atom_payload(program, IrStore::make_atom(atom)));
        if (buf >= ir_buf_count(program)) return Bt::Dynamic;
        if (ir_buf_bt(program, IrStore::make_buf(buf)) == static_cast<U8>(BindTime::Dynamic)) return Bt::Dynamic;
        return Bt::Static;
    }
    return Bt::Dynamic;
}

static Status collect_unit(Program* program, U32 entry, BtaJobs* jobs) noexcept {
    U8* seen = static_cast<U8*>(arena_alloc(program_arena(program), ir_stmt_count(program) + 1u, 1));
    U32* stack = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
    if (seen == nullptr || stack == nullptr) return Status::Full;
    mem_set(seen, 0, ir_stmt_count(program));
    for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) jobs->count[k] = 0;
    U32 sp = 0;
    if (entry != id_none()) stack[sp++] = entry;
    while (sp != 0) {
        U32 pc = stack[--sp];
        if (pc == id_none() || pc >= ir_stmt_count(program) || seen[pc]) continue;
        seen[pc] = 1;
        U8 op = ir_stmt_op(program, IrStore::make_stmt(pc));
        if (op >= static_cast<U8>(StmtOp::Count)) return Status::BadArg;
        jobs->ids[op][jobs->count[op]++] = pc;
        if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
            stack[sp++] = IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc)));
            stack[sp++] = IrStore::stmt(ir_stmt_c_stmt(program, IrStore::make_stmt(pc)));
        } else if (op == static_cast<U8>(StmtOp::Jmp)) {
            stack[sp++] = IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc)));
        } else if (IrStore::stmt(ir_stmt_next(program, IrStore::make_stmt(pc))) != id_none()) {
            stack[sp++] = IrStore::stmt(ir_stmt_next(program, IrStore::make_stmt(pc)));
        }
    }
    return Status::Ok;
}

static Bool kernel_const_let(Program* program, const U32* jobs, U32 count, U8* name_bt, U8* slot_bt) noexcept {
    Bool changed = false;
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Bt got = atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc))));
        if (stmt_has_flag(ir_stmt_flags(program, IrStore::make_stmt(pc)), DemandDynamic)) got = Bt::Dynamic;
        U32 name = nix(program, ir_stmt_dst(program, IrStore::make_stmt(pc)));
        if (name < ncount(program) && static_cast<Bt>(name_bt[name]) == Bt::Static && got == Bt::Dynamic) {
            name_bt[name] = static_cast<U8>(Bt::Dynamic);
            changed = true;
        }
        ir_set_stmt_bt(program, IrStore::make_stmt(pc), got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic));
        (void)slot_bt;
    }
    return changed;
}

static Bool kernel_bin(Program* program, const U32* jobs, U32 count, U8* name_bt, const U8* slot_bt) noexcept {
    Bool changed = false;
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Bt got = join_bt(atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc)))), atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(pc)))));
        if (stmt_has_flag(ir_stmt_flags(program, IrStore::make_stmt(pc)), DemandDynamic)) got = Bt::Dynamic;
        U32 name = nix(program, ir_stmt_dst(program, IrStore::make_stmt(pc)));
        if (name < ncount(program) && static_cast<Bt>(name_bt[name]) != got) {
            if (static_cast<Bt>(name_bt[name]) == Bt::Static || got == Bt::Dynamic) {
                name_bt[name] = static_cast<U8>(got);
                changed = true;
            }
        }
        U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
        if (ir_stmt_bt(program, IrStore::make_stmt(pc)) != static_cast<U8>(BindTime::Dynamic) && ir_stmt_bt(program, IrStore::make_stmt(pc)) != want) {
            ir_set_stmt_bt(program, IrStore::make_stmt(pc), want);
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
        for (U32 a = 0; a < ir_stmt_arg_count(program, IrStore::make_stmt(pc)); ++a) {
            got = join_bt(got, atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_arg_atom(program, IrStore::make_arg(IrStore::arg(ir_stmt_arg_begin(program, IrStore::make_stmt(pc))) + a)))));
        }
        if (stmt_has_flag(ir_stmt_flags(program, IrStore::make_stmt(pc)), DemandDynamic) || stmt_has_flag(ir_stmt_flags(program, IrStore::make_stmt(pc)), FlagGeneralize)) got = Bt::Dynamic;
        U32 name = nix(program, ir_stmt_dst(program, IrStore::make_stmt(pc)));
        if (name < ncount(program) && static_cast<Bt>(name_bt[name]) != Bt::Dynamic && got == Bt::Dynamic) {
            name_bt[name] = static_cast<U8>(Bt::Dynamic);
            changed = true;
        } else if (name < ncount(program) && name_bt[name] != static_cast<U8>(got) && static_cast<Bt>(name_bt[name]) != Bt::Dynamic) {
            name_bt[name] = static_cast<U8>(got);
            changed = true;
        }
        U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
        if (ir_stmt_bt(program, IrStore::make_stmt(pc)) != want) {
            ir_set_stmt_bt(program, IrStore::make_stmt(pc), want);
            changed = true;
        }
    }
    return changed;
}

static U32 buf_of_atom(const Program* program, U32 atom) noexcept {
    if (atom >= ir_atom_count(program) || ir_atom_op(program, IrStore::make_atom(atom)) != static_cast<U8>(AtomOp::Buf)) return id_none();
    U32 buf = static_cast<U32>(ir_atom_payload(program, IrStore::make_atom(atom)));
    return buf < ir_buf_count(program) ? buf : id_none();
}

static Bt buf_bt_of(const Program* program, U32 buf, const U8* live_bt) noexcept {
    if (buf >= ir_buf_count(program)) return Bt::Dynamic;
    if (ir_buf_bt(program, IrStore::make_buf(buf)) == static_cast<U8>(BindTime::Dynamic)) return Bt::Dynamic;
    if (live_bt != nullptr && live_bt[buf] == static_cast<U8>(Bt::Dynamic)) return Bt::Dynamic;
    return Bt::Static;
}

static Bool kernel_load(Program* program, const U32* jobs, U32 count, U8* name_bt, const U8* slot_bt, U8* live_buf) noexcept {
    Bool changed = false;
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Bt got = join_bt(atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc)))), atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(pc)))));
        U32 buf = buf_of_atom(program, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc))));
        if (buf != id_none()) got = join_bt(got, buf_bt_of(program, buf, live_buf));
        // Memory is dynamic unless both address and offset are static and the
        // loaded cell was written by a static store. Conservative: load is dynamic
        // when address or offset is dynamic; otherwise keep the join.
        if (stmt_has_flag(ir_stmt_flags(program, IrStore::make_stmt(pc)), DemandDynamic)) got = Bt::Dynamic;
        if (got == Bt::Dynamic && buf != id_none() && ir_buf_bt(program, IrStore::make_buf(buf)) != static_cast<U8>(BindTime::Static) && live_buf[buf] != static_cast<U8>(Bt::Dynamic)) {
            live_buf[buf] = static_cast<U8>(Bt::Dynamic);
            changed = true;
        }
        U32 name = nix(program, ir_stmt_dst(program, IrStore::make_stmt(pc)));
        if (name < ncount(program) && static_cast<Bt>(name_bt[name]) != Bt::Dynamic && got == Bt::Dynamic) {
            name_bt[name] = static_cast<U8>(Bt::Dynamic);
            changed = true;
        } else if (name < ncount(program) && static_cast<Bt>(name_bt[name]) == Bt::Static && got == Bt::Static) {
        }
        ir_set_stmt_bt(program, IrStore::make_stmt(pc), got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic));
    }
    return changed;
}

static Bool kernel_store(Program* program, const U32* jobs, U32 count, U8* name_bt, U8* slot_bt) noexcept {
    Bool changed = false;
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        U32 slot = IrStore::slot(ir_stmt_slot(program, IrStore::make_stmt(pc)));
        if (slot >= ir_slot_count(program)) continue;
        Bt got = atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc))));
        if (IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(pc))) < ir_atom_count(program)) got = join_bt(got, atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(pc)))));
        if (ir_slot_bt(program, IrStore::make_slot(slot)) == static_cast<U8>(BindTime::Dynamic)) got = Bt::Dynamic;
        if (slot_bt[slot] != static_cast<U8>(got) && static_cast<Bt>(slot_bt[slot]) != Bt::Dynamic) {
            slot_bt[slot] = static_cast<U8>(got);
            changed = true;
        } else if (static_cast<Bt>(slot_bt[slot]) != Bt::Dynamic && got == Bt::Dynamic) {
            slot_bt[slot] = static_cast<U8>(Bt::Dynamic);
            changed = true;
        }
        U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
        if (ir_stmt_bt(program, IrStore::make_stmt(pc)) != want) {
            ir_set_stmt_bt(program, IrStore::make_stmt(pc), want);
            changed = true;
        }
    }
    return changed;
}

static Bool kernel_addr_store(Program* program, const U32* jobs, U32 count, U8* name_bt, const U8* slot_bt, U8* live_buf) noexcept {
    Bool changed = false;
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        U32 buf = buf_of_atom(program, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc))));
        if (buf == id_none()) {
            ir_set_stmt_bt(program, IrStore::make_stmt(pc), static_cast<U8>(BindTime::Dynamic));
            continue;
        }
        Bt got = join_bt(buf_bt_of(program, buf, live_buf), join_bt(atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(pc)))), atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_stmt_c_atom(program, IrStore::make_stmt(pc))))));
        if (stmt_has_flag(ir_stmt_flags(program, IrStore::make_stmt(pc)), DemandDynamic)) got = Bt::Dynamic;
        if (got == Bt::Dynamic && ir_buf_bt(program, IrStore::make_buf(buf)) != static_cast<U8>(BindTime::Static) && live_buf[buf] != static_cast<U8>(Bt::Dynamic)) {
            live_buf[buf] = static_cast<U8>(Bt::Dynamic);
            changed = true;
        }
        U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
        if (ir_stmt_bt(program, IrStore::make_stmt(pc)) != want) {
            ir_set_stmt_bt(program, IrStore::make_stmt(pc), want);
            changed = true;
        }
    }
    return changed;
}

static Bool kernel_buf_op(Program* program, const U32* jobs, U32 count, U8* name_bt, const U8* slot_bt, U8* live_buf, Bool sized) noexcept {
    Bool changed = false;
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        U32 buf = IrStore::buf(ir_stmt_c_buf(program, IrStore::make_stmt(pc)));
        Bt got = buf_bt_of(program, buf, live_buf);
        if (sized) got = join_bt(got, atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc)))));
        if (stmt_has_flag(ir_stmt_flags(program, IrStore::make_stmt(pc)), DemandDynamic)) got = Bt::Dynamic;
        if (got == Bt::Dynamic && buf < ir_buf_count(program) && ir_buf_bt(program, IrStore::make_buf(buf)) != static_cast<U8>(BindTime::Static) && live_buf[buf] != static_cast<U8>(Bt::Dynamic)) {
            live_buf[buf] = static_cast<U8>(Bt::Dynamic);
            changed = true;
        }
        U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
        if (ir_stmt_bt(program, IrStore::make_stmt(pc)) != want) {
            ir_set_stmt_bt(program, IrStore::make_stmt(pc), want);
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
        U32 routine = IrStore::routine(ir_stmt_c_routine(program, IrStore::make_stmt(pc)));
        if (routine < ir_routine_count(program)) got = static_cast<Bt>(routine_bt[routine]);
        for (U32 a = 0; a < ir_stmt_arg_count(program, IrStore::make_stmt(pc)); ++a) {
            got = join_bt(got, atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_arg_atom(program, IrStore::make_arg(IrStore::arg(ir_stmt_arg_begin(program, IrStore::make_stmt(pc))) + a)))));
        }
        if (stmt_has_flag(ir_stmt_flags(program, IrStore::make_stmt(pc)), DemandDynamic)) got = Bt::Dynamic;
        U32 name = nix(program, ir_stmt_dst(program, IrStore::make_stmt(pc)));
        if (name < ncount(program) && static_cast<Bt>(name_bt[name]) != Bt::Dynamic && got == Bt::Dynamic) {
            name_bt[name] = static_cast<U8>(Bt::Dynamic);
            changed = true;
        } else if (name < ncount(program) && static_cast<Bt>(name_bt[name]) != Bt::Dynamic && name_bt[name] != static_cast<U8>(got)) {
            name_bt[name] = static_cast<U8>(got);
            changed = true;
        }
        U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
        if (ir_stmt_bt(program, IrStore::make_stmt(pc)) != want) {
            ir_set_stmt_bt(program, IrStore::make_stmt(pc), want);
            changed = true;
        }
    }
    return changed;
}

static Bool kernel_ctrl(Program* program, const U32* jobs, U32 count, U8* name_bt, const U8* slot_bt, U8* dyn_ctrl) noexcept {
    Bool changed = false;
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        if (atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc)))) == Bt::Dynamic && dyn_ctrl[pc] == 0) {
            dyn_ctrl[pc] = 1;
            changed = true;
        }
        ir_set_stmt_bt(program, IrStore::make_stmt(pc), dyn_ctrl[pc] ? static_cast<U8>(BindTime::Dynamic) : static_cast<U8>(BindTime::Static));
    }
    return changed;
}

static Status check_static_demands(Program* program, const U8* name_bt, const U8* slot_bt, const U8* reachable, ParseError* error) noexcept {
    for (U32 i = 0; i < ir_param_count(program); ++i) {
        if (ir_param_bt(program, IrStore::make_param(i)) != static_cast<U8>(BindTime::Static)) continue;
        U32 name = nix(program, ir_param_name(program, IrStore::make_param(i)));
        if (name < ncount(program) && name_bt[name] != static_cast<U8>(Bt::Static)) {
            bta_error(error, "static annotation expects a constant");
            return Status::Parse;
        }
    }
    for (U32 i = 0; i < ir_slot_count(program); ++i) {
        if (ir_slot_bt(program, IrStore::make_slot(i)) != static_cast<U8>(BindTime::Static)) continue;
        if (slot_bt[i] != static_cast<U8>(Bt::Static)) {
            bta_error(error, "static annotation expects a constant");
            return Status::Parse;
        }
    }
    for (U32 i = 0; i < ir_stmt_count(program); ++i) {
        if (!stmt_has_flag(ir_stmt_flags(program, IrStore::make_stmt(i)), DemandStatic)) continue;
        if (ir_stmt_bt(program, IrStore::make_stmt(i)) != static_cast<U8>(BindTime::Static)) {
            bta_error(error, "static annotation expects a constant");
            return Status::Parse;
        }
    }
    for (U32 b = 0; b < ir_buf_count(program); ++b) {
        if (ir_buf_bt(program, IrStore::make_buf(b)) != static_cast<U8>(BindTime::Static)) continue;
        for (U32 i = 0; i < ir_stmt_count(program); ++i) {
            U8 op = ir_stmt_op(program, IrStore::make_stmt(i));
            Bool uses = false;
            if ((op == static_cast<U8>(StmtOp::BufAlloc) || op == static_cast<U8>(StmtOp::BufFree) || op == static_cast<U8>(StmtOp::BufRealloc)) && IrStore::buf(ir_stmt_c_buf(program, IrStore::make_stmt(i))) == b) uses = true;
            if ((op == static_cast<U8>(StmtOp::Load) || op == static_cast<U8>(StmtOp::AddrStore)) && buf_of_atom(program, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(i)))) == b) uses = true;
            if (reachable != nullptr && !reachable[i]) continue;
            if (uses && ir_stmt_bt(program, IrStore::make_stmt(i)) == static_cast<U8>(BindTime::Dynamic)) {
                bta_error(error, "static annotation expects a constant");
                return Status::Parse;
            }
        }
    }
    (void)name_bt;
    return Status::Ok;
}

static Status lift_dynamic_joins(Program* program, U32 entry, U8* name_bt, U8* stmt_div) noexcept {
    U8* dyn = static_cast<U8*>(arena_alloc(program_arena(program), ir_stmt_count(program) + 1u, 1));
    U32* stack = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
    U32* phi_jobs = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
    if (dyn == nullptr || stack == nullptr || phi_jobs == nullptr) return Status::Full;
    mem_set(dyn, 0, ir_stmt_count(program));
    U32 phi_n = 0;
    U32 sp = 0;
    if (entry != id_none()) stack[sp++] = entry;
    U8* seen = static_cast<U8*>(arena_alloc(program_arena(program), ir_stmt_count(program) + 1u, 1));
    if (seen == nullptr) return Status::Full;
    mem_set(seen, 0, ir_stmt_count(program));
    while (sp != 0) {
        U32 pc = stack[--sp];
        if (pc == id_none() || pc >= ir_stmt_count(program) || seen[pc]) continue;
        seen[pc] = 1;
        U8 op = ir_stmt_op(program, IrStore::make_stmt(pc));
        if (op == static_cast<U8>(StmtOp::Phi)) phi_jobs[phi_n++] = pc;
        Bool here = dyn[pc] || ((op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) && stmt_div[pc] == static_cast<U8>(BindTime::Dynamic));
        if (here) dyn[pc] = 1;
        if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
            if (here) {
                if (IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc))) < ir_stmt_count(program)) dyn[IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc)))] = 1;
                if (IrStore::stmt(ir_stmt_c_stmt(program, IrStore::make_stmt(pc))) < ir_stmt_count(program)) dyn[IrStore::stmt(ir_stmt_c_stmt(program, IrStore::make_stmt(pc)))] = 1;
            }
            stack[sp++] = IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc)));
            stack[sp++] = IrStore::stmt(ir_stmt_c_stmt(program, IrStore::make_stmt(pc)));
        } else if (op == static_cast<U8>(StmtOp::Jmp)) {
            if (here && IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc))) < ir_stmt_count(program)) dyn[IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc)))] = 1;
            stack[sp++] = IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc)));
        } else if (IrStore::stmt(ir_stmt_next(program, IrStore::make_stmt(pc))) != id_none()) {
            if (here) dyn[IrStore::stmt(ir_stmt_next(program, IrStore::make_stmt(pc)))] = 1;
            stack[sp++] = IrStore::stmt(ir_stmt_next(program, IrStore::make_stmt(pc)));
        }
    }
    for (U32 pass = 0; pass < ir_stmt_count(program) + 2u; ++pass) {
        Bool changed = false;
        mem_set(seen, 0, ir_stmt_count(program));
        sp = 0;
        if (entry != id_none()) stack[sp++] = entry;
        while (sp != 0) {
            U32 pc = stack[--sp];
            if (pc == id_none() || pc >= ir_stmt_count(program) || seen[pc]) continue;
            seen[pc] = 1;
            U8 op = ir_stmt_op(program, IrStore::make_stmt(pc));
            Bool here = dyn[pc] != 0;
            if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
                if (here || stmt_div[pc] == static_cast<U8>(BindTime::Dynamic)) {
                    if (IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc))) < ir_stmt_count(program) && !dyn[IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc)))]) {
                        dyn[IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc)))] = 1;
                        changed = true;
                    }
                    if (IrStore::stmt(ir_stmt_c_stmt(program, IrStore::make_stmt(pc))) < ir_stmt_count(program) && !dyn[IrStore::stmt(ir_stmt_c_stmt(program, IrStore::make_stmt(pc)))]) {
                        dyn[IrStore::stmt(ir_stmt_c_stmt(program, IrStore::make_stmt(pc)))] = 1;
                        changed = true;
                    }
                }
                stack[sp++] = IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc)));
                stack[sp++] = IrStore::stmt(ir_stmt_c_stmt(program, IrStore::make_stmt(pc)));
            } else if (op == static_cast<U8>(StmtOp::Jmp)) {
                if (here && IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc))) < ir_stmt_count(program) && !dyn[IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc)))]) {
                    dyn[IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc)))] = 1;
                    changed = true;
                }
                stack[sp++] = IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc)));
            } else if (IrStore::stmt(ir_stmt_next(program, IrStore::make_stmt(pc))) != id_none()) {
                if (here && !dyn[IrStore::stmt(ir_stmt_next(program, IrStore::make_stmt(pc)))]) {
                    dyn[IrStore::stmt(ir_stmt_next(program, IrStore::make_stmt(pc)))] = 1;
                    changed = true;
                }
                stack[sp++] = IrStore::stmt(ir_stmt_next(program, IrStore::make_stmt(pc)));
            }
        }
        if (!changed) break;
    }
    for (U32 i = 0; i < phi_n; ++i) {
        U32 pc = phi_jobs[i];
        if (!dyn[pc]) continue;
        stmt_div[pc] = static_cast<U8>(BindTime::Dynamic);
        U32 name = nix(program, ir_stmt_dst(program, IrStore::make_stmt(pc)));
        if (name < ncount(program)) name_bt[name] = static_cast<U8>(Bt::Dynamic);
    }
    return Status::Ok;
}

static Status analyze_unit(Program* program, U32 entry, U32 param_begin, U32 param_count, const U8* param_eff, U8* name_bt, U8* slot_bt, U8* routine_bt, U32 routine, U8* live_buf, ParseError* error) noexcept {
    for (U32 n = 0; n < ncount(program); ++n) name_bt[n] = static_cast<U8>(Bt::Static);
    for (U32 i = 0; i < ir_stmt_count(program); ++i) {
        if (ir_stmt_op(program, IrStore::make_stmt(i)) != static_cast<U8>(StmtOp::Phi) || !stmt_has_flag(ir_stmt_flags(program, IrStore::make_stmt(i)), FlagGeneralize)) continue;
        U32 name = nix(program, ir_stmt_dst(program, IrStore::make_stmt(i)));
        if (name < ncount(program)) name_bt[name] = static_cast<U8>(Bt::Dynamic);
    }
    for (U32 i = 0; i < param_count; ++i) {
        U32 at = param_begin + i;
        U32 name = nix(program, ir_param_name(program, IrStore::make_param(at)));
        if (name >= ncount(program)) continue;
        if (param_eff[at] == static_cast<U8>(BindTime::Static)) name_bt[name] = static_cast<U8>(Bt::Static);
        else name_bt[name] = static_cast<U8>(Bt::Dynamic);
    }
    BtaJobs jobs{};
    for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
        jobs.ids[k] = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
        if (jobs.ids[k] == nullptr) return Status::Full;
    }
    Status collected = collect_unit(program, entry, &jobs);
    if (collected != Status::Ok) return collected;
    U8* unit_reach = static_cast<U8*>(arena_alloc(program_arena(program), ir_stmt_count(program) + 1u, 1));
    if (unit_reach == nullptr) return Status::Full;
    mem_set(unit_reach, 0, ir_stmt_count(program));
    for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
        for (U32 j = 0; j < jobs.count[k]; ++j) unit_reach[jobs.ids[k][j]] = 1;
    }
    U8* dyn_ctrl = static_cast<U8*>(arena_alloc(program_arena(program), ir_stmt_count(program) + 1u, 1));
    if (dyn_ctrl == nullptr) return Status::Full;
    mem_set(dyn_ctrl, 0, ir_stmt_count(program));
    U8* demand = static_cast<U8*>(arena_alloc(program_arena(program), ir_stmt_count(program) + 1u, 1));
    if (demand == nullptr) return Status::Full;
    for (U32 i = 0; i < ir_stmt_count(program); ++i) demand[i] = stmt_has_flag(ir_stmt_flags(program, IrStore::make_stmt(i)), DemandDynamic) ? static_cast<U8>(BindTime::Dynamic) : (stmt_has_flag(ir_stmt_flags(program, IrStore::make_stmt(i)), DemandStatic) ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Infer));

    for (U32 iter = 0; iter < ir_stmt_count(program) + ncount(program) + 4u; ++iter) {
        Bool changed = false;
        if (jobs.count[static_cast<U32>(StmtOp::Let)]) changed = kernel_const_let(program, jobs.ids[static_cast<U32>(StmtOp::Let)], jobs.count[static_cast<U32>(StmtOp::Let)], name_bt, slot_bt) || changed;
        for (U32 op = 0; op < static_cast<U32>(StmtOp::Count); ++op) {
            if (!stmt_is_bin(static_cast<U8>(op)) && !stmt_is_unary(static_cast<U8>(op)) && !stmt_is_cast(static_cast<U8>(op)) && !stmt_is_sizeof(static_cast<U8>(op)) && !stmt_is_comma(static_cast<U8>(op)) && op != static_cast<U32>(StmtOp::Select)) continue;
            if (jobs.count[op] == 0) continue;
            for (U32 i = 0; i < jobs.count[op]; ++i) {
                U32 pc = jobs.ids[op][i];
                Bt got = IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc))) == id_none() ? Bt::Static : atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc))));
                if (stmt_is_bin(static_cast<U8>(op)) || stmt_is_comma(static_cast<U8>(op)) || op == static_cast<U32>(StmtOp::Select)) got = join_bt(got, atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(pc)))));
                if (op == static_cast<U32>(StmtOp::Select)) got = join_bt(got, atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_stmt_c_atom(program, IrStore::make_stmt(pc)))));
                if (stmt_is_sizeof(static_cast<U8>(op))) got = Bt::Static;
                if (stmt_has_flag(ir_stmt_flags(program, IrStore::make_stmt(pc)), DemandDynamic)) got = Bt::Dynamic;
                U32 name = nix(program, ir_stmt_dst(program, IrStore::make_stmt(pc)));
                if (name < ncount(program) && name_bt[name] != static_cast<U8>(got)) {
                    name_bt[name] = static_cast<U8>(got);
                    changed = true;
                }
                U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
                if (ir_stmt_bt(program, IrStore::make_stmt(pc)) != want) {
                    ir_set_stmt_bt(program, IrStore::make_stmt(pc), want);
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
                U32 name = nix(program, ir_stmt_dst(program, IrStore::make_stmt(pc)));
                if (name < ncount(program) && name_bt[name] != static_cast<U8>(Bt::Static)) {
                    name_bt[name] = static_cast<U8>(Bt::Static);
                    changed = true;
                }
                ir_set_stmt_bt(program, IrStore::make_stmt(pc), static_cast<U8>(BindTime::Static));
            }
        }
        if (jobs.count[static_cast<U32>(StmtOp::Label)]) {
            for (U32 i = 0; i < jobs.count[static_cast<U32>(StmtOp::Label)]; ++i) ir_set_stmt_bt(program, IrStore::make_stmt(jobs.ids[static_cast<U32>(StmtOp::Label)][i]), static_cast<U8>(BindTime::Static));
        }
        if (jobs.count[static_cast<U32>(StmtOp::Jmp)]) {
            for (U32 i = 0; i < jobs.count[static_cast<U32>(StmtOp::Jmp)]; ++i) ir_set_stmt_bt(program, IrStore::make_stmt(jobs.ids[static_cast<U32>(StmtOp::Jmp)][i]), static_cast<U8>(BindTime::Static));
        }
        if (jobs.count[static_cast<U32>(StmtOp::Frame)]) {
            for (U32 i = 0; i < jobs.count[static_cast<U32>(StmtOp::Frame)]; ++i) ir_set_stmt_bt(program, IrStore::make_stmt(jobs.ids[static_cast<U32>(StmtOp::Frame)][i]), static_cast<U8>(BindTime::Static));
        }
        if (jobs.count[static_cast<U32>(StmtOp::Halt)]) {
            for (U32 i = 0; i < jobs.count[static_cast<U32>(StmtOp::Halt)]; ++i) {
                U32 pc = jobs.ids[static_cast<U32>(StmtOp::Halt)][i];
                ir_set_stmt_bt(program, IrStore::make_stmt(pc), atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc)))) == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic));
            }
        }
        if (jobs.count[static_cast<U32>(StmtOp::Return)]) {
            for (U32 i = 0; i < jobs.count[static_cast<U32>(StmtOp::Return)]; ++i) {
                U32 pc = jobs.ids[static_cast<U32>(StmtOp::Return)][i];
                ir_set_stmt_bt(program, IrStore::make_stmt(pc), atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc)))) == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic));
            }
        }
        if (jobs.count[static_cast<U32>(StmtOp::Tail)]) {
            for (U32 i = 0; i < jobs.count[static_cast<U32>(StmtOp::Tail)]; ++i) {
                U32 pc = jobs.ids[static_cast<U32>(StmtOp::Tail)][i];
                Bt got = Bt::Static;
                for (U32 a = 0; a < ir_stmt_arg_count(program, IrStore::make_stmt(pc)); ++a) got = join_bt(got, atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_arg_atom(program, IrStore::make_arg(IrStore::arg(ir_stmt_arg_begin(program, IrStore::make_stmt(pc))) + a)))));
                ir_set_stmt_bt(program, IrStore::make_stmt(pc), got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic));
            }
        }
        if (jobs.count[static_cast<U32>(StmtOp::TailFrame)]) {
            for (U32 i = 0; i < jobs.count[static_cast<U32>(StmtOp::TailFrame)]; ++i) {
                U32 pc = jobs.ids[static_cast<U32>(StmtOp::TailFrame)][i];
                Bt got = atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc))));
                for (U32 a = 0; a < ir_stmt_arg_count(program, IrStore::make_stmt(pc)); ++a) got = join_bt(got, atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_arg_atom(program, IrStore::make_arg(IrStore::arg(ir_stmt_arg_begin(program, IrStore::make_stmt(pc))) + a)))));
                ir_set_stmt_bt(program, IrStore::make_stmt(pc), got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic));
            }
        }
        if (!changed) break;
    }

    for (U32 i = 0; i < ir_stmt_count(program); ++i) {
        if (demand[i] != static_cast<U8>(BindTime::Static)) continue;
        U32 name = nix(program, ir_stmt_dst(program, IrStore::make_stmt(i)));
        if (name < ncount(program) && name_bt[name] != static_cast<U8>(Bt::Static)) {
            bta_error(error, "static annotation expects a constant");
            return Status::Parse;
        }
    }
    if (routine < ir_routine_count(program)) {
        Bt result = Bt::Static;
        for (U32 i = 0; i < jobs.count[static_cast<U32>(StmtOp::Return)]; ++i) {
            U32 pc = jobs.ids[static_cast<U32>(StmtOp::Return)][i];
            result = join_bt(result, atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc)))));
        }
        if (routine_bt[routine] != static_cast<U8>(result)) routine_bt[routine] = static_cast<U8>(result);
    }
    Status lifted = lift_dynamic_joins(program, entry, name_bt, program_stmt_bt_col(program));
    if (lifted != Status::Ok) return lifted;
    return check_static_demands(program, name_bt, slot_bt, unit_reach, error);
}

static Status join_call_jobs(Program* program, const U32* jobs, U32 count, U8* name_bt, const U8* slot_bt, U8* param_eff, ParseError* error) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        if (IrStore::routine(ir_stmt_c_routine(program, IrStore::make_stmt(pc))) >= ir_routine_count(program)) continue;
        U32 callee = IrStore::routine(ir_stmt_c_routine(program, IrStore::make_stmt(pc)));
        for (U32 a = 0; a < ir_stmt_arg_count(program, IrStore::make_stmt(pc)) && a < ir_routine_param_count(program, IrStore::make_routine(callee)); ++a) {
            Bt arg = atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_arg_atom(program, IrStore::make_arg(IrStore::arg(ir_stmt_arg_begin(program, IrStore::make_stmt(pc))) + a))));
            U32 at = IrStore::param(ir_routine_param_begin(program, IrStore::make_routine(callee))) + a;
            if (ir_param_bt(program, IrStore::make_param(at)) == static_cast<U8>(BindTime::Dynamic)) continue;
            if (arg == Bt::Dynamic && ir_param_bt(program, IrStore::make_param(at)) == static_cast<U8>(BindTime::Static)) {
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
        if (IrStore::sprite(ir_stmt_c_sprite(program, IrStore::make_stmt(pc))) >= ir_sprite_count(program)) continue;
        U32 callee = IrStore::sprite(ir_stmt_c_sprite(program, IrStore::make_stmt(pc)));
        for (U32 a = 0; a < ir_stmt_arg_count(program, IrStore::make_stmt(pc)) && a < ir_sprite_param_count(program, IrStore::make_sprite(callee)); ++a) {
            Bt arg = atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_arg_atom(program, IrStore::make_arg(IrStore::arg(ir_stmt_arg_begin(program, IrStore::make_stmt(pc))) + a))));
            U32 at = IrStore::param(ir_sprite_param_begin(program, IrStore::make_sprite(callee))) + a;
            if (ir_param_bt(program, IrStore::make_param(at)) == static_cast<U8>(BindTime::Dynamic)) continue;
            if (arg == Bt::Dynamic && ir_param_bt(program, IrStore::make_param(at)) == static_cast<U8>(BindTime::Static)) {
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
        jobs.ids[k] = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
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
    if (atom >= ir_atom_count(program)) return false;
    U8 op = ir_atom_op(program, IrStore::make_atom(atom));
    if (op == static_cast<U8>(AtomOp::Int) || op == static_cast<U8>(AtomOp::Bool)) return true;
    if (op != static_cast<U8>(AtomOp::Local) || name_bt == nullptr) return false;
    U32 name = nix(program, ir_atom_name(program, IrStore::make_atom(atom)));
    if (name >= ncount(program) || name_bt[name] != static_cast<U8>(Bt::Static)) return false;
    for (U32 i = 0; i < ir_stmt_count(program); ++i) {
        if (nix(program, ir_stmt_dst(program, IrStore::make_stmt(i))) != name) continue;
        U8 sop = ir_stmt_op(program, IrStore::make_stmt(i));
        if (sop == static_cast<U8>(StmtOp::Phi) || sop == static_cast<U8>(StmtOp::Add) || sop == static_cast<U8>(StmtOp::Sub) || sop == static_cast<U8>(StmtOp::Mul) || sop == static_cast<U8>(StmtOp::Shl)) return false;
    }
    return true;
}

static Bool atom_is_name(const Program* program, U32 atom, U32 name) noexcept {
    return atom < ir_atom_count(program) && ir_atom_op(program, IrStore::make_atom(atom)) == static_cast<U8>(AtomOp::Local) && nix(program, ir_atom_name(program, IrStore::make_atom(atom))) == name;
}

static Bool cfg_reaches(const Program* program, U32 start, U32 header, U32 sprite, Bool* loops, Bool* exits) noexcept {
    U8* seen = static_cast<U8*>(arena_alloc(program_arena(program), ir_stmt_count(program) + 1u, 1));
    U32* stack = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
    if (seen == nullptr || stack == nullptr) return false;
    mem_set(seen, 0, ir_stmt_count(program));
    U32 sp = 0;
    if (start < ir_stmt_count(program)) stack[sp++] = start;
    *loops = false;
    *exits = false;
    while (sp != 0) {
        U32 pc = stack[--sp];
        if (pc >= ir_stmt_count(program) || seen[pc]) continue;
        seen[pc] = 1;
        if (pc == header) {
            *loops = true;
            continue;
        }
        U8 op = ir_stmt_op(program, IrStore::make_stmt(pc));
        if (op == static_cast<U8>(StmtOp::Halt) || op == static_cast<U8>(StmtOp::Return)) {
            *exits = true;
            continue;
        }
        if (op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame)) {
            if (op == static_cast<U8>(StmtOp::Tail) && IrStore::sprite(ir_stmt_c_sprite(program, IrStore::make_stmt(pc))) == sprite) *loops = true;
            else *exits = true;
            continue;
        }
        if (op == static_cast<U8>(StmtOp::Jmp) && IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc))) < ir_stmt_count(program)) stack[sp++] = IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc)));
        else if (op == static_cast<U8>(StmtOp::Br) || op == static_cast<U8>(StmtOp::If)) {
            if (IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc))) < ir_stmt_count(program)) stack[sp++] = IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc)));
            if (IrStore::stmt(ir_stmt_c_stmt(program, IrStore::make_stmt(pc))) < ir_stmt_count(program)) stack[sp++] = IrStore::stmt(ir_stmt_c_stmt(program, IrStore::make_stmt(pc)));
        } else if (IrStore::stmt(ir_stmt_next(program, IrStore::make_stmt(pc))) != id_none()) stack[sp++] = IrStore::stmt(ir_stmt_next(program, IrStore::make_stmt(pc)));
    }
    return true;
}

static Bool branch_controls_loop_exit(const Program* program, U32 branch, U32 header, U32 sprite) noexcept {
    Bool then_loops = false;
    Bool then_exits = false;
    Bool else_loops = false;
    Bool else_exits = false;
    if (!cfg_reaches(program, IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(branch))), header, sprite, &then_loops, &then_exits)) return false;
    if (!cfg_reaches(program, IrStore::stmt(ir_stmt_c_stmt(program, IrStore::make_stmt(branch))), header, sprite, &else_loops, &else_exits)) return false;
    Bool then_pure = then_exits && !then_loops;
    Bool else_pure = else_exits && !else_loops;
    return (then_pure && else_loops) || (else_pure && then_loops);
}

static U32 phi_loop_header(const Program* program, U32 phi_pc) noexcept {
    for (U32 pc = 0; pc < ir_stmt_count(program); ++pc) {
        if (ir_stmt_op(program, IrStore::make_stmt(pc)) != static_cast<U8>(StmtOp::Label)) continue;
        U32 at = IrStore::stmt(ir_stmt_next(program, IrStore::make_stmt(pc)));
        while (at < ir_stmt_count(program) && ir_stmt_op(program, IrStore::make_stmt(at)) == static_cast<U8>(StmtOp::Phi)) {
            if (at == phi_pc) return pc;
            at = IrStore::stmt(ir_stmt_next(program, IrStore::make_stmt(at)));
        }
    }
    return phi_pc;
}

static U32 sprite_of_header(const Program* program, U32 header) noexcept {
    for (U32 s = 0; s < ir_sprite_count(program); ++s) {
        Bool loops = false;
        Bool exits = false;
        if (cfg_reaches(program, IrStore::stmt(ir_sprite_entry(program, IrStore::make_sprite(s))), header, s, &loops, &exits) && (loops || IrStore::stmt(ir_sprite_entry(program, IrStore::make_sprite(s))) == header)) return s;
    }
    return id_none();
}

static Bool name_controls_exit(const Program* program, U32 name, U32 header, U32 sprite) noexcept {
    U8* seen = static_cast<U8*>(arena_alloc(program_arena(program), ncount(program) + 1u, 1));
    U32* stack = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ncount(program) + 1u), 4));
    if (seen == nullptr || stack == nullptr || name >= ncount(program)) return false;
    mem_set(seen, 0, ncount(program));
    U32 sp = 0;
    stack[sp++] = name;
    seen[name] = 1;
    while (sp != 0) {
        U32 cur = stack[--sp];
        for (U32 i = 0; i < ir_stmt_count(program); ++i) {
            U8 op = ir_stmt_op(program, IrStore::make_stmt(i));
            if ((op == static_cast<U8>(StmtOp::Br) || op == static_cast<U8>(StmtOp::If)) && atom_is_name(program, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(i))), cur) && branch_controls_loop_exit(program, i, header, sprite)) return true;
            if (op != static_cast<U8>(StmtOp::Let) || !atom_is_name(program, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(i))), cur)) continue;
            U32 dst = nix(program, ir_stmt_dst(program, IrStore::make_stmt(i)));
            if (dst < ncount(program) && !seen[dst]) {
                seen[dst] = 1;
                stack[sp++] = dst;
            }
        }
    }
    return false;
}

static Bool phi_controls_exit(const Program* program, U32 phi_pc, const U8* name_bt) noexcept {
    U32 dst = nix(program, ir_stmt_dst(program, IrStore::make_stmt(phi_pc)));
    U32 header = phi_loop_header(program, phi_pc);
    U32 sprite = sprite_of_header(program, header);
    for (U32 c = 0; c < ir_stmt_count(program); ++c) {
        U8 cop = ir_stmt_op(program, IrStore::make_stmt(c));
        if (cop != static_cast<U8>(StmtOp::Eq) && cop != static_cast<U8>(StmtOp::Ne) && cop != static_cast<U8>(StmtOp::Lt) && cop != static_cast<U8>(StmtOp::Gt) && cop != static_cast<U8>(StmtOp::Le) && cop != static_cast<U8>(StmtOp::Ge)) continue;
        Bool left_phi = atom_is_name(program, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(c))), dst);
        Bool right_phi = atom_is_name(program, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(c))), dst);
        if (!((left_phi && atom_is_static_bound(program, name_bt, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(c))))) || (right_phi && atom_is_static_bound(program, name_bt, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(c))))))) continue;
        if (name_controls_exit(program, nix(program, ir_stmt_dst(program, IrStore::make_stmt(c))), header, sprite)) return true;
    }
    return false;
}

static Bool phi_same_preds(const Program* program, U32 a, U32 b) noexcept {
    if (ir_stmt_arg_count(program, IrStore::make_stmt(a)) == 0 || ir_stmt_arg_count(program, IrStore::make_stmt(a)) != ir_stmt_arg_count(program, IrStore::make_stmt(b))) return false;
    for (U32 i = 0; i < ir_stmt_arg_count(program, IrStore::make_stmt(a)); ++i) {
        U32 pred = IrStore::stmt(ir_arg_pred(program, IrStore::make_arg(IrStore::arg(ir_stmt_arg_begin(program, IrStore::make_stmt(a))) + i)));
        Bool found = false;
        for (U32 j = 0; j < ir_stmt_arg_count(program, IrStore::make_stmt(b)); ++j) {
            if (IrStore::stmt(ir_arg_pred(program, IrStore::make_arg(IrStore::arg(ir_stmt_arg_begin(program, IrStore::make_stmt(b))) + j))) == pred) found = true;
        }
        if (!found) return false;
    }
    return true;
}

static Status mark_finite_and_dead(Program* program, const U8* reachable, U8* name_bt, U8* stmt_div) noexcept {
    U8* live_name = static_cast<U8*>(arena_alloc(program_arena(program), ncount(program) + 1u, 1));
    U32* phi_jobs = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
    U32* grow_jobs = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
    U32* cmp_jobs = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
    U8* phi_grows = static_cast<U8*>(arena_alloc(program_arena(program), ir_stmt_count(program) + 1u, 1));
    U8* phi_bounded = static_cast<U8*>(arena_alloc(program_arena(program), ir_stmt_count(program) + 1u, 1));
    if (live_name == nullptr || phi_jobs == nullptr || grow_jobs == nullptr || cmp_jobs == nullptr || phi_grows == nullptr || phi_bounded == nullptr) return Status::Full;
    mem_set(live_name, 0, ncount(program));
    U32 phi_n = 0;
    U32 grow_n = 0;
    U32 cmp_n = 0;
    for (U32 i = 0; i < ir_stmt_count(program); ++i) {
        if (!reachable[i]) continue;
        U8 op = ir_stmt_op(program, IrStore::make_stmt(i));
        if (op == static_cast<U8>(StmtOp::Phi)) phi_jobs[phi_n++] = i;
        if (op == static_cast<U8>(StmtOp::Add) || op == static_cast<U8>(StmtOp::Sub)) grow_jobs[grow_n++] = i;
        if (op == static_cast<U8>(StmtOp::Eq) || op == static_cast<U8>(StmtOp::Ne) || op == static_cast<U8>(StmtOp::Lt) || op == static_cast<U8>(StmtOp::Gt) || op == static_cast<U8>(StmtOp::Le) || op == static_cast<U8>(StmtOp::Ge)) cmp_jobs[cmp_n++] = i;
        if (nix(program, ir_stmt_dst(program, IrStore::make_stmt(i))) != id_none() && op != static_cast<U8>(StmtOp::Store) && op != static_cast<U8>(StmtOp::Label)) live_name[nix(program, ir_stmt_dst(program, IrStore::make_stmt(i)))] = 1;
        if (IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(i))) < ir_atom_count(program) && ir_atom_op(program, IrStore::make_atom(IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(i))))) == static_cast<U8>(AtomOp::Local)) {
            U32 name = nix(program, ir_atom_name(program, IrStore::make_atom(IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(i))))));
            if (name < ncount(program)) live_name[name] = 1;
        }
        if (IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(i))) < ir_atom_count(program) && ir_atom_op(program, IrStore::make_atom(IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(i))))) == static_cast<U8>(AtomOp::Local)) {
            U32 name = nix(program, ir_atom_name(program, IrStore::make_atom(IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(i))))));
            if (name < ncount(program)) live_name[name] = 1;
        }
        for (U32 a = 0; a < ir_stmt_arg_count(program, IrStore::make_stmt(i)); ++a) {
            U32 atom = IrStore::atom(ir_arg_atom(program, IrStore::make_arg(IrStore::arg(ir_stmt_arg_begin(program, IrStore::make_stmt(i))) + a)));
            if (atom < ir_atom_count(program) && ir_atom_op(program, IrStore::make_atom(atom)) == static_cast<U8>(AtomOp::Local)) {
                U32 name = nix(program, ir_atom_name(program, IrStore::make_atom(atom)));
                if (name < ncount(program)) live_name[name] = 1;
            }
        }
    }
    for (U32 i = 0; i < ir_param_count(program); ++i) {
        U32 name = nix(program, ir_param_name(program, IrStore::make_param(i)));
        if (name < ncount(program)) live_name[name] = 1;
    }
    for (U32 n = 0; n < ncount(program); ++n) {
        if (!live_name[n]) name_bt[n] = static_cast<U8>(Bt::Dynamic);
    }
    for (U32 p = 0; p < phi_n; ++p) {
        U32 pc = phi_jobs[p];
        U32 dst = nix(program, ir_stmt_dst(program, IrStore::make_stmt(pc)));
        Bool grows = false;
        Bool bounded = false;
        for (U32 g = 0; g < grow_n; ++g) {
            U32 d = grow_jobs[g];
            if (atom_is_name(program, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(d))), dst) || atom_is_name(program, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(d))), dst)) grows = true;
        }
        for (U32 c = 0; c < cmp_n; ++c) {
            U32 d = cmp_jobs[c];
            Bool left_phi = atom_is_name(program, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(d))), dst);
            Bool right_phi = atom_is_name(program, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(d))), dst);
            if (((left_phi && atom_is_static_bound(program, name_bt, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(d))))) || (right_phi && atom_is_static_bound(program, name_bt, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(d)))))) && phi_controls_exit(program, pc, name_bt)) bounded = true;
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
        U32 dst = nix(program, ir_stmt_dst(program, IrStore::make_stmt(pc)));
        stmt_div[pc] = static_cast<U8>(BindTime::Dynamic);
        ir_or_stmt_flags(program, IrStore::make_stmt(pc), FlagGeneralize | FlagDynamic);
        if (dst < ncount(program)) name_bt[dst] = static_cast<U8>(Bt::Dynamic);
    }
    return Status::Ok;
}

static Bool name_in_atom(const Program* program, U32 atom, const U8* dep) noexcept {
    if (atom >= ir_atom_count(program) || ir_atom_op(program, IrStore::make_atom(atom)) != static_cast<U8>(AtomOp::Local)) return false;
    U32 name = nix(program, ir_atom_name(program, IrStore::make_atom(atom)));
    return name < ncount(program) && dep[name] != 0;
}

static Status mark_growing_params(Program* program, const U8* reach_sprite, U8* param_div, U8* name_bt, U8* stmt_div) noexcept {
    U8* dep = static_cast<U8*>(arena_alloc(program_arena(program), ncount(program) + 1u, 1));
    if (dep == nullptr) return Status::Full;
    for (U32 s = 0; s < ir_sprite_count(program); ++s) {
        if (reach_sprite != nullptr && !reach_sprite[s]) continue;
        BtaJobs jobs{};
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            jobs.ids[k] = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
            if (jobs.ids[k] == nullptr) return Status::Full;
        }
        if (collect_unit(program, IrStore::stmt(ir_sprite_entry(program, IrStore::make_sprite(s))), &jobs) != Status::Ok) return Status::Full;
        for (U32 p = 1; p < ir_sprite_param_count(program, IrStore::make_sprite(s)); ++p) {
            U32 at = IrStore::param(ir_sprite_param_begin(program, IrStore::make_sprite(s))) + p;
            if (param_div[at] != static_cast<U8>(BindTime::Static)) continue;
            U32 pname = nix(program, ir_param_name(program, IrStore::make_param(at)));
            if (pname >= ncount(program)) continue;
            mem_set(dep, 0, ncount(program));
            dep[pname] = 1;
            for (U32 iter = 0; iter < ncount(program) + 1u; ++iter) {
                Bool grew_dep = false;
                for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
                    for (U32 j = 0; j < jobs.count[k]; ++j) {
                        U32 pc = jobs.ids[k][j];
                        U8 op = ir_stmt_op(program, IrStore::make_stmt(pc));
                        if (op == static_cast<U8>(StmtOp::Store) || op == static_cast<U8>(StmtOp::Label)) continue;
                        U32 dst = nix(program, ir_stmt_dst(program, IrStore::make_stmt(pc)));
                        if (dst >= ncount(program) || dep[dst]) continue;
                        Bool hit = name_in_atom(program, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc))), dep) || name_in_atom(program, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(pc))), dep);
                        if (op == static_cast<U8>(StmtOp::Phi) || op == static_cast<U8>(StmtOp::Call)) {
                            for (U32 a = 0; a < ir_stmt_arg_count(program, IrStore::make_stmt(pc)); ++a) {
                                if (name_in_atom(program, IrStore::atom(ir_arg_atom(program, IrStore::make_arg(IrStore::arg(ir_stmt_arg_begin(program, IrStore::make_stmt(pc))) + a))), dep)) hit = true;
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
                if (name_in_atom(program, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc))), dep) || name_in_atom(program, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(pc))), dep)) grows = true;
            }
            for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Sub)]; ++j) {
                U32 pc = jobs.ids[static_cast<U32>(StmtOp::Sub)][j];
                if (name_in_atom(program, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc))), dep) || name_in_atom(program, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(pc))), dep)) grows = true;
            }
            for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Mul)]; ++j) {
                U32 pc = jobs.ids[static_cast<U32>(StmtOp::Mul)][j];
                if (name_in_atom(program, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc))), dep) || name_in_atom(program, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(pc))), dep)) {
                    grows = true;
                    mul_grows = true;
                }
            }
            for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Shl)]; ++j) {
                U32 pc = jobs.ids[static_cast<U32>(StmtOp::Shl)][j];
                if (name_in_atom(program, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc))), dep) || name_in_atom(program, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(pc))), dep)) {
                    grows = true;
                    mul_grows = true;
                }
            }
            for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
                U8 op = static_cast<U8>(k);
                if (op != static_cast<U8>(StmtOp::Eq) && op != static_cast<U8>(StmtOp::Ne) && op != static_cast<U8>(StmtOp::Lt) && op != static_cast<U8>(StmtOp::Gt) && op != static_cast<U8>(StmtOp::Le) && op != static_cast<U8>(StmtOp::Ge)) continue;
                for (U32 j = 0; j < jobs.count[k]; ++j) {
                    U32 pc = jobs.ids[k][j];
                    Bool left = name_in_atom(program, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc))), dep);
                    Bool right = name_in_atom(program, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(pc))), dep);
                    if (((left && atom_is_static_bound(program, name_bt, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(pc))))) || (right && atom_is_static_bound(program, name_bt, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc)))))) && name_controls_exit(program, nix(program, ir_stmt_dst(program, IrStore::make_stmt(pc))), IrStore::stmt(ir_sprite_entry(program, IrStore::make_sprite(s))), s)) bounded = true;
                }
            }
            for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Tail)]; ++j) {
                U32 pc = jobs.ids[static_cast<U32>(StmtOp::Tail)][j];
                if (IrStore::sprite(ir_stmt_c_sprite(program, IrStore::make_stmt(pc))) != s) continue;
                if (p < ir_stmt_arg_count(program, IrStore::make_stmt(pc)) && name_in_atom(program, IrStore::atom(ir_arg_atom(program, IrStore::make_arg(IrStore::arg(ir_stmt_arg_begin(program, IrStore::make_stmt(pc))) + p))), dep)) self_tail = true;
            }
            if (mul_grows) bounded = false;
            if (grows && self_tail && !bounded) {
                param_div[at] = static_cast<U8>(BindTime::Dynamic);
                if (name_bt != nullptr) name_bt[pname] = static_cast<U8>(Bt::Dynamic);
                for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Tail)]; ++j) {
                    U32 pc = jobs.ids[static_cast<U32>(StmtOp::Tail)][j];
                    if (IrStore::sprite(ir_stmt_c_sprite(program, IrStore::make_stmt(pc))) != s) continue;
                    ir_or_stmt_flags(program, IrStore::make_stmt(pc), FlagGeneralize);
                    if (stmt_div != nullptr) stmt_div[pc] = static_cast<U8>(BindTime::Dynamic);
                }
            }
        }
    }
    return Status::Ok;
}

static Bool routine_is_recursive(Program* program, U32 routine) noexcept {
    if (routine >= ir_routine_count(program)) return false;
    U8* seen = static_cast<U8*>(arena_alloc(program_arena(program), ir_routine_count(program) + 1u, 1));
    U32* work = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_routine_count(program) + 1u), 4));
    if (seen == nullptr || work == nullptr) return true;
    mem_set(seen, 0, ir_routine_count(program));
    U32 n = 0;
    work[n++] = routine;
    while (n != 0) {
        U32 r = work[--n];
        if (r >= ir_routine_count(program) || seen[r]) continue;
        seen[r] = 1;
        BtaJobs jobs{};
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            jobs.ids[k] = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
            if (jobs.ids[k] == nullptr) return true;
        }
        if (collect_unit(program, IrStore::stmt(ir_routine_entry(program, IrStore::make_routine(r))), &jobs) != Status::Ok) return true;
        for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Call)]; ++j) {
            U32 callee = IrStore::routine(ir_stmt_c_routine(program, IrStore::make_stmt(jobs.ids[static_cast<U32>(StmtOp::Call)][j])));
            if (callee == routine) return true;
            if (callee < ir_routine_count(program) && !seen[callee] && n < ir_routine_count(program)) work[n++] = callee;
        }
    }
    return false;
}

static Void stamp_call_flags(Program* program, U8* stmt_div, U8* name_bt) noexcept {
    U8* recursive_routine = static_cast<U8*>(arena_alloc(program_arena(program), ir_routine_count(program) + 1u, 1));
    if (recursive_routine != nullptr) {
        mem_set(recursive_routine, 0, ir_routine_count(program));
        for (U32 r = 0; r < ir_routine_count(program); ++r) recursive_routine[r] = routine_is_recursive(program, r) ? 1 : 0;
    }
    for (U32 i = 0; i < ir_stmt_count(program); ++i) {
        U8 op = ir_stmt_op(program, IrStore::make_stmt(i));
        if (op != static_cast<U8>(StmtOp::Call) && op != static_cast<U8>(StmtOp::Tail)) continue;
        ir_set_stmt_flags(program, IrStore::make_stmt(i), ir_stmt_flags(program, IrStore::make_stmt(i)) & (~(FlagUnfold | FlagResidualCall)));
        Bool recursive = false;
        if (op == static_cast<U8>(StmtOp::Call) && IrStore::routine(ir_stmt_c_routine(program, IrStore::make_stmt(i))) < ir_routine_count(program)) {
            recursive = recursive_routine != nullptr ? recursive_routine[IrStore::routine(ir_stmt_c_routine(program, IrStore::make_stmt(i)))] != 0 : routine_is_recursive(program, IrStore::routine(ir_stmt_c_routine(program, IrStore::make_stmt(i))));
        }
        if (stmt_has_flag(ir_stmt_flags(program, IrStore::make_stmt(i)), FlagStatic) && !recursive) ir_or_stmt_flags(program, IrStore::make_stmt(i), FlagUnfold);
        else {
            ir_or_stmt_flags(program, IrStore::make_stmt(i), FlagResidualCall);
            if (recursive && op == static_cast<U8>(StmtOp::Call)) {
                ir_set_stmt_flags(program, IrStore::make_stmt(i), (ir_stmt_flags(program, IrStore::make_stmt(i)) | FlagDynamic | FlagResidualCall) & ~FlagStatic);
                if (stmt_div != nullptr) stmt_div[i] = static_cast<U8>(BindTime::Dynamic);
                ir_set_stmt_bt(program, IrStore::make_stmt(i), static_cast<U8>(BindTime::Dynamic));
                U32 dst = nix(program, ir_stmt_dst(program, IrStore::make_stmt(i)));
                if (name_bt != nullptr && dst < ncount(program)) name_bt[dst] = static_cast<U8>(Bt::Dynamic);
            }
        }
    }
}

static Status congruent_division(Program* program, const U8* reachable, U8* name_bt, U8* slot_bt, U8* stmt_div, ParseError* error) noexcept {
    for (U32 iter = 0; iter < ir_stmt_count(program) + ncount(program) + 2u; ++iter) {
        Bool changed = false;
        for (U32 pc = 0; pc < ir_stmt_count(program); ++pc) {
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
            U8 op = ir_stmt_op(program, IrStore::make_stmt(pc));
            if (op == static_cast<U8>(StmtOp::Label) || op == static_cast<U8>(StmtOp::Jmp) || op == static_cast<U8>(StmtOp::Alloc) || op == static_cast<U8>(StmtOp::Frame) || op == static_cast<U8>(StmtOp::BufFree)) continue;
            Bt args = Bt::Static;
            if (IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc))) != id_none()) args = join_bt(args, atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc)))));
            if (IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc))) != id_none() && op != static_cast<U8>(StmtOp::Br) && op != static_cast<U8>(StmtOp::If)) {
                args = join_bt(args, atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(pc)))));
            }
            if (op == static_cast<U8>(StmtOp::Phi) || op == static_cast<U8>(StmtOp::Call) || op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame)) {
                for (U32 a = 0; a < ir_stmt_arg_count(program, IrStore::make_stmt(pc)); ++a) args = join_bt(args, atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_arg_atom(program, IrStore::make_arg(IrStore::arg(ir_stmt_arg_begin(program, IrStore::make_stmt(pc))) + a)))));
            }
            if (args == Bt::Dynamic) {
                if (stmt_has_flag(ir_stmt_flags(program, IrStore::make_stmt(pc)), DemandStatic)) {
                    bta_error(error, "static annotation expects a constant");
                    return Status::Parse;
                }
                stmt_div[pc] = static_cast<U8>(BindTime::Dynamic);
                SymId name = ir_stmt_dst(program, IrStore::make_stmt(pc));
                if (op != static_cast<U8>(StmtOp::Store) && op != static_cast<U8>(StmtOp::Label) && nix(program, name) != id_none()) name_bt[nix(program, name)] = static_cast<U8>(Bt::Dynamic);
                if (op == static_cast<U8>(StmtOp::Store) && IrStore::slot(ir_stmt_slot(program, IrStore::make_stmt(pc))) < ir_slot_count(program)) slot_bt[IrStore::slot(ir_stmt_slot(program, IrStore::make_stmt(pc)))] = static_cast<U8>(Bt::Dynamic);
                changed = true;
            }
        }
        if (!changed) break;
    }
    return Status::Ok;
}

static Status mark_units_from_main(Program* program, U8* reach_sprite, U8* reach_routine, U8* reachable) noexcept {
    U32* sprite_work = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_sprite_count(program) + 1u), 4));
    U32* routine_work = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_routine_count(program) + 1u), 4));
    if (sprite_work == nullptr || routine_work == nullptr) return Status::Full;
    mem_set(reach_sprite, 0, ir_sprite_count(program));
    mem_set(reach_routine, 0, ir_routine_count(program));
    if (reachable != nullptr) mem_set(reachable, 0, ir_stmt_count(program));
    U32 sprite_n = 0;
    U32 routine_n = 0;
    U32 main = IrStore::sprite(ir_main_sprite(program));
    if (main >= ir_sprite_count(program)) {
        IrSpriteId found = program_find_sprite(program, program_syms(program) == nullptr ? SymId{0xffffffffu} : sym_find(program_syms(program), "main", 4));
        if (!ir_sprite_none(found)) {
            ir_set_main_sprite(program, found);
            main = IrStore::sprite(ir_main_sprite(program));
        }
    }
    if (main < ir_sprite_count(program)) {
        reach_sprite[main] = 1;
        sprite_work[sprite_n++] = main;
    }
    while (sprite_n != 0 || routine_n != 0) {
        U32 entry = id_none();
        if (routine_n != 0) entry = IrStore::stmt(ir_routine_entry(program, IrStore::make_routine(routine_work[--routine_n])));
        else entry = IrStore::stmt(ir_sprite_entry(program, IrStore::make_sprite(sprite_work[--sprite_n])));
        BtaJobs jobs{};
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            jobs.ids[k] = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
            if (jobs.ids[k] == nullptr) return Status::Full;
        }
        if (collect_unit(program, entry, &jobs) != Status::Ok) return Status::Full;
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            for (U32 j = 0; j < jobs.count[k]; ++j) {
                if (reachable != nullptr) reachable[jobs.ids[k][j]] = 1;
            }
        }
        for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Call)]; ++j) {
            U32 callee = IrStore::routine(ir_stmt_c_routine(program, IrStore::make_stmt(jobs.ids[static_cast<U32>(StmtOp::Call)][j])));
            if (callee < ir_routine_count(program) && !reach_routine[callee]) {
                reach_routine[callee] = 1;
                routine_work[routine_n++] = callee;
            }
        }
        for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Tail)]; ++j) {
            U32 callee = IrStore::sprite(ir_stmt_c_sprite(program, IrStore::make_stmt(jobs.ids[static_cast<U32>(StmtOp::Tail)][j])));
            if (callee < ir_sprite_count(program) && !reach_sprite[callee]) {
                reach_sprite[callee] = 1;
                sprite_work[sprite_n++] = callee;
            }
        }
        for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Frame)]; ++j) {
            U32 callee = IrStore::sprite(ir_stmt_c_sprite(program, IrStore::make_stmt(jobs.ids[static_cast<U32>(StmtOp::Frame)][j])));
            if (callee < ir_sprite_count(program) && !reach_sprite[callee]) {
                reach_sprite[callee] = 1;
                sprite_work[sprite_n++] = callee;
            }
        }
        if (jobs.count[static_cast<U32>(StmtOp::TailFrame)] != 0) {
            for (U32 t = 0; t < ir_sprite_count(program); ++t) {
                if (!reach_sprite[t]) {
                    reach_sprite[t] = 1;
                    sprite_work[sprite_n++] = t;
                }
            }
        }
    }
    return Status::Ok;
}

static Status program_bta_tables(Program* program, ParseError* error) noexcept {
    if (program == nullptr) return Status::BadArg;
    U8* name_bt = static_cast<U8*>(arena_alloc(program_arena(program), ncount(program) + 1u, 1));
    U8* slot_bt = static_cast<U8*>(arena_alloc(program_arena(program), ir_slot_count(program) + 1u, 1));
    U8* routine_bt = static_cast<U8*>(arena_alloc(program_arena(program), ir_routine_count(program) + 1u, 1));
    U8* param_eff = static_cast<U8*>(arena_alloc(program_arena(program), ir_param_count(program) + 1u, 1));
    U8* seen_sprite = static_cast<U8*>(arena_alloc(program_arena(program), ir_sprite_count(program) + 1u, 1));
    U8* seen_routine = static_cast<U8*>(arena_alloc(program_arena(program), ir_routine_count(program) + 1u, 1));
    U8* reachable = static_cast<U8*>(arena_alloc(program_arena(program), ir_stmt_count(program) + 1u, 1));
    U8* live_buf = static_cast<U8*>(arena_alloc(program_arena(program), ir_buf_count(program) + 1u, 1));
    U32 work_cap = (ir_sprite_count(program) + ir_routine_count(program) + 2u) * (ir_stmt_count(program) + 2u);
    U32* sprite_work = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * work_cap, 4));
    U32* routine_work = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * work_cap, 4));
    if (name_bt == nullptr || slot_bt == nullptr || routine_bt == nullptr || param_eff == nullptr || seen_sprite == nullptr || seen_routine == nullptr || reachable == nullptr || live_buf == nullptr || sprite_work == nullptr || routine_work == nullptr) return Status::Full;
    for (U32 i = 0; i < ir_buf_count(program); ++i) live_buf[i] = ir_buf_bt(program, IrStore::make_buf(i)) == static_cast<U8>(BindTime::Dynamic) ? static_cast<U8>(Bt::Dynamic) : static_cast<U8>(Bt::Static);
    mem_set(seen_sprite, 0, ir_sprite_count(program));
    mem_set(seen_routine, 0, ir_routine_count(program));
    mem_set(reachable, 0, ir_stmt_count(program));
    for (U32 i = 0; i < ir_stmt_count(program); ++i) ir_set_stmt_bt(program, IrStore::make_stmt(i), static_cast<U8>(BindTime::Dynamic));
    for (U32 i = 0; i < ir_slot_count(program); ++i) {
        if (ir_slot_bt(program, IrStore::make_slot(i)) == static_cast<U8>(BindTime::Static)) slot_bt[i] = static_cast<U8>(Bt::Static);
        else slot_bt[i] = static_cast<U8>(Bt::Dynamic);
        if (ir_slot_bt(program, IrStore::make_slot(i)) == static_cast<U8>(BindTime::Infer)) slot_bt[i] = static_cast<U8>(Bt::Static);
    }
    for (U32 i = 0; i < ir_param_count(program); ++i) {
        if (ir_param_bt(program, IrStore::make_param(i)) == static_cast<U8>(BindTime::Dynamic)) param_eff[i] = static_cast<U8>(BindTime::Dynamic);
        else if (ir_param_bt(program, IrStore::make_param(i)) == static_cast<U8>(BindTime::Static)) param_eff[i] = static_cast<U8>(BindTime::Static);
        else if (ir_param_type(program, IrStore::make_param(i)) == static_cast<U8>(Type::Frame)) param_eff[i] = static_cast<U8>(BindTime::Static);
        else param_eff[i] = static_cast<U8>(BindTime::Dynamic);
    }
    for (U32 r = 0; r < ir_routine_count(program); ++r) {
        routine_bt[r] = static_cast<U8>(Bt::Static);
        for (U32 i = 0; i < ir_routine_param_count(program, IrStore::make_routine(r)); ++i) {
            U32 at = IrStore::param(ir_routine_param_begin(program, IrStore::make_routine(r))) + i;
            if (ir_param_bt(program, IrStore::make_param(at)) == static_cast<U8>(BindTime::Dynamic)) param_eff[at] = static_cast<U8>(BindTime::Dynamic);
            else param_eff[at] = static_cast<U8>(BindTime::Static);
        }
    }
    for (U32 s = 0; s < ir_sprite_count(program); ++s) {
        for (U32 i = 0; i < ir_sprite_param_count(program, IrStore::make_sprite(s)); ++i) {
            U32 at = IrStore::param(ir_sprite_param_begin(program, IrStore::make_sprite(s))) + i;
            if (ir_param_type(program, IrStore::make_param(at)) == static_cast<U8>(Type::Frame) && ir_param_bt(program, IrStore::make_param(at)) != static_cast<U8>(BindTime::Dynamic)) {
                param_eff[at] = static_cast<U8>(BindTime::Static);
            }
        }
    }

    U32 sprite_n = 0;
    U32 routine_n = 0;
    U32 main = IrStore::sprite(ir_main_sprite(program));
    if (main >= ir_sprite_count(program)) {
        IrSpriteId found = program_find_sprite(program, program_syms(program) == nullptr ? SymId{0xffffffffu} : sym_find(program_syms(program), "main", 4));
        if (!ir_sprite_none(found)) {
            ir_set_main_sprite(program, found);
            main = IrStore::sprite(ir_main_sprite(program));
        }
    }
    if (main < ir_sprite_count(program)) enqueue_unit(sprite_work, &sprite_n, ir_sprite_count(program), seen_sprite, main);
    U32 guard = 0;
    while ((sprite_n != 0 || routine_n != 0) && guard++ < ir_sprite_count(program) + ir_routine_count(program) + ir_stmt_count(program) + 8u) {
        while (routine_n != 0) {
            U32 r = routine_work[--routine_n];
            seen_routine[r] = 2;
            Status st = analyze_unit(program, IrStore::stmt(ir_routine_entry(program, IrStore::make_routine(r))), IrStore::param(ir_routine_param_begin(program, IrStore::make_routine(r))), ir_routine_param_count(program, IrStore::make_routine(r)), param_eff, name_bt, slot_bt, routine_bt, r, live_buf, error);
            if (st != Status::Ok) return st;
            BtaJobs jobs{};
            for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
                jobs.ids[k] = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
                if (jobs.ids[k] == nullptr) return Status::Full;
            }
            if (collect_unit(program, IrStore::stmt(ir_routine_entry(program, IrStore::make_routine(r))), &jobs) != Status::Ok) return Status::Full;
            for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
                for (U32 j = 0; j < jobs.count[k]; ++j) reachable[jobs.ids[k][j]] = 1;
            }
            st = join_call_jobs(program, jobs.ids[static_cast<U32>(StmtOp::Call)], jobs.count[static_cast<U32>(StmtOp::Call)], name_bt, slot_bt, param_eff, error);
            if (st != Status::Ok) return st;
            for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Call)]; ++j) {
                U32 callee = IrStore::routine(ir_stmt_c_routine(program, IrStore::make_stmt(jobs.ids[static_cast<U32>(StmtOp::Call)][j])));
                if (callee < ir_routine_count(program) && seen_routine[callee] != 2) {
                    seen_routine[callee] = 1;
                    routine_work[routine_n++] = callee;
                }
            }
        }
        if (sprite_n == 0) break;
        U32 s = sprite_work[--sprite_n];
        seen_sprite[s] = 2;
        Status st = analyze_unit(program, IrStore::stmt(ir_sprite_entry(program, IrStore::make_sprite(s))), IrStore::param(ir_sprite_param_begin(program, IrStore::make_sprite(s))), ir_sprite_param_count(program, IrStore::make_sprite(s)), param_eff, name_bt, slot_bt, routine_bt, id_none(), live_buf, error);
        if (st != Status::Ok) return st;
        BtaJobs jobs{};
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            jobs.ids[k] = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
            if (jobs.ids[k] == nullptr) return Status::Full;
        }
        if (collect_unit(program, IrStore::stmt(ir_sprite_entry(program, IrStore::make_sprite(s))), &jobs) != Status::Ok) return Status::Full;
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            for (U32 j = 0; j < jobs.count[k]; ++j) reachable[jobs.ids[k][j]] = 1;
        }
        U8* before_param = static_cast<U8*>(arena_alloc(program_arena(program), ir_param_count(program) + 1u, 1));
        if (before_param == nullptr) return Status::Full;
        for (U32 i = 0; i < ir_param_count(program); ++i) before_param[i] = param_eff[i];
        st = join_unit_calls(program, IrStore::stmt(ir_sprite_entry(program, IrStore::make_sprite(s))), name_bt, slot_bt, param_eff, error);
        if (st != Status::Ok) return st;
        for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Call)]; ++j) {
            U32 callee = IrStore::routine(ir_stmt_c_routine(program, IrStore::make_stmt(jobs.ids[static_cast<U32>(StmtOp::Call)][j])));
            if (callee >= ir_routine_count(program)) continue;
            Bool lifted = false;
            for (U32 a = 0; a < ir_routine_param_count(program, IrStore::make_routine(callee)); ++a) {
                U32 at = IrStore::param(ir_routine_param_begin(program, IrStore::make_routine(callee))) + a;
                if (before_param[at] != param_eff[at]) lifted = true;
            }
            if (seen_routine[callee] != 2 || lifted) {
                seen_routine[callee] = 1;
                routine_work[routine_n++] = callee;
            }
        }
        for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Tail)]; ++j) {
            U32 callee = IrStore::sprite(ir_stmt_c_sprite(program, IrStore::make_stmt(jobs.ids[static_cast<U32>(StmtOp::Tail)][j])));
            if (callee >= ir_sprite_count(program)) continue;
            Bool lifted = false;
            for (U32 a = 0; a < ir_sprite_param_count(program, IrStore::make_sprite(callee)); ++a) {
                U32 at = IrStore::param(ir_sprite_param_begin(program, IrStore::make_sprite(callee))) + a;
                if (before_param[at] != param_eff[at]) lifted = true;
            }
            if (seen_sprite[callee] != 2 || lifted) {
                seen_sprite[callee] = 1;
                sprite_work[sprite_n++] = callee;
            }
        }
        if (jobs.count[static_cast<U32>(StmtOp::TailFrame)] != 0) {
            for (U32 t = 0; t < ir_sprite_count(program); ++t) {
                if (seen_sprite[t] != 2) {
                    seen_sprite[t] = 1;
                    sprite_work[sprite_n++] = t;
                }
            }
        }
        for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Frame)]; ++j) {
            U32 callee = IrStore::sprite(ir_stmt_c_sprite(program, IrStore::make_stmt(jobs.ids[static_cast<U32>(StmtOp::Frame)][j])));
            if (callee < ir_sprite_count(program) && seen_sprite[callee] != 2) {
                seen_sprite[callee] = 1;
                sprite_work[sprite_n++] = callee;
            }
        }
    }
    Status finite = mark_finite_and_dead(program, reachable, name_bt, program_stmt_bt_col(program));
    if (finite != Status::Ok) return finite;
    Status growing = mark_growing_params(program, seen_sprite, param_eff, name_bt, program_stmt_bt_col(program));
    if (growing != Status::Ok) return growing;
    for (U32 s = 0; s < ir_sprite_count(program); ++s) {
        if (!seen_sprite[s]) continue;
        Status st = analyze_unit(program, IrStore::stmt(ir_sprite_entry(program, IrStore::make_sprite(s))), IrStore::param(ir_sprite_param_begin(program, IrStore::make_sprite(s))), ir_sprite_param_count(program, IrStore::make_sprite(s)), param_eff, name_bt, slot_bt, routine_bt, id_none(), live_buf, error);
        if (st != Status::Ok) return st;
        BtaJobs jobs{};
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            jobs.ids[k] = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
            if (jobs.ids[k] == nullptr) return Status::Full;
        }
        if (collect_unit(program, IrStore::stmt(ir_sprite_entry(program, IrStore::make_sprite(s))), &jobs) != Status::Ok) return Status::Full;
        for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Call)]; ++j) {
            U32 pc = jobs.ids[static_cast<U32>(StmtOp::Call)][j];
            U32 callee = IrStore::routine(ir_stmt_c_routine(program, IrStore::make_stmt(pc)));
            if (callee >= ir_routine_count(program)) continue;
            Bool all_static = true;
            U8* saved = static_cast<U8*>(arena_alloc(program_arena(program), ir_routine_param_count(program, IrStore::make_routine(callee)) + 1u, 1));
            U8* saved_stmt = static_cast<U8*>(arena_alloc(program_arena(program), ir_stmt_count(program) + 1u, 1));
            U8* saved_name = static_cast<U8*>(arena_alloc(program_arena(program), ncount(program) + 1u, 1));
            if (saved == nullptr || saved_stmt == nullptr || saved_name == nullptr) return Status::Full;
            for (U32 i = 0; i < ir_stmt_count(program); ++i) saved_stmt[i] = ir_stmt_bt(program, IrStore::make_stmt(i));
            for (U32 i = 0; i < ncount(program); ++i) saved_name[i] = name_bt[i];
            for (U32 a = 0; a < ir_stmt_arg_count(program, IrStore::make_stmt(pc)) && a < ir_routine_param_count(program, IrStore::make_routine(callee)); ++a) {
                U32 at = IrStore::param(ir_routine_param_begin(program, IrStore::make_routine(callee))) + a;
                saved[a] = param_eff[at];
                Bt arg = atom_bt(program, name_bt, slot_bt, IrStore::atom(ir_arg_atom(program, IrStore::make_arg(IrStore::arg(ir_stmt_arg_begin(program, IrStore::make_stmt(pc))) + a))));
                if (arg != Bt::Static) all_static = false;
                param_eff[at] = arg == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
            }
            if (all_static) {
                Status analyzed = analyze_unit(program, IrStore::stmt(ir_routine_entry(program, IrStore::make_routine(callee))), IrStore::param(ir_routine_param_begin(program, IrStore::make_routine(callee))), ir_routine_param_count(program, IrStore::make_routine(callee)), param_eff, name_bt, slot_bt, routine_bt, callee, live_buf, error);
                if (analyzed != Status::Ok) return analyzed;
                Bool ret_static = true;
                BtaJobs callee_jobs{};
                for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
                    callee_jobs.ids[k] = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
                    if (callee_jobs.ids[k] == nullptr) return Status::Full;
                }
                if (collect_unit(program, IrStore::stmt(ir_routine_entry(program, IrStore::make_routine(callee))), &callee_jobs) != Status::Ok) return Status::Full;
                for (U32 r = 0; r < callee_jobs.count[static_cast<U32>(StmtOp::Return)]; ++r) {
                    if (ir_stmt_bt(program, IrStore::make_stmt(callee_jobs.ids[static_cast<U32>(StmtOp::Return)][r])) != static_cast<U8>(BindTime::Static)) ret_static = false;
                }
                for (U32 i = 0; i < ir_stmt_count(program); ++i) ir_set_stmt_bt(program, IrStore::make_stmt(i), saved_stmt[i]);
                for (U32 i = 0; i < ncount(program); ++i) name_bt[i] = saved_name[i];
                if (ret_static) {
                    ir_set_stmt_bt(program, IrStore::make_stmt(pc), static_cast<U8>(BindTime::Static));
                    ir_or_stmt_flags(program, IrStore::make_stmt(pc), FlagSpecialize);
                    U32 dst = nix(program, ir_stmt_dst(program, IrStore::make_stmt(pc)));
                    if (dst < ncount(program)) name_bt[dst] = static_cast<U8>(Bt::Static);
                } else {
                    ir_set_stmt_bt(program, IrStore::make_stmt(pc), static_cast<U8>(BindTime::Dynamic));
                    U32 dst = nix(program, ir_stmt_dst(program, IrStore::make_stmt(pc)));
                    if (dst < ncount(program)) name_bt[dst] = static_cast<U8>(Bt::Dynamic);
                }
            }
            for (U32 a = 0; a < ir_stmt_arg_count(program, IrStore::make_stmt(pc)) && a < ir_routine_param_count(program, IrStore::make_routine(callee)); ++a) {
                param_eff[IrStore::param(ir_routine_param_begin(program, IrStore::make_routine(callee))) + a] = saved[a];
            }
        }
    }
    Status cong = congruent_division(program, reachable, name_bt, slot_bt, program_stmt_bt_col(program), error);
    if (cong != Status::Ok) return cong;
    stamp_stmt_flags(program, program_stmt_bt_col(program));
    stamp_call_flags(program, program_stmt_bt_col(program), name_bt);
    cong = congruent_division(program, reachable, name_bt, slot_bt, program_stmt_bt_col(program), error);
    if (cong != Status::Ok) return cong;
    stamp_stmt_flags(program, program_stmt_bt_col(program));
    stamp_call_flags(program, program_stmt_bt_col(program), name_bt);
    return check_static_demands(program, name_bt, slot_bt, reachable, error);
}

Void stamp_stmt_flags(Program* program, const U8* stmt_div) noexcept {
    if (program == nullptr || stmt_div == nullptr) return;
    for (U32 i = 0; i < ir_stmt_count(program); ++i) {
        U32 keep = ir_stmt_flags(program, IrStore::make_stmt(i)) & (DemandStatic | DemandDynamic | FlagGeneralize | FlagUnfold | FlagResidualCall | FlagCompress | FlagSpecialize | FlagLift);
        U32 flags = keep;
        if (stmt_div[i] == static_cast<U8>(BindTime::Static)) flags |= FlagStatic | FlagLive;
        else flags |= FlagDynamic | FlagLive;
        if (stmt_has_flag(keep, DemandDynamic)) flags |= FlagDynamic;
        ir_set_stmt_flags(program, IrStore::make_stmt(i), flags);
        ir_set_stmt_bt(program, IrStore::make_stmt(i), stmt_div[i] == static_cast<U8>(BindTime::Static) ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic));
    }
}

static Bt div_atom(const Program* program, const U8* name_bt, const U8* slot_div, U32 atom) noexcept {
    if (atom >= ir_atom_count(program)) return Bt::Dynamic;
    U8 op = ir_atom_op(program, IrStore::make_atom(atom));
    if (op == static_cast<U8>(AtomOp::Int) || op == static_cast<U8>(AtomOp::Bool) || op == static_cast<U8>(AtomOp::Float)) return Bt::Static;
    if (op == static_cast<U8>(AtomOp::Local)) {
        U32 name = nix(program, ir_atom_name(program, IrStore::make_atom(atom)));
        if (name >= ncount(program)) return Bt::Dynamic;
        return static_cast<Bt>(name_bt[name]);
    }
    if (op == static_cast<U8>(AtomOp::Slot)) {
        U32 slot = static_cast<U32>(ir_atom_payload(program, IrStore::make_atom(atom)));
        if (slot >= ir_slot_count(program)) return Bt::Dynamic;
        Bt got = slot_div[slot] == static_cast<U8>(BindTime::Static) ? Bt::Static : Bt::Dynamic;
        U32 frame = nix(program, ir_atom_frame(program, IrStore::make_atom(atom)));
        if (frame >= ncount(program)) return Bt::Dynamic;
        return join_bt(got, static_cast<Bt>(name_bt[frame]));
    }
    if (op == static_cast<U8>(AtomOp::Buf)) {
        U32 buf = static_cast<U32>(ir_atom_payload(program, IrStore::make_atom(atom)));
        if (buf >= ir_buf_count(program)) return Bt::Dynamic;
        if (ir_buf_bt(program, IrStore::make_buf(buf)) == static_cast<U8>(BindTime::Dynamic)) return Bt::Dynamic;
        return Bt::Static;
    }
    return Bt::Dynamic;
}

static Status analyze_division_unit(const Program* program, U32 entry, U32 param_begin, U32 param_count, const U8* param_div, U8* slot_div, U8* stmt_div, U8* name_bt, U8* live_buf) noexcept {
    for (U32 n = 0; n < ncount(program); ++n) name_bt[n] = static_cast<U8>(Bt::Static);
    for (U32 i = 0; i < ir_stmt_count(program); ++i) {
        if (ir_stmt_op(program, IrStore::make_stmt(i)) != static_cast<U8>(StmtOp::Phi) || !stmt_has_flag(ir_stmt_flags(program, IrStore::make_stmt(i)), FlagGeneralize)) continue;
        U32 name = nix(program, ir_stmt_dst(program, IrStore::make_stmt(i)));
        if (name < ncount(program)) name_bt[name] = static_cast<U8>(Bt::Dynamic);
    }
    for (U32 i = 0; i < param_count; ++i) {
        U32 at = param_begin + i;
        U32 name = nix(program, ir_param_name(program, IrStore::make_param(at)));
        if (name < ncount(program)) name_bt[name] = param_div[at] == static_cast<U8>(BindTime::Static) ? static_cast<U8>(Bt::Static) : static_cast<U8>(Bt::Dynamic);
    }
    BtaJobs jobs{};
    for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
        jobs.ids[k] = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
        if (jobs.ids[k] == nullptr) return Status::Full;
    }
    Status collected = collect_unit(const_cast<Program*>(program), entry, &jobs);
    if (collected != Status::Ok) return collected;
    for (U32 iter = 0; iter < ir_stmt_count(program) + ncount(program) + 4u; ++iter) {
        Bool changed = false;
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            for (U32 j = 0; j < jobs.count[k]; ++j) {
                U32 pc = jobs.ids[k][j];
                U8 op = ir_stmt_op(program, IrStore::make_stmt(pc));
                Bt got = Bt::Static;
                if (op == static_cast<U8>(StmtOp::Let)) got = div_atom(program, name_bt, slot_div, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc))));
                else if (stmt_is_unary(op) || stmt_is_cast(op)) got = div_atom(program, name_bt, slot_div, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc))));
                else if (stmt_is_sizeof(op)) got = Bt::Static;
                else if (stmt_is_comma(op)) got = join_bt(div_atom(program, name_bt, slot_div, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc)))), div_atom(program, name_bt, slot_div, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(pc)))));
                else if (op == static_cast<U8>(StmtOp::Select)) got = join_bt(div_atom(program, name_bt, slot_div, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc)))), join_bt(div_atom(program, name_bt, slot_div, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(pc)))), div_atom(program, name_bt, slot_div, IrStore::atom(ir_stmt_c_atom(program, IrStore::make_stmt(pc))))));
                else if (stmt_is_bin(op)) {
                    got = join_bt(div_atom(program, name_bt, slot_div, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc)))), div_atom(program, name_bt, slot_div, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(pc)))));
                } else if (op == static_cast<U8>(StmtOp::Load)) {
                    got = join_bt(div_atom(program, name_bt, slot_div, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc)))), div_atom(program, name_bt, slot_div, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(pc)))));
                    U32 buf = buf_of_atom(program, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc))));
                    if (buf != id_none()) {
                        got = join_bt(got, buf_bt_of(program, buf, live_buf));
                        if (got == Bt::Dynamic && live_buf != nullptr && ir_buf_bt(program, IrStore::make_buf(buf)) != static_cast<U8>(BindTime::Static) && live_buf[buf] != static_cast<U8>(Bt::Dynamic)) {
                            live_buf[buf] = static_cast<U8>(Bt::Dynamic);
                            changed = true;
                        }
                    } else {
                        for (U32 s = 0; s < ir_slot_count(program); ++s) {
                            if (slot_div[s] != static_cast<U8>(BindTime::Static)) got = Bt::Dynamic;
                        }
                    }
                } else if (op == static_cast<U8>(StmtOp::Phi) || op == static_cast<U8>(StmtOp::Call)) {
                    got = stmt_has_flag(ir_stmt_flags(program, IrStore::make_stmt(pc)), FlagGeneralize) ? Bt::Dynamic : Bt::Static;
                    for (U32 a = 0; a < ir_stmt_arg_count(program, IrStore::make_stmt(pc)); ++a) got = join_bt(got, div_atom(program, name_bt, slot_div, IrStore::atom(ir_arg_atom(program, IrStore::make_arg(IrStore::arg(ir_stmt_arg_begin(program, IrStore::make_stmt(pc))) + a)))));
                    if (op == static_cast<U8>(StmtOp::Call) && IrStore::routine(ir_stmt_c_routine(program, IrStore::make_stmt(pc))) < ir_routine_count(program)) {
                        U32 callee = IrStore::routine(ir_stmt_c_routine(program, IrStore::make_stmt(pc)));
                        BtaJobs ret_jobs{};
                        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
                            ret_jobs.ids[k] = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
                            if (ret_jobs.ids[k] == nullptr) return Status::Full;
                        }
                        if (collect_unit(const_cast<Program*>(program), IrStore::stmt(ir_routine_entry(program, IrStore::make_routine(callee))), &ret_jobs) != Status::Ok) return Status::Full;
                        for (U32 r = 0; r < ret_jobs.count[static_cast<U32>(StmtOp::Return)]; ++r) {
                            if (stmt_div[ret_jobs.ids[static_cast<U32>(StmtOp::Return)][r]] == static_cast<U8>(BindTime::Dynamic)) got = Bt::Dynamic;
                        }
                    }
                } else if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br) || op == static_cast<U8>(StmtOp::Halt) || op == static_cast<U8>(StmtOp::Return)) {
                    got = div_atom(program, name_bt, slot_div, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc))));
                } else if (op == static_cast<U8>(StmtOp::Store)) {
                    got = join_bt(div_atom(program, name_bt, slot_div, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc)))), div_atom(program, name_bt, slot_div, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(pc)))));
                    U32 slot = IrStore::slot(ir_stmt_slot(program, IrStore::make_stmt(pc)));
                    if (slot < ir_slot_count(program) && ir_slot_bt(program, IrStore::make_slot(slot)) == static_cast<U8>(BindTime::Dynamic)) got = Bt::Dynamic;
                    if (slot < ir_slot_count(program) && slot_div[slot] == static_cast<U8>(BindTime::Static) && got == Bt::Dynamic) {
                        slot_div[slot] = static_cast<U8>(BindTime::Dynamic);
                        changed = true;
                    }
                } else if (op == static_cast<U8>(StmtOp::AddrStore)) {
                    got = join_bt(div_atom(program, name_bt, slot_div, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc)))), join_bt(div_atom(program, name_bt, slot_div, IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(pc)))), div_atom(program, name_bt, slot_div, IrStore::buf(ir_stmt_c_buf(program, IrStore::make_stmt(pc))))));
                    U32 buf = buf_of_atom(program, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc))));
                    if (buf == id_none()) got = Bt::Dynamic;
                    else {
                        got = join_bt(got, buf_bt_of(program, buf, live_buf));
                        if (got == Bt::Dynamic && live_buf != nullptr && ir_buf_bt(program, IrStore::make_buf(buf)) != static_cast<U8>(BindTime::Static) && live_buf[buf] != static_cast<U8>(Bt::Dynamic)) {
                            live_buf[buf] = static_cast<U8>(Bt::Dynamic);
                            changed = true;
                        }
                    }
                } else if (op == static_cast<U8>(StmtOp::BufAlloc) || op == static_cast<U8>(StmtOp::BufRealloc)) {
                    got = div_atom(program, name_bt, slot_div, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc))));
                    U32 buf = IrStore::buf(ir_stmt_c_buf(program, IrStore::make_stmt(pc)));
                    if (buf < ir_buf_count(program)) got = join_bt(got, buf_bt_of(program, buf, live_buf));
                    if (got == Bt::Dynamic && buf < ir_buf_count(program) && live_buf != nullptr && ir_buf_bt(program, IrStore::make_buf(buf)) != static_cast<U8>(BindTime::Static) && live_buf[buf] != static_cast<U8>(Bt::Dynamic)) {
                        live_buf[buf] = static_cast<U8>(Bt::Dynamic);
                        changed = true;
                    }
                } else if (op == static_cast<U8>(StmtOp::BufFree)) {
                    got = Bt::Static;
                    U32 buf = IrStore::buf(ir_stmt_c_buf(program, IrStore::make_stmt(pc)));
                    if (buf < ir_buf_count(program)) got = buf_bt_of(program, buf, live_buf);
                    if (got == Bt::Dynamic && buf < ir_buf_count(program) && live_buf != nullptr && ir_buf_bt(program, IrStore::make_buf(buf)) != static_cast<U8>(BindTime::Static) && live_buf[buf] != static_cast<U8>(Bt::Dynamic)) {
                        live_buf[buf] = static_cast<U8>(Bt::Dynamic);
                        changed = true;
                    }
                } else if (op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame)) {
                    got = op == static_cast<U8>(StmtOp::TailFrame) ? div_atom(program, name_bt, slot_div, IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(pc)))) : Bt::Static;
                    for (U32 a = 0; a < ir_stmt_arg_count(program, IrStore::make_stmt(pc)); ++a) got = join_bt(got, div_atom(program, name_bt, slot_div, IrStore::atom(ir_arg_atom(program, IrStore::make_arg(IrStore::arg(ir_stmt_arg_begin(program, IrStore::make_stmt(pc))) + a)))));
                } else if (op == static_cast<U8>(StmtOp::Label) || op == static_cast<U8>(StmtOp::Jmp) || op == static_cast<U8>(StmtOp::Alloc) || op == static_cast<U8>(StmtOp::Frame)) {
                    got = Bt::Static;
                } else if (op >= static_cast<U8>(StmtOp::Count)) {
                    return Status::BadArg;
                }
                if (stmt_has_flag(ir_stmt_flags(program, IrStore::make_stmt(pc)), DemandDynamic)) got = Bt::Dynamic;
                U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
                if (stmt_div[pc] != want) {
                    stmt_div[pc] = want;
                    changed = true;
                }
                if (!sym_none(ir_stmt_dst(program, IrStore::make_stmt(pc))) && op != static_cast<U8>(StmtOp::Store) && op != static_cast<U8>(StmtOp::Label)) {
                    U32 name = nix(program, ir_stmt_dst(program, IrStore::make_stmt(pc)));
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
    for (U32 i = 0; i < ir_param_count(program); ++i) {
        if (ir_param_bt(program, IrStore::make_param(i)) == static_cast<U8>(BindTime::Dynamic)) param_div[i] = static_cast<U8>(BindTime::Dynamic);
        else if (ir_param_bt(program, IrStore::make_param(i)) == static_cast<U8>(BindTime::Static)) param_div[i] = static_cast<U8>(BindTime::Static);
        else param_div[i] = static_cast<U8>(BindTime::Static);
    }
    U32 main = IrStore::sprite(ir_main_sprite(program));
    if (main >= ir_sprite_count(program)) {
        IrSpriteId found = program_find_sprite(program, program_syms(program) == nullptr ? SymId{0xffffffffu} : sym_find(program_syms(program), "main", 4));
        if (!ir_sprite_none(found)) {
            ir_set_main_sprite(program, found);
            main = IrStore::sprite(ir_main_sprite(program));
        }
    }
    if (main < ir_sprite_count(program)) {
        param_div[IrStore::param(ir_sprite_param_begin(program, IrStore::make_sprite(main)))] = static_cast<U8>(BindTime::Static);
        U32 value_i = 0;
        for (U32 p = 1; p < ir_sprite_param_count(program, IrStore::make_sprite(main)); ++p) {
            U32 at = IrStore::param(ir_sprite_param_begin(program, IrStore::make_sprite(main))) + p;
            if (ir_param_type(program, IrStore::make_param(at)) == static_cast<U8>(Type::Frame)) {
                if (ir_param_bt(program, IrStore::make_param(at)) == static_cast<U8>(BindTime::Dynamic)) param_div[at] = static_cast<U8>(BindTime::Dynamic);
                else param_div[at] = static_cast<U8>(BindTime::Static);
                continue;
            }
            if (value_i >= main_argc) return Status::BadArg;
            if (ir_param_bt(program, IrStore::make_param(at)) == static_cast<U8>(BindTime::Dynamic)) param_div[at] = static_cast<U8>(BindTime::Dynamic);
            else if (ir_param_bt(program, IrStore::make_param(at)) == static_cast<U8>(BindTime::Static)) param_div[at] = static_cast<U8>(BindTime::Static);
            else param_div[at] = main_div[value_i];
            ++value_i;
        }
        if (value_i != main_argc) return Status::BadArg;
    }
    for (U32 i = 0; i < ir_slot_count(program); ++i) {
        slot_div[i] = ir_slot_bt(program, IrStore::make_slot(i)) == static_cast<U8>(BindTime::Dynamic) ? static_cast<U8>(BindTime::Dynamic) : static_cast<U8>(BindTime::Static);
    }
    for (U32 i = 0; i < ir_stmt_count(program); ++i) stmt_div[i] = static_cast<U8>(BindTime::Static);
    U8* name_bt = static_cast<U8*>(arena_alloc(program_arena(program), ncount(program) + 1u, 1));
    U8* live_buf = static_cast<U8*>(arena_alloc(program_arena(program), ir_buf_count(program) + 1u, 1));
    if (name_bt == nullptr || live_buf == nullptr) return Status::Full;
    for (U32 i = 0; i < ir_buf_count(program); ++i) live_buf[i] = ir_buf_bt(program, IrStore::make_buf(i)) == static_cast<U8>(BindTime::Dynamic) ? static_cast<U8>(Bt::Dynamic) : static_cast<U8>(Bt::Static);

    U8* reach_sprite = static_cast<U8*>(arena_alloc(program_arena(program), ir_sprite_count(program) + 1u, 1));
    U8* reach_routine = static_cast<U8*>(arena_alloc(program_arena(program), ir_routine_count(program) + 1u, 1));
    U8* reachable = static_cast<U8*>(arena_alloc(program_arena(program), ir_stmt_count(program) + 1u, 1));
    if (reach_sprite == nullptr || reach_routine == nullptr || reachable == nullptr) return Status::Full;
    Status reached = mark_units_from_main(program, reach_sprite, reach_routine, reachable);
    if (reached != Status::Ok) return reached;
    for (U32 pass = 0; pass < ir_sprite_count(program) + ir_routine_count(program) + 4u; ++pass) {
        Bool lifted = false;
        for (U32 r = 0; r < ir_routine_count(program); ++r) {
            if (!reach_routine[r]) continue;
            Status st = analyze_division_unit(program, IrStore::stmt(ir_routine_entry(program, IrStore::make_routine(r))), IrStore::param(ir_routine_param_begin(program, IrStore::make_routine(r))), ir_routine_param_count(program, IrStore::make_routine(r)), param_div, slot_div, stmt_div, name_bt, live_buf);
            if (st != Status::Ok) return st;
        }
        for (U32 s = 0; s < ir_sprite_count(program); ++s) {
            if (!reach_sprite[s]) continue;
            Status st = analyze_division_unit(program, IrStore::stmt(ir_sprite_entry(program, IrStore::make_sprite(s))), IrStore::param(ir_sprite_param_begin(program, IrStore::make_sprite(s))), ir_sprite_param_count(program, IrStore::make_sprite(s)), param_div, slot_div, stmt_div, name_bt, live_buf);
            if (st != Status::Ok) return st;
        }
        for (U32 s = 0; s < ir_sprite_count(program); ++s) {
            if (!reach_sprite[s]) continue;
            analyze_division_unit(program, IrStore::stmt(ir_sprite_entry(program, IrStore::make_sprite(s))), IrStore::param(ir_sprite_param_begin(program, IrStore::make_sprite(s))), ir_sprite_param_count(program, IrStore::make_sprite(s)), param_div, slot_div, stmt_div, name_bt, live_buf);
            U8* seen = static_cast<U8*>(arena_alloc(program_arena(program), ir_stmt_count(program) + 1u, 1));
            U32* stack = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
            if (seen == nullptr || stack == nullptr) return Status::Full;
            mem_set(seen, 0, ir_stmt_count(program));
            U32 sp = 0;
            stack[sp++] = IrStore::stmt(ir_sprite_entry(program, IrStore::make_sprite(s)));
            while (sp != 0) {
                U32 pc = stack[--sp];
                if (pc >= ir_stmt_count(program) || seen[pc]) continue;
                seen[pc] = 1;
                U8 op = ir_stmt_op(program, IrStore::make_stmt(pc));
                if (op == static_cast<U8>(StmtOp::Tail) && IrStore::sprite(ir_stmt_c_sprite(program, IrStore::make_stmt(pc))) < ir_sprite_count(program)) {
                    U32 callee = IrStore::sprite(ir_stmt_c_sprite(program, IrStore::make_stmt(pc)));
                    for (U32 a = 0; a < ir_stmt_arg_count(program, IrStore::make_stmt(pc)) && a < ir_sprite_param_count(program, IrStore::make_sprite(callee)); ++a) {
                        Bt arg = div_atom(program, name_bt, slot_div, IrStore::atom(ir_arg_atom(program, IrStore::make_arg(IrStore::arg(ir_stmt_arg_begin(program, IrStore::make_stmt(pc))) + a))));
                        U32 at = IrStore::param(ir_sprite_param_begin(program, IrStore::make_sprite(callee))) + a;
                        if (ir_param_bt(program, IrStore::make_param(at)) == static_cast<U8>(BindTime::Dynamic)) continue;
                        if (arg == Bt::Dynamic && ir_param_bt(program, IrStore::make_param(at)) == static_cast<U8>(BindTime::Static)) return Status::BadArg;
                        if (arg == Bt::Dynamic && param_div[at] != static_cast<U8>(BindTime::Dynamic)) {
                            param_div[at] = static_cast<U8>(BindTime::Dynamic);
                            lifted = true;
                        }
                    }
                } else if (op == static_cast<U8>(StmtOp::Call) && IrStore::routine(ir_stmt_c_routine(program, IrStore::make_stmt(pc))) < ir_routine_count(program)) {
                    U32 callee = IrStore::routine(ir_stmt_c_routine(program, IrStore::make_stmt(pc)));
                    for (U32 a = 0; a < ir_stmt_arg_count(program, IrStore::make_stmt(pc)) && a < ir_routine_param_count(program, IrStore::make_routine(callee)); ++a) {
                        Bt arg = div_atom(program, name_bt, slot_div, IrStore::atom(ir_arg_atom(program, IrStore::make_arg(IrStore::arg(ir_stmt_arg_begin(program, IrStore::make_stmt(pc))) + a))));
                        U32 at = IrStore::param(ir_routine_param_begin(program, IrStore::make_routine(callee))) + a;
                        if (ir_param_bt(program, IrStore::make_param(at)) == static_cast<U8>(BindTime::Dynamic)) continue;
                        if (arg == Bt::Dynamic && ir_param_bt(program, IrStore::make_param(at)) == static_cast<U8>(BindTime::Static)) return Status::BadArg;
                        if (arg == Bt::Dynamic && param_div[at] != static_cast<U8>(BindTime::Dynamic)) {
                            param_div[at] = static_cast<U8>(BindTime::Dynamic);
                            lifted = true;
                        }
                    }
                }
                if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
                    stack[sp++] = IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc)));
                    stack[sp++] = IrStore::stmt(ir_stmt_c_stmt(program, IrStore::make_stmt(pc)));
                } else if (op == static_cast<U8>(StmtOp::Jmp)) stack[sp++] = IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc)));
                else if (IrStore::stmt(ir_stmt_next(program, IrStore::make_stmt(pc))) != id_none()) stack[sp++] = IrStore::stmt(ir_stmt_next(program, IrStore::make_stmt(pc)));
            }
        }
        for (U32 r = 0; r < ir_routine_count(program); ++r) {
            if (!reach_routine[r]) continue;
            analyze_division_unit(program, IrStore::stmt(ir_routine_entry(program, IrStore::make_routine(r))), IrStore::param(ir_routine_param_begin(program, IrStore::make_routine(r))), ir_routine_param_count(program, IrStore::make_routine(r)), param_div, slot_div, stmt_div, name_bt, live_buf);
            U8* seen = static_cast<U8*>(arena_alloc(program_arena(program), ir_stmt_count(program) + 1u, 1));
            U32* stack = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
            if (seen == nullptr || stack == nullptr) return Status::Full;
            mem_set(seen, 0, ir_stmt_count(program));
            U32 sp = 0;
            stack[sp++] = IrStore::stmt(ir_routine_entry(program, IrStore::make_routine(r)));
            while (sp != 0) {
                U32 pc = stack[--sp];
                if (pc >= ir_stmt_count(program) || seen[pc]) continue;
                seen[pc] = 1;
                if (ir_stmt_op(program, IrStore::make_stmt(pc)) == static_cast<U8>(StmtOp::Call) && IrStore::routine(ir_stmt_c_routine(program, IrStore::make_stmt(pc))) < ir_routine_count(program)) {
                    U32 callee = IrStore::routine(ir_stmt_c_routine(program, IrStore::make_stmt(pc)));
                    for (U32 a = 0; a < ir_stmt_arg_count(program, IrStore::make_stmt(pc)) && a < ir_routine_param_count(program, IrStore::make_routine(callee)); ++a) {
                        Bt arg = div_atom(program, name_bt, slot_div, IrStore::atom(ir_arg_atom(program, IrStore::make_arg(IrStore::arg(ir_stmt_arg_begin(program, IrStore::make_stmt(pc))) + a))));
                        U32 at = IrStore::param(ir_routine_param_begin(program, IrStore::make_routine(callee))) + a;
                        if (ir_param_bt(program, IrStore::make_param(at)) == static_cast<U8>(BindTime::Dynamic)) continue;
                        if (arg == Bt::Dynamic && ir_param_bt(program, IrStore::make_param(at)) == static_cast<U8>(BindTime::Static)) return Status::BadArg;
                        if (arg == Bt::Dynamic && param_div[at] != static_cast<U8>(BindTime::Dynamic)) {
                            param_div[at] = static_cast<U8>(BindTime::Dynamic);
                            lifted = true;
                        }
                    }
                }
                U8 op = ir_stmt_op(program, IrStore::make_stmt(pc));
                if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
                    stack[sp++] = IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc)));
                    stack[sp++] = IrStore::stmt(ir_stmt_c_stmt(program, IrStore::make_stmt(pc)));
                } else if (op == static_cast<U8>(StmtOp::Jmp)) stack[sp++] = IrStore::stmt(ir_stmt_b_stmt(program, IrStore::make_stmt(pc)));
                else if (IrStore::stmt(ir_stmt_next(program, IrStore::make_stmt(pc))) != id_none()) stack[sp++] = IrStore::stmt(ir_stmt_next(program, IrStore::make_stmt(pc)));
            }
        }
        if (!lifted) break;
    }
    for (U32 s = 0; s < ir_sprite_count(program); ++s) {
        if (!reach_sprite[s]) continue;
        analyze_division_unit(program, IrStore::stmt(ir_sprite_entry(program, IrStore::make_sprite(s))), IrStore::param(ir_sprite_param_begin(program, IrStore::make_sprite(s))), ir_sprite_param_count(program, IrStore::make_sprite(s)), param_div, slot_div, stmt_div, name_bt, live_buf);
        BtaJobs jobs{};
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            jobs.ids[k] = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
            if (jobs.ids[k] == nullptr) return Status::Full;
        }
        if (collect_unit(program, IrStore::stmt(ir_sprite_entry(program, IrStore::make_sprite(s))), &jobs) != Status::Ok) return Status::Full;
        for (U32 j = 0; j < jobs.count[static_cast<U32>(StmtOp::Call)]; ++j) {
            U32 pc = jobs.ids[static_cast<U32>(StmtOp::Call)][j];
            U32 callee = IrStore::routine(ir_stmt_c_routine(program, IrStore::make_stmt(pc)));
            if (callee >= ir_routine_count(program) || !reach_routine[callee]) continue;
            Bool all_static = true;
            U8* saved = static_cast<U8*>(arena_alloc(program_arena(program), ir_routine_param_count(program, IrStore::make_routine(callee)) + 1u, 1));
            U8* saved_stmt = static_cast<U8*>(arena_alloc(program_arena(program), ir_stmt_count(program) + 1u, 1));
            U8* saved_name = static_cast<U8*>(arena_alloc(program_arena(program), ncount(program) + 1u, 1));
            if (saved == nullptr || saved_stmt == nullptr || saved_name == nullptr) return Status::Full;
            for (U32 i = 0; i < ir_stmt_count(program); ++i) saved_stmt[i] = stmt_div[i];
            for (U32 i = 0; i < ncount(program); ++i) saved_name[i] = name_bt[i];
            for (U32 a = 0; a < ir_stmt_arg_count(program, IrStore::make_stmt(pc)) && a < ir_routine_param_count(program, IrStore::make_routine(callee)); ++a) {
                U32 at = IrStore::param(ir_routine_param_begin(program, IrStore::make_routine(callee))) + a;
                saved[a] = param_div[at];
                Bt arg = div_atom(program, name_bt, slot_div, IrStore::atom(ir_arg_atom(program, IrStore::make_arg(IrStore::arg(ir_stmt_arg_begin(program, IrStore::make_stmt(pc))) + a))));
                if (arg != Bt::Static) all_static = false;
                param_div[at] = arg == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
            }
            if (all_static) {
                analyze_division_unit(program, IrStore::stmt(ir_routine_entry(program, IrStore::make_routine(callee))), IrStore::param(ir_routine_param_begin(program, IrStore::make_routine(callee))), ir_routine_param_count(program, IrStore::make_routine(callee)), param_div, slot_div, stmt_div, name_bt, live_buf);
                Bool ret_static = true;
                BtaJobs callee_jobs{};
                for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
                    callee_jobs.ids[k] = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
                    if (callee_jobs.ids[k] == nullptr) return Status::Full;
                }
                if (collect_unit(program, IrStore::stmt(ir_routine_entry(program, IrStore::make_routine(callee))), &callee_jobs) != Status::Ok) return Status::Full;
                for (U32 r = 0; r < callee_jobs.count[static_cast<U32>(StmtOp::Return)]; ++r) {
                    if (stmt_div[callee_jobs.ids[static_cast<U32>(StmtOp::Return)][r]] != static_cast<U8>(BindTime::Static)) ret_static = false;
                }
                for (U32 i = 0; i < ir_stmt_count(program); ++i) stmt_div[i] = saved_stmt[i];
                for (U32 i = 0; i < ncount(program); ++i) name_bt[i] = saved_name[i];
                if (ret_static) {
                    stmt_div[pc] = static_cast<U8>(BindTime::Static);
                    ir_or_stmt_flags(program, IrStore::make_stmt(pc), FlagSpecialize);
                    U32 dst = nix(program, ir_stmt_dst(program, IrStore::make_stmt(pc)));
                    if (dst < ncount(program)) name_bt[dst] = static_cast<U8>(Bt::Static);
                }
            }
            for (U32 a = 0; a < ir_stmt_arg_count(program, IrStore::make_stmt(pc)) && a < ir_routine_param_count(program, IrStore::make_routine(callee)); ++a) {
                param_div[IrStore::param(ir_routine_param_begin(program, IrStore::make_routine(callee))) + a] = saved[a];
            }
        }
    }
    U8* slot_bt = static_cast<U8*>(arena_alloc(program_arena(program), ir_slot_count(program) + 1u, 1));
    U8* saved_div = static_cast<U8*>(arena_alloc(program_arena(program), ir_stmt_count(program) + 1u, 1));
    if (slot_bt == nullptr || saved_div == nullptr) return Status::Full;
    for (U32 i = 0; i < ir_slot_count(program); ++i) slot_bt[i] = slot_div[i] == static_cast<U8>(BindTime::Static) ? static_cast<U8>(Bt::Static) : static_cast<U8>(Bt::Dynamic);
    for (U32 i = 0; i < ir_stmt_count(program); ++i) saved_div[i] = stmt_div[i];
    for (U32 n = 0; n < ncount(program); ++n) name_bt[n] = static_cast<U8>(Bt::Static);
    for (U32 s = 0; s < ir_sprite_count(program); ++s) {
        if (!reach_sprite[s]) continue;
        U8* unit_bt = static_cast<U8*>(arena_alloc(program_arena(program), ncount(program) + 1u, 1));
        if (unit_bt == nullptr) return Status::Full;
        analyze_division_unit(program, IrStore::stmt(ir_sprite_entry(program, IrStore::make_sprite(s))), IrStore::param(ir_sprite_param_begin(program, IrStore::make_sprite(s))), ir_sprite_param_count(program, IrStore::make_sprite(s)), param_div, slot_div, stmt_div, unit_bt, live_buf);
        BtaJobs jobs{};
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            jobs.ids[k] = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
            if (jobs.ids[k] == nullptr) return Status::Full;
        }
        if (collect_unit(program, IrStore::stmt(ir_sprite_entry(program, IrStore::make_sprite(s))), &jobs) != Status::Ok) return Status::Full;
        for (U32 i = 0; i < ir_sprite_param_count(program, IrStore::make_sprite(s)); ++i) {
            U32 name = nix(program, ir_param_name(program, IrStore::make_param(IrStore::param(ir_sprite_param_begin(program, IrStore::make_sprite(s))) + i)));
            if (name < ncount(program)) name_bt[name] = unit_bt[name];
        }
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            for (U32 j = 0; j < jobs.count[k]; ++j) {
                U32 dst = nix(program, ir_stmt_dst(program, IrStore::make_stmt(jobs.ids[k][j])));
                if (dst < ncount(program) && unit_bt[dst] == static_cast<U8>(Bt::Dynamic)) name_bt[dst] = static_cast<U8>(Bt::Dynamic);
            }
        }
    }
    for (U32 r = 0; r < ir_routine_count(program); ++r) {
        if (!reach_routine[r]) continue;
        U8* unit_bt = static_cast<U8*>(arena_alloc(program_arena(program), ncount(program) + 1u, 1));
        if (unit_bt == nullptr) return Status::Full;
        analyze_division_unit(program, IrStore::stmt(ir_routine_entry(program, IrStore::make_routine(r))), IrStore::param(ir_routine_param_begin(program, IrStore::make_routine(r))), ir_routine_param_count(program, IrStore::make_routine(r)), param_div, slot_div, stmt_div, unit_bt, live_buf);
        BtaJobs jobs{};
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            jobs.ids[k] = static_cast<U32*>(arena_alloc(program_arena(program), sizeof(U32) * (ir_stmt_count(program) + 1u), 4));
            if (jobs.ids[k] == nullptr) return Status::Full;
        }
        if (collect_unit(program, IrStore::stmt(ir_routine_entry(program, IrStore::make_routine(r))), &jobs) != Status::Ok) return Status::Full;
        for (U32 i = 0; i < ir_routine_param_count(program, IrStore::make_routine(r)); ++i) {
            U32 name = nix(program, ir_param_name(program, IrStore::make_param(IrStore::param(ir_routine_param_begin(program, IrStore::make_routine(r))) + i)));
            if (name < ncount(program)) name_bt[name] = unit_bt[name];
        }
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            for (U32 j = 0; j < jobs.count[k]; ++j) {
                U32 dst = nix(program, ir_stmt_dst(program, IrStore::make_stmt(jobs.ids[k][j])));
                if (dst < ncount(program) && unit_bt[dst] == static_cast<U8>(Bt::Dynamic)) name_bt[dst] = static_cast<U8>(Bt::Dynamic);
            }
        }
    }
    for (U32 i = 0; i < ir_stmt_count(program); ++i) stmt_div[i] = saved_div[i];
    for (U32 i = 0; i < ir_stmt_count(program); ++i) {
        if (stmt_div[i] != static_cast<U8>(BindTime::Static)) continue;
        U32 dst = nix(program, ir_stmt_dst(program, IrStore::make_stmt(i)));
        if (dst < ncount(program) && ir_stmt_op(program, IrStore::make_stmt(i)) != static_cast<U8>(StmtOp::Store) && ir_stmt_op(program, IrStore::make_stmt(i)) != static_cast<U8>(StmtOp::Label)) name_bt[dst] = static_cast<U8>(Bt::Static);
    }
    Status finite = mark_finite_and_dead(program, reachable, name_bt, stmt_div);
    if (finite != Status::Ok) return finite;
    Status growing = mark_growing_params(program, reach_sprite, param_div, name_bt, stmt_div);
    if (growing != Status::Ok) return growing;
    U8* poly_static = static_cast<U8*>(arena_alloc(program_arena(program), ir_stmt_count(program) + 1u, 1));
    if (poly_static == nullptr) return Status::Full;
    for (U32 i = 0; i < ir_stmt_count(program); ++i) poly_static[i] = (ir_stmt_op(program, IrStore::make_stmt(i)) == static_cast<U8>(StmtOp::Call) && stmt_div[i] == static_cast<U8>(BindTime::Static)) ? 1 : 0;
    for (U32 s = 0; s < ir_sprite_count(program); ++s) {
        if (!reach_sprite[s]) continue;
        Status st = analyze_division_unit(program, IrStore::stmt(ir_sprite_entry(program, IrStore::make_sprite(s))), IrStore::param(ir_sprite_param_begin(program, IrStore::make_sprite(s))), ir_sprite_param_count(program, IrStore::make_sprite(s)), param_div, slot_div, stmt_div, name_bt, live_buf);
        if (st != Status::Ok) return st;
    }
    for (U32 i = 0; i < ir_stmt_count(program); ++i) {
        if (!poly_static[i]) continue;
        stmt_div[i] = static_cast<U8>(BindTime::Static);
        U32 dst = nix(program, ir_stmt_dst(program, IrStore::make_stmt(i)));
        if (dst < ncount(program)) name_bt[dst] = static_cast<U8>(Bt::Static);
    }
    for (U32 i = 0; i < ir_slot_count(program); ++i) slot_bt[i] = slot_div[i] == static_cast<U8>(BindTime::Static) ? static_cast<U8>(Bt::Static) : static_cast<U8>(Bt::Dynamic);
    Status cong = congruent_division(program, reachable, name_bt, slot_bt, stmt_div, nullptr);
    if (cong != Status::Ok) return cong;
    stamp_stmt_flags(program, stmt_div);
    stamp_call_flags(program, stmt_div, name_bt);
    cong = congruent_division(program, reachable, name_bt, slot_bt, stmt_div, nullptr);
    if (cong != Status::Ok) return cong;
    stamp_stmt_flags(program, stmt_div);
    stamp_call_flags(program, stmt_div, name_bt);
    for (U32 i = 0; i < ir_stmt_count(program); ++i) {
        if (stmt_has_flag(ir_stmt_flags(program, IrStore::make_stmt(i)), DemandStatic) && stmt_div[i] != static_cast<U8>(BindTime::Static)) return Status::BadArg;
        if (!stmt_has_flag(ir_stmt_flags(program, IrStore::make_stmt(i)), FlagDynamic)) continue;
        Bool lift = false;
        if (IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(i))) < ir_atom_count(program)) {
            U8 aop = ir_atom_op(program, IrStore::make_atom(IrStore::atom(ir_stmt_a_atom(program, IrStore::make_stmt(i)))));
            if (aop == static_cast<U8>(AtomOp::Int) || aop == static_cast<U8>(AtomOp::Bool) || aop == static_cast<U8>(AtomOp::Float)) lift = true;
        }
        if (IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(i))) < ir_atom_count(program)) {
            U8 bop = ir_atom_op(program, IrStore::make_atom(IrStore::atom(ir_stmt_b_atom(program, IrStore::make_stmt(i)))));
            if (bop == static_cast<U8>(AtomOp::Int) || bop == static_cast<U8>(AtomOp::Bool) || bop == static_cast<U8>(AtomOp::Float)) lift = true;
        }
        if (lift) ir_or_stmt_flags(program, IrStore::make_stmt(i), FlagLift);
    }
    return Status::Ok;
}

Status program_bta(ArcState* st, ParseError* error) noexcept {
    if (st == nullptr) return Status::BadArg;
    return program_bta_tables(&st->program, error);
}

Status program_check(ArcState* st) noexcept { return program_bta(st, nullptr); }

} // namespace pe
