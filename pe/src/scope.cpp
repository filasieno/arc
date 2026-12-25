#include "pe/scope.hpp"

namespace pe {

// Scope graph (Visser):
// 1. Build loads names and scopes, then writes SoA columns for scopes, decls,
//    parent edges, and references.
// 2. Resolution walks the parent-edge column from the reference scope and loads
//    declaration name and namespace only on each candidate scope.
// 3. The first matching declaration is the resolved name. Its type column is
//    loaded only after that hit. Lexical parent edges are the only edge label.

static Status grow_bytes(Arena* arena, Void** ptr, U32 elem, U32 old_cap, U32 new_cap) noexcept {
    Void* next = arena_alloc(arena, static_cast<Size>(elem) * new_cap, 16);
    if (next == nullptr) return Status::Full;
    mem_set(next, 0, static_cast<Size>(elem) * new_cap);
    if (*ptr != nullptr && old_cap != 0) mem_copy(next, *ptr, static_cast<Size>(elem) * old_cap);
    *ptr = next;
    return Status::Ok;
}

static U32 next_cap(U32 cap) noexcept { return cap == 0 ? 8u : cap * 2u; }

static Void scope_error(ParseError* error, const Char* msg) noexcept {
    if (error == nullptr || error->message[0] != 0) return;
    U32 n = 0;
    while (msg[n] != 0 && n + 1u < sizeof(error->message)) {
        error->message[n] = msg[n];
        ++n;
    }
    error->message[n] = 0;
}

Status scope_init(ScopeGraph* graph, Arena* arena) noexcept {
    if (graph == nullptr || arena == nullptr) return Status::BadArg;
    mem_set(graph, 0, sizeof(ScopeGraph));
    graph->arena = arena;
    graph->root = kNone;
    return Status::Ok;
}

static Status ensure_scopes(ScopeGraph* graph) noexcept {
    if (graph->scope_count < graph->scope_cap) return Status::Ok;
    U32 cap = next_cap(graph->scope_cap);
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->scope_parent), sizeof(U32), graph->scope_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->scope_kind), sizeof(U8), graph->scope_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->scope_unit), sizeof(U32), graph->scope_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->scope_decl), sizeof(U32), graph->scope_cap, cap) != Status::Ok) return Status::Full;
    graph->scope_cap = cap;
    return Status::Ok;
}

static Status ensure_decls(ScopeGraph* graph) noexcept {
    if (graph->decl_count < graph->decl_cap) return Status::Ok;
    U32 cap = next_cap(graph->decl_cap);
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->decl_scope), sizeof(U32), graph->decl_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->decl_name), sizeof(U32), graph->decl_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->decl_ns), sizeof(U8), graph->decl_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->decl_kind), sizeof(U8), graph->decl_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->decl_type), sizeof(U8), graph->decl_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->decl_target), sizeof(U32), graph->decl_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->decl_next), sizeof(U32), graph->decl_cap, cap) != Status::Ok) return Status::Full;
    graph->decl_cap = cap;
    return Status::Ok;
}

static Status ensure_edges(ScopeGraph* graph) noexcept {
    if (graph->edge_count < graph->edge_cap) return Status::Ok;
    U32 cap = next_cap(graph->edge_cap);
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->edge_from), sizeof(U32), graph->edge_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->edge_to), sizeof(U32), graph->edge_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->edge_label), sizeof(U8), graph->edge_cap, cap) != Status::Ok) return Status::Full;
    graph->edge_cap = cap;
    return Status::Ok;
}

static Status ensure_refs(ScopeGraph* graph) noexcept {
    if (graph->ref_count < graph->ref_cap) return Status::Ok;
    U32 cap = next_cap(graph->ref_cap);
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->ref_scope), sizeof(U32), graph->ref_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->ref_name), sizeof(U32), graph->ref_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->ref_ns), sizeof(U8), graph->ref_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->ref_decl), sizeof(U32), graph->ref_cap, cap) != Status::Ok) return Status::Full;
    graph->ref_cap = cap;
    return Status::Ok;
}

static U32 add_scope(ScopeGraph* graph, U32 parent, ScopeKind kind, U32 unit) noexcept {
    if (ensure_scopes(graph) != Status::Ok) return kNone;
    U32 id = graph->scope_count++;
    graph->scope_parent[id] = parent;
    graph->scope_kind[id] = static_cast<U8>(kind);
    graph->scope_unit[id] = unit;
    graph->scope_decl[id] = kNone;
    if (parent != kNone) {
        if (ensure_edges(graph) != Status::Ok) return kNone;
        U32 edge = graph->edge_count++;
        graph->edge_from[edge] = id;
        graph->edge_to[edge] = parent;
        graph->edge_label[edge] = static_cast<U8>(EdgeLabel::Parent);
    }
    return id;
}

