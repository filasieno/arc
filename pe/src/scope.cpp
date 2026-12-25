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

U32 scope_resolve(const Ast* ast, U32 scope, U32 name, NameNs ns) noexcept {
    if (ast == nullptr || ast->names == nullptr) return kNone;
    const ScopeGraph* graph = ast->names;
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

Bool scope_name_type(const Ast* ast, U32 scope, U32 name, U8* type) noexcept {
    U32 decl = scope_resolve(ast, scope, name, NameNs::Value);
    if (decl == kNone || ast->names == nullptr) return false;
    U32 target = ast->names->decl_target[decl];
    if (ast->names->decl_kind[decl] == static_cast<U8>(DeclKind::Local) && target < ast->stmt_count) {
        *type = ast->stmt_type[target];
        return true;
    }
    *type = ast->names->decl_type[decl];
    return true;
}

Bool scope_name_class(const Ast* ast, U32 scope, U32 name, U32* cls) noexcept {
    if (ast == nullptr || ast->names == nullptr || cls == nullptr) return false;
    U32 decl = scope_resolve(ast, scope, name, NameNs::Value);
    if (decl == kNone) return false;
    U8 kind = ast->names->decl_kind[decl];
    U32 target = ast->names->decl_target[decl];
    if (kind == static_cast<U8>(DeclKind::Param)) {
        if (target >= ast->param_count || ast->param_type[target] != static_cast<U8>(AstType::Frame)) return false;
        *cls = ast->param_class[target];
        return *cls < ast->class_count;
    }
    if (kind == static_cast<U8>(DeclKind::Local)) {
        if (target >= ast->stmt_count || ast->stmt_type[target] != static_cast<U8>(AstType::Frame)) return false;
        *cls = ast_find_class(ast, ast->stmt_c[target]);
        return *cls != kNone;
    }
    return false;
}

U32 scope_unit(const Ast* ast, U8 unit_kind, U32 unit) noexcept {
    if (ast == nullptr || ast->names == nullptr) return kNone;
    if (unit_kind == static_cast<U8>(AstUnitKind::Routine)) {
        if (unit >= ast->routine_count) return kNone;
        return ast->names->routine_scope[unit];
    }
    if (unit >= ast->sprite_count) return kNone;
    return ast->names->sprite_scope[unit];
}

static Status declare_unit_locals(Ast* ast, U32 entry, U32 scope, ParseError* error) noexcept {
    U8* seen = static_cast<U8*>(arena_alloc(ast->arena, ast->stmt_count + 1u, 1));
    U32 cap = ast->stmt_count + 1u;
    U32* stack = static_cast<U32*>(arena_alloc(ast->arena, sizeof(U32) * cap, 4));
    if (seen == nullptr || stack == nullptr) return Status::Full;
    mem_set(seen, 0, ast->stmt_count);
    U32 sp = 0;
    if (entry != kNone && entry < ast->stmt_count) {
        seen[entry] = 1;
        stack[sp++] = entry;
    }
    while (sp != 0) {
        U32 pc = stack[--sp];
        if (pc == kNone || pc >= ast->stmt_count) continue;
        U8 op = ast->stmt_op[pc];
        if (op == static_cast<U8>(AstStmtOp::Label)) {
            if (add_decl(ast->names, scope, ast->stmt_dst[pc], NameNs::Label, DeclKind::Label, 0, pc) == kNone) return Status::Full;
        } else if (ast->stmt_dst[pc] != kNone && op != static_cast<U8>(AstStmtOp::Store)) {
            U32 existing = scope_decl_in(ast->names, scope, ast->stmt_dst[pc], static_cast<U8>(NameNs::Value));
            if (existing != kNone && ast->names->decl_kind[existing] != static_cast<U8>(DeclKind::Local)) {
                scope_error(error, "name already declared in this scope");
                return Status::Parse;
            }
            if (add_decl(ast->names, scope, ast->stmt_dst[pc], NameNs::Value, DeclKind::Local, ast->stmt_type[pc], pc) == kNone) return Status::Full;
        }
        U32 edges[3] = {kNone, kNone, kNone};
        U32 edge_n = 0;
        if (op == static_cast<U8>(AstStmtOp::If) || op == static_cast<U8>(AstStmtOp::Br)) {
            edges[edge_n++] = ast->stmt_b[pc];
            edges[edge_n++] = ast->stmt_c[pc];
        } else if (op == static_cast<U8>(AstStmtOp::Jmp)) {
            if (ast->stmt_b[pc] < ast->stmt_count) edges[edge_n++] = ast->stmt_b[pc];
            else if (ast->stmt_a[pc] != kNone && add_ref(ast->names, scope, ast->stmt_a[pc], NameNs::Label) != Status::Ok) return Status::Full;
        }
        if (ast->stmt_next[pc] != kNone) edges[edge_n++] = ast->stmt_next[pc];
        for (U32 e = 0; e < edge_n; ++e) {
            U32 next = edges[e];
            if (next >= ast->stmt_count || seen[next] || sp >= cap) continue;
            seen[next] = 1;
            stack[sp++] = next;
        }
        if (op == static_cast<U8>(AstStmtOp::Br)) {
            if (ast->stmt_b[pc] >= ast->stmt_count && add_ref(ast->names, scope, ast->stmt_b[pc], NameNs::Label) != Status::Ok) return Status::Full;
            if (ast->stmt_c[pc] >= ast->stmt_count && add_ref(ast->names, scope, ast->stmt_c[pc], NameNs::Label) != Status::Ok) return Status::Full;
        }
    }
    return Status::Ok;
}

static Status add_expr_ref(Ast* ast, U32 scope, U32 expr) noexcept {
    if (expr == kNone || expr >= ast->expr_count) return Status::Ok;
    U8 op = ast->expr_op[expr];
    if (op == static_cast<U8>(ExprOp::Slot)) {
        if (ast->expr_a[expr] < ast->expr_count && ast->expr_op[ast->expr_a[expr]] == static_cast<U8>(ExprOp::Local)) {
            U32 frame = static_cast<U32>(ast->expr_payload[ast->expr_a[expr]]);
            if (add_ref(ast->names, scope, frame, NameNs::Value) != Status::Ok) return Status::Full;
        }
        return Status::Ok;
    }
    if (op == static_cast<U8>(ExprOp::Buf)) {
        U32 buf = static_cast<U32>(ast->expr_payload[expr]);
        if (buf >= ast->buf_count) return Status::Ok;
        return add_ref(ast->names, ast->names->root, ast->buf_name[buf], NameNs::Buffer);
    }
    if (op == static_cast<U8>(ExprOp::Local)) {
        return add_ref(ast->names, scope, static_cast<U32>(ast->expr_payload[expr]), NameNs::Value);
    }
    if (ast->expr_a[expr] < ast->expr_count && add_expr_ref(ast, scope, ast->expr_a[expr]) != Status::Ok) return Status::Full;
    if (ast->expr_b[expr] < ast->expr_count && add_expr_ref(ast, scope, ast->expr_b[expr]) != Status::Ok) return Status::Full;
    if (op == static_cast<U8>(ExprOp::Select)) {
        U32 other = static_cast<U32>(ast->expr_payload[expr]);
        if (other < ast->expr_count && add_expr_ref(ast, scope, other) != Status::Ok) return Status::Full;
    }
    return Status::Ok;
}

static Status collect_unit_refs(Ast* ast, U32 entry, U32 scope) noexcept {
    U8* seen = static_cast<U8*>(arena_alloc(ast->arena, ast->stmt_count + 1u, 1));
    U32 cap = ast->stmt_count + 1u;
    U32* stack = static_cast<U32*>(arena_alloc(ast->arena, sizeof(U32) * cap, 4));
    if (seen == nullptr || stack == nullptr) return Status::Full;
    mem_set(seen, 0, ast->stmt_count);
    U32 sp = 0;
    if (entry != kNone && entry < ast->stmt_count) {
        seen[entry] = 1;
        stack[sp++] = entry;
    }
    while (sp != 0) {
        U32 pc = stack[--sp];
        if (pc == kNone || pc >= ast->stmt_count) continue;
        U8 op = ast->stmt_op[pc];
        if (op == static_cast<U8>(AstStmtOp::If) || op == static_cast<U8>(AstStmtOp::Br)) {
            if (add_expr_ref(ast, scope, ast->stmt_a[pc]) != Status::Ok) return Status::Full;
        } else if (op != static_cast<U8>(AstStmtOp::Jmp) && op != static_cast<U8>(AstStmtOp::Call) && op != static_cast<U8>(AstStmtOp::Tail) && op != static_cast<U8>(AstStmtOp::Alloc) && op != static_cast<U8>(AstStmtOp::Phi) && op != static_cast<U8>(AstStmtOp::BufFree)) {
            if (add_expr_ref(ast, scope, ast->stmt_a[pc]) != Status::Ok) return Status::Full;
            if (add_expr_ref(ast, scope, ast->stmt_b[pc]) != Status::Ok) return Status::Full;
        }
        if (op == static_cast<U8>(AstStmtOp::AddrStore) && add_expr_ref(ast, scope, ast->stmt_c[pc]) != Status::Ok) return Status::Full;
        if (op == static_cast<U8>(AstStmtOp::BufAlloc) || op == static_cast<U8>(AstStmtOp::BufRealloc) || op == static_cast<U8>(AstStmtOp::BufFree)) {
            if (ast->stmt_c[pc] < ast->buf_count && add_ref(ast->names, ast->names->root, ast->buf_name[ast->stmt_c[pc]], NameNs::Buffer) != Status::Ok) return Status::Full;
            if (op != static_cast<U8>(AstStmtOp::BufFree) && add_expr_ref(ast, scope, ast->stmt_a[pc]) != Status::Ok) return Status::Full;
        }
        for (U32 i = 0; i < ast->stmt_arg_count[pc]; ++i) {
            if (add_expr_ref(ast, scope, ast->arg_expr[ast->stmt_arg_begin[pc] + i]) != Status::Ok) return Status::Full;
            if (op == static_cast<U8>(AstStmtOp::Phi) && ast->arg_pred[ast->stmt_arg_begin[pc] + i] != kNone) {
                U32 pred = ast->arg_pred[ast->stmt_arg_begin[pc] + i];
                Bool entry_pred = ast->syms != nullptr && sym_is(ast->syms, sym_from_off(pred), "entry", 5);
                if (!entry_pred && add_ref(ast->names, scope, pred, NameNs::Label) != Status::Ok) return Status::Full;
            }
        }
        if (op == static_cast<U8>(AstStmtOp::Call) && ast->stmt_c[pc] != kNone) {
            if (add_ref(ast->names, ast->names->root, ast->stmt_c[pc], NameNs::Routine) != Status::Ok) return Status::Full;
        }
        if (op == static_cast<U8>(AstStmtOp::Tail) && ast->stmt_c[pc] != kNone) {
            if (ast_find_sprite(ast, ast->stmt_c[pc]) != kNone) {
                if (add_ref(ast->names, ast->names->root, ast->stmt_c[pc], NameNs::Sprite) != Status::Ok) return Status::Full;
            } else if (add_ref(ast->names, scope, ast->stmt_c[pc], NameNs::Value) != Status::Ok) return Status::Full;
        }
        if ((op == static_cast<U8>(AstStmtOp::Alloc) || (op == static_cast<U8>(AstStmtOp::Let) && ast->stmt_type[pc] == static_cast<U8>(AstType::Frame))) && ast->stmt_c[pc] != kNone) {
            if (add_ref(ast->names, ast->names->root, ast->stmt_c[pc], NameNs::Type) != Status::Ok) return Status::Full;
        }
        if (op == static_cast<U8>(AstStmtOp::Jmp) && ast->stmt_a[pc] != kNone) {
            if (add_ref(ast->names, scope, ast->stmt_a[pc], NameNs::Label) != Status::Ok) return Status::Full;
        }
        if (op == static_cast<U8>(AstStmtOp::Br)) {
            if (ast->stmt_b[pc] != kNone && add_ref(ast->names, scope, ast->stmt_b[pc], NameNs::Label) != Status::Ok) return Status::Full;
            if (ast->stmt_c[pc] != kNone && add_ref(ast->names, scope, ast->stmt_c[pc], NameNs::Label) != Status::Ok) return Status::Full;
        }
        U32 edges[3] = {kNone, kNone, kNone};
        U32 edge_n = 0;
        if (op == static_cast<U8>(AstStmtOp::If) || op == static_cast<U8>(AstStmtOp::Br)) {
            edges[edge_n++] = ast->stmt_b[pc];
            edges[edge_n++] = ast->stmt_c[pc];
        } else if (op == static_cast<U8>(AstStmtOp::Jmp)) {
            edges[edge_n++] = ast->stmt_b[pc];
        }
        if (ast->stmt_next[pc] != kNone) edges[edge_n++] = ast->stmt_next[pc];
        for (U32 e = 0; e < edge_n; ++e) {
            U32 next = edges[e];
            if (next >= ast->stmt_count || seen[next] || sp >= cap) continue;
            seen[next] = 1;
            stack[sp++] = next;
        }
    }
    return Status::Ok;
}

Status scope_build(Ast* ast, ParseError* error) noexcept {
    if (ast == nullptr || ast->names == nullptr) return Status::BadArg;
    ScopeGraph* graph = ast->names;
    if (scope_init(graph, ast->arena) != Status::Ok) return Status::Full;
    graph->routine_scope = static_cast<U32*>(arena_alloc(ast->arena, sizeof(U32) * (ast->routine_count + 1u), 4));
    graph->sprite_scope = static_cast<U32*>(arena_alloc(ast->arena, sizeof(U32) * (ast->sprite_count + 1u), 4));
    if (graph->routine_scope == nullptr || graph->sprite_scope == nullptr) return Status::Full;
    graph->root = add_scope(graph, kNone, ScopeKind::Root, kNone);
    if (graph->root == kNone) return Status::Full;

    for (U32 c = 0; c < ast->class_count; ++c) {
        if (scope_decl_in(graph, graph->root, ast->class_name[c], static_cast<U8>(NameNs::Type)) != kNone) {
            scope_error(error, "duplicate sprite class");
            return Status::Parse;
        }
        if (add_decl(graph, graph->root, ast->class_name[c], NameNs::Type, DeclKind::Class, static_cast<U8>(AstType::Frame), c) == kNone) return Status::Full;
    }
    for (U32 b = 0; b < ast->buf_count; ++b) {
        if (scope_decl_in(graph, graph->root, ast->buf_name[b], static_cast<U8>(NameNs::Buffer)) != kNone) {
            scope_error(error, "duplicate buffer");
            return Status::Parse;
        }
        if (add_decl(graph, graph->root, ast->buf_name[b], NameNs::Buffer, DeclKind::Buffer, static_cast<U8>(AstType::Buffer), b) == kNone) return Status::Full;
    }
    for (U32 r = 0; r < ast->routine_count; ++r) {
        if (scope_decl_in(graph, graph->root, ast->routine_name[r], static_cast<U8>(NameNs::Routine)) != kNone || scope_decl_in(graph, graph->root, ast->routine_name[r], static_cast<U8>(NameNs::Sprite)) != kNone) {
            scope_error(error, "duplicate name");
            return Status::Parse;
        }
        if (add_decl(graph, graph->root, ast->routine_name[r], NameNs::Routine, DeclKind::Routine, ast->routine_result[r], r) == kNone) return Status::Full;
        U32 scope = add_scope(graph, graph->root, ScopeKind::Routine, r);
        if (scope == kNone) return Status::Full;
        graph->routine_scope[r] = scope;
        for (U32 i = 0; i < ast->routine_param_count[r]; ++i) {
            U32 at = ast->routine_param_begin[r] + i;
            if (add_decl(graph, scope, ast->param_name[at], NameNs::Value, DeclKind::Param, ast->param_type[at], at) == kNone) return Status::Full;
        }
    }
    for (U32 s = 0; s < ast->sprite_count; ++s) {
        if (scope_decl_in(graph, graph->root, ast->sprite_name[s], static_cast<U8>(NameNs::Sprite)) != kNone || scope_decl_in(graph, graph->root, ast->sprite_name[s], static_cast<U8>(NameNs::Routine)) != kNone) {
            scope_error(error, "duplicate name");
            return Status::Parse;
        }
        if (add_decl(graph, graph->root, ast->sprite_name[s], NameNs::Sprite, DeclKind::Sprite, static_cast<U8>(AstType::Frame), s) == kNone) return Status::Full;
        U32 scope = add_scope(graph, graph->root, ScopeKind::Sprite, s);
        if (scope == kNone) return Status::Full;
        graph->sprite_scope[s] = scope;
        for (U32 i = 0; i < ast->sprite_param_count[s]; ++i) {
            U32 at = ast->sprite_param_begin[s] + i;
            if (add_decl(graph, scope, ast->param_name[at], NameNs::Value, DeclKind::Param, ast->param_type[at], at) == kNone) return Status::Full;
        }
        for (U32 i = 0; i < ast->slot_count; ++i) {
            if (ast->slot_sprite[i] != s) continue;
            if (add_decl(graph, scope, ast->slot_name[i], NameNs::Value, DeclKind::Slot, ast->slot_type[i], i) == kNone) return Status::Full;
        }
        if (ast->sprite_class[s] < ast->class_count) {
            if (add_ref(graph, graph->root, ast->class_name[ast->sprite_class[s]], NameNs::Type) != Status::Ok) return Status::Full;
        }
    }

    for (U32 r = 0; r < ast->routine_count; ++r) {
        Status st = declare_unit_locals(ast, ast->routine_entry[r], graph->routine_scope[r], error);
        if (st != Status::Ok) return st;
        st = collect_unit_refs(ast, ast->routine_entry[r], graph->routine_scope[r]);
        if (st != Status::Ok) return st;
    }
    for (U32 s = 0; s < ast->sprite_count; ++s) {
        Status st = declare_unit_locals(ast, ast->sprite_entry[s], graph->sprite_scope[s], error);
        if (st != Status::Ok) return st;
        st = collect_unit_refs(ast, ast->sprite_entry[s], graph->sprite_scope[s]);
        if (st != Status::Ok) return st;
    }

    for (U32 i = 0; i < graph->ref_count; ++i) {
        U32 decl = scope_resolve(ast, graph->ref_scope[i], graph->ref_name[i], static_cast<NameNs>(graph->ref_ns[i]));
        if (decl == kNone) {
            scope_error(error, "unresolved name");
            return Status::Parse;
        }
        graph->ref_decl[i] = decl;
    }
    return Status::Ok;
}

} // namespace pe