static U32 scope_decl_in(const ScopeGraph* graph, U32 scope, U32 name, U8 ns) noexcept {
    if (scope >= graph->scope_count) return kNone;
    for (U32 decl = graph->scope_decl[scope]; decl != kNone; decl = graph->decl_next[decl]) {
        if (graph->decl_name[decl] == name && graph->decl_ns[decl] == ns) return decl;
    }
    return kNone;
}

static U32 add_decl(ScopeGraph* graph, U32 scope, U32 name, NameNs ns, DeclKind kind, U8 type, U32 target) noexcept {
    U32 existing = scope_decl_in(graph, scope, name, static_cast<U8>(ns));
    if (existing != kNone) return existing;
    if (ensure_decls(graph) != Status::Ok) return kNone;
    U32 id = graph->decl_count++;
    graph->decl_scope[id] = scope;
    graph->decl_name[id] = name;
    graph->decl_ns[id] = static_cast<U8>(ns);
    graph->decl_kind[id] = static_cast<U8>(kind);
    graph->decl_type[id] = type;
    graph->decl_target[id] = target;
    graph->decl_next[id] = graph->scope_decl[scope];
    graph->scope_decl[scope] = id;
    return id;
}

static Status add_ref(ScopeGraph* graph, U32 scope, U32 name, NameNs ns) noexcept {
    if (ensure_refs(graph) != Status::Ok) return Status::Full;
    U32 id = graph->ref_count++;
    graph->ref_scope[id] = scope;
    graph->ref_name[id] = name;
    graph->ref_ns[id] = static_cast<U8>(ns);
    graph->ref_decl[id] = kNone;
    return Status::Ok;
}

U32 scope_resolve(const Program* program, U32 scope, U32 name, NameNs ns) noexcept {
    if (program == nullptr || program->names == nullptr) return kNone;
    const ScopeGraph* graph = program->names;
    U32 at = scope;
    U32 guard = 0;
    while (at != kNone && at < graph->scope_count && guard++ < graph->scope_count + 1u) {
        U32 decl = scope_decl_in(graph, at, name, static_cast<U8>(ns));
        if (decl != kNone) return decl;
        U32 parent = kNone;
        for (U32 e = 0; e < graph->edge_count; ++e) {
            if (graph->edge_from[e] == at && graph->edge_label[e] == static_cast<U8>(EdgeLabel::Parent)) {
                parent = graph->edge_to[e];
                break;
            }
        }
        at = parent;
    }
    return kNone;
}

Bool scope_name_type(const Program* program, U32 scope, U32 name, U8* type) noexcept {
    U32 decl = scope_resolve(program, scope, name, NameNs::Value);
    if (decl == kNone || program->names == nullptr) return false;
    U32 target = program->names->decl_target[decl];
    if (program->names->decl_kind[decl] == static_cast<U8>(DeclKind::Local) && target < program->stmt_count) {
        *type = program->stmt_type[target];
        return true;
    }
    *type = program->names->decl_type[decl];
    return true;
}

Bool scope_name_class(const Program* program, U32 scope, U32 name, U32* cls) noexcept {
    if (program == nullptr || program->names == nullptr || cls == nullptr) return false;
    U32 decl = scope_resolve(program, scope, name, NameNs::Value);
    if (decl == kNone) return false;
    U8 kind = program->names->decl_kind[decl];
    U32 target = program->names->decl_target[decl];
    if (kind == static_cast<U8>(DeclKind::Param)) {
        if (target >= program->param_count || program->param_type[target] != static_cast<U8>(Type::Frame)) return false;
        *cls = program->param_class[target];
        return *cls < program->class_count;
    }
    if (kind == static_cast<U8>(DeclKind::Local)) {
        if (target >= program->stmt_count || program->stmt_type[target] != static_cast<U8>(Type::Frame)) return false;
        *cls = program->stmt_c[target];
        return *cls < program->class_count;
    }
    return false;
}

U32 scope_unit(const Program* program, U8 unit_kind, U32 unit) noexcept {
    if (program == nullptr || program->names == nullptr) return kNone;
    if (unit_kind == static_cast<U8>(UnitKind::Routine)) {
        if (unit >= program->routine_count) return kNone;
        return program->names->routine_scope[unit];
    }
    if (unit >= program->sprite_count) return kNone;
    return program->names->sprite_scope[unit];
}

static Status declare_unit_locals(Program* program, U32 entry, U32 scope, ParseError* error) noexcept {
    U8* seen = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    U32 cap = program->stmt_count + 1u;
    U32* stack = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * cap, 4));
    if (seen == nullptr || stack == nullptr) return Status::Full;
    mem_set(seen, 0, program->stmt_count);
    U32 sp = 0;
    if (entry != kNone && entry < program->stmt_count) {
        seen[entry] = 1;
        stack[sp++] = entry;
    }
    while (sp != 0) {
        U32 pc = stack[--sp];
        if (pc == kNone || pc >= program->stmt_count) continue;
        U8 op = program->stmt_op[pc];
        if (op == static_cast<U8>(StmtOp::Label)) {
            if (add_decl(program->names, scope, program->stmt_dst[pc], NameNs::Label, DeclKind::Label, 0, pc) == kNone) return Status::Full;
        } else if (program->stmt_dst[pc] != kNone && op != static_cast<U8>(StmtOp::Store)) {
            U32 existing = scope_decl_in(program->names, scope, program->stmt_dst[pc], static_cast<U8>(NameNs::Value));
            if (existing != kNone && program->names->decl_kind[existing] != static_cast<U8>(DeclKind::Local)) {
                scope_error(error, "name already declared in this scope");
                return Status::Parse;
            }
            if (add_decl(program->names, scope, program->stmt_dst[pc], NameNs::Value, DeclKind::Local, program->stmt_type[pc], pc) == kNone) return Status::Full;
        }
        U32 edges[3] = {kNone, kNone, kNone};
        U32 edge_n = 0;
        if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
            edges[edge_n++] = program->stmt_b[pc];
            edges[edge_n++] = program->stmt_c[pc];
        } else if (op == static_cast<U8>(StmtOp::Jmp)) {
            if (program->stmt_b[pc] < program->stmt_count) edges[edge_n++] = program->stmt_b[pc];
            else if (program->stmt_a[pc] != kNone && add_ref(program->names, scope, program->stmt_a[pc], NameNs::Label) != Status::Ok) return Status::Full;
        }
        if (program->stmt_next[pc] != kNone) edges[edge_n++] = program->stmt_next[pc];
        for (U32 e = 0; e < edge_n; ++e) {
            U32 next = edges[e];
            if (next >= program->stmt_count || seen[next] || sp >= cap) continue;
            seen[next] = 1;
            stack[sp++] = next;
        }
        if (op == static_cast<U8>(StmtOp::Br)) {
            if (program->stmt_b[pc] >= program->stmt_count && add_ref(program->names, scope, program->stmt_b[pc], NameNs::Label) != Status::Ok) return Status::Full;
            if (program->stmt_c[pc] >= program->stmt_count && add_ref(program->names, scope, program->stmt_c[pc], NameNs::Label) != Status::Ok) return Status::Full;
        }
    }
    return Status::Ok;
}

static Status add_atom_ref(Program* program, U32 scope, U32 atom) noexcept {
    if (atom == kNone || atom >= program->atom_count) return Status::Ok;
    if (program->atom_op[atom] == static_cast<U8>(AtomOp::Slot)) {
        U32 frame = program->atom_frame[atom];
        if (frame != kNone && add_ref(program->names, scope, frame, NameNs::Value) != Status::Ok) return Status::Full;
        return Status::Ok;
    }
    if (program->atom_op[atom] == static_cast<U8>(AtomOp::Buf)) {
        U32 buf = static_cast<U32>(program->atom_payload[atom]);
        if (buf >= program->buf_count) return Status::Ok;
        return add_ref(program->names, program->names->root, program->buf_name[buf], NameNs::Buffer);
    }
    if (program->atom_op[atom] != static_cast<U8>(AtomOp::Local)) return Status::Ok;
    return add_ref(program->names, scope, static_cast<U32>(program->atom_payload[atom]), NameNs::Value);
}

static Status collect_unit_refs(Program* program, U32 entry, U32 scope) noexcept {
    U8* seen = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    U32 cap = program->stmt_count + 1u;
    U32* stack = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * cap, 4));
    if (seen == nullptr || stack == nullptr) return Status::Full;
    mem_set(seen, 0, program->stmt_count);
    U32 sp = 0;
    if (entry != kNone && entry < program->stmt_count) {
        seen[entry] = 1;
        stack[sp++] = entry;
    }
    while (sp != 0) {
        U32 pc = stack[--sp];
        if (pc == kNone || pc >= program->stmt_count) continue;
        U8 op = program->stmt_op[pc];
        if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
            if (add_atom_ref(program, scope, program->stmt_a[pc]) != Status::Ok) return Status::Full;
        } else if (op != static_cast<U8>(StmtOp::Jmp)) {
            if (add_atom_ref(program, scope, program->stmt_a[pc]) != Status::Ok) return Status::Full;
            if (add_atom_ref(program, scope, program->stmt_b[pc]) != Status::Ok) return Status::Full;
        }
        if ((op == static_cast<U8>(StmtOp::AddrStore) || op == static_cast<U8>(StmtOp::Select)) && add_atom_ref(program, scope, program->stmt_c[pc]) != Status::Ok) return Status::Full;
        if (op == static_cast<U8>(StmtOp::Comma) && add_atom_ref(program, scope, program->stmt_b[pc]) != Status::Ok) return Status::Full;
        for (U32 i = 0; i < program->stmt_arg_count[pc]; ++i) {
            if (add_atom_ref(program, scope, program->arg_atom[program->stmt_arg_begin[pc] + i]) != Status::Ok) return Status::Full;
        }
        if (op == static_cast<U8>(StmtOp::Call) && program->stmt_c[pc] < program->routine_count) {
            if (add_ref(program->names, program->names->root, program->routine_name[program->stmt_c[pc]], NameNs::Routine) != Status::Ok) return Status::Full;
        }
        if (op == static_cast<U8>(StmtOp::Tail) && program->stmt_c[pc] < program->sprite_count) {
            if (add_ref(program->names, program->names->root, program->sprite_name[program->stmt_c[pc]], NameNs::Sprite) != Status::Ok) return Status::Full;
        }
        if ((op == static_cast<U8>(StmtOp::Alloc) || (op == static_cast<U8>(StmtOp::Let) && program->stmt_type[pc] == static_cast<U8>(Type::Frame))) && program->stmt_c[pc] < program->class_count) {
            if (add_ref(program->names, program->names->root, program->class_name[program->stmt_c[pc]], NameNs::Type) != Status::Ok) return Status::Full;
        }
        if (op == static_cast<U8>(StmtOp::Jmp) && program->stmt_b[pc] < program->stmt_count) {
            if (add_ref(program->names, scope, program->stmt_dst[program->stmt_b[pc]], NameNs::Label) != Status::Ok) return Status::Full;
        }
        if (op == static_cast<U8>(StmtOp::Br)) {
            if (program->stmt_b[pc] < program->stmt_count && add_ref(program->names, scope, program->stmt_dst[program->stmt_b[pc]], NameNs::Label) != Status::Ok) return Status::Full;
            if (program->stmt_c[pc] < program->stmt_count && add_ref(program->names, scope, program->stmt_dst[program->stmt_c[pc]], NameNs::Label) != Status::Ok) return Status::Full;
        }
        U32 edges[3] = {kNone, kNone, kNone};
        U32 edge_n = 0;
        if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
            edges[edge_n++] = program->stmt_b[pc];
            edges[edge_n++] = program->stmt_c[pc];
        } else if (op == static_cast<U8>(StmtOp::Jmp)) {
            edges[edge_n++] = program->stmt_b[pc];
        }
        if (program->stmt_next[pc] != kNone) edges[edge_n++] = program->stmt_next[pc];
        for (U32 e = 0; e < edge_n; ++e) {
            U32 next = edges[e];
            if (next >= program->stmt_count || seen[next] || sp >= cap) continue;
            seen[next] = 1;
            stack[sp++] = next;
        }
    }
    return Status::Ok;
}

Status scope_build(Program* program, ParseError* error) noexcept {
    if (program == nullptr || program->names == nullptr) return Status::BadArg;
    ScopeGraph* graph = program->names;
    if (scope_init(graph, program->arena) != Status::Ok) return Status::Full;
    graph->routine_scope = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->routine_count + 1u), 4));
    graph->sprite_scope = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->sprite_count + 1u), 4));
    if (graph->routine_scope == nullptr || graph->sprite_scope == nullptr) return Status::Full;
    graph->root = add_scope(graph, kNone, ScopeKind::Root, kNone);
    if (graph->root == kNone) return Status::Full;

    for (U32 c = 0; c < program->class_count; ++c) {
        if (scope_decl_in(graph, graph->root, program->class_name[c], static_cast<U8>(NameNs::Type)) != kNone) {
            scope_error(error, "duplicate sprite class");
            return Status::Parse;
        }
        if (add_decl(graph, graph->root, program->class_name[c], NameNs::Type, DeclKind::Class, static_cast<U8>(Type::Frame), c) == kNone) return Status::Full;
    }
    for (U32 b = 0; b < program->buf_count; ++b) {
        if (scope_decl_in(graph, graph->root, program->buf_name[b], static_cast<U8>(NameNs::Buffer)) != kNone) {
            scope_error(error, "duplicate buffer");
            return Status::Parse;
        }
        if (add_decl(graph, graph->root, program->buf_name[b], NameNs::Buffer, DeclKind::Buffer, static_cast<U8>(Type::Buffer), b) == kNone) return Status::Full;
    }
    for (U32 r = 0; r < program->routine_count; ++r) {
        if (scope_decl_in(graph, graph->root, program->routine_name[r], static_cast<U8>(NameNs::Routine)) != kNone || scope_decl_in(graph, graph->root, program->routine_name[r], static_cast<U8>(NameNs::Sprite)) != kNone) {
            scope_error(error, "duplicate name");
            return Status::Parse;
        }
        if (add_decl(graph, graph->root, program->routine_name[r], NameNs::Routine, DeclKind::Routine, program->routine_result[r], r) == kNone) return Status::Full;
        U32 scope = add_scope(graph, graph->root, ScopeKind::Routine, r);
        if (scope == kNone) return Status::Full;
        graph->routine_scope[r] = scope;
        for (U32 i = 0; i < program->routine_param_count[r]; ++i) {
            U32 at = program->routine_param_begin[r] + i;
            if (add_decl(graph, scope, program->param_name[at], NameNs::Value, DeclKind::Param, program->param_type[at], at) == kNone) return Status::Full;
        }
    }
    for (U32 s = 0; s < program->sprite_count; ++s) {
        if (scope_decl_in(graph, graph->root, program->sprite_name[s], static_cast<U8>(NameNs::Sprite)) != kNone || scope_decl_in(graph, graph->root, program->sprite_name[s], static_cast<U8>(NameNs::Routine)) != kNone) {
            scope_error(error, "duplicate name");
            return Status::Parse;
        }
        if (add_decl(graph, graph->root, program->sprite_name[s], NameNs::Sprite, DeclKind::Sprite, static_cast<U8>(Type::Frame), s) == kNone) return Status::Full;
        U32 scope = add_scope(graph, graph->root, ScopeKind::Sprite, s);
        if (scope == kNone) return Status::Full;
        graph->sprite_scope[s] = scope;
        for (U32 i = 0; i < program->sprite_param_count[s]; ++i) {
            U32 at = program->sprite_param_begin[s] + i;
            if (add_decl(graph, scope, program->param_name[at], NameNs::Value, DeclKind::Param, program->param_type[at], at) == kNone) return Status::Full;
        }
        for (U32 i = 0; i < program->slot_count; ++i) {
            if (program->slot_sprite[i] != s) continue;
            if (add_decl(graph, scope, program->slot_name[i], NameNs::Value, DeclKind::Slot, program->slot_type[i], i) == kNone) return Status::Full;
        }
        if (program->sprite_class[s] < program->class_count) {
            if (add_ref(graph, graph->root, program->class_name[program->sprite_class[s]], NameNs::Type) != Status::Ok) return Status::Full;
        }
    }

    for (U32 r = 0; r < program->routine_count; ++r) {
        Status st = declare_unit_locals(program, program->routine_entry[r], graph->routine_scope[r], error);
        if (st != Status::Ok) return st;
        st = collect_unit_refs(program, program->routine_entry[r], graph->routine_scope[r]);
        if (st != Status::Ok) return st;
    }
    for (U32 s = 0; s < program->sprite_count; ++s) {
        Status st = declare_unit_locals(program, program->sprite_entry[s], graph->sprite_scope[s], error);
        if (st != Status::Ok) return st;
        st = collect_unit_refs(program, program->sprite_entry[s], graph->sprite_scope[s]);
        if (st != Status::Ok) return st;
    }

    for (U32 i = 0; i < graph->ref_count; ++i) {
        U32 decl = scope_resolve(program, graph->ref_scope[i], graph->ref_name[i], static_cast<NameNs>(graph->ref_ns[i]));
        if (decl == kNone) {
            scope_error(error, "unresolved name");
            return Status::Parse;
        }
        graph->ref_decl[i] = decl;
    }
    return Status::Ok;
}

} // namespace pe
