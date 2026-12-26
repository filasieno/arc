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
    graph->root = kNoScope;
    return Status::Ok;
}

static Status ensure_scopes(ScopeGraph* graph) noexcept {
    if (graph->scope_count < graph->scope_cap) return Status::Ok;
    U32 cap = next_cap(graph->scope_cap);
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->scope_parent), sizeof(ScopeId), graph->scope_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->scope_kind), sizeof(U8), graph->scope_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->scope_unit), sizeof(UnitId), graph->scope_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->scope_decl), sizeof(DefId), graph->scope_cap, cap) != Status::Ok) return Status::Full;
    graph->scope_cap = cap;
    return Status::Ok;
}

static Status ensure_decls(ScopeGraph* graph) noexcept {
    if (graph->decl_count < graph->decl_cap) return Status::Ok;
    U32 cap = next_cap(graph->decl_cap);
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->decl_scope), sizeof(ScopeId), graph->decl_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->decl_name), sizeof(SymId), graph->decl_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->decl_ns), sizeof(U8), graph->decl_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->decl_kind), sizeof(U8), graph->decl_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->decl_type), sizeof(U8), graph->decl_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->decl_target), sizeof(DefTarget), graph->decl_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->decl_next), sizeof(DefId), graph->decl_cap, cap) != Status::Ok) return Status::Full;
    graph->decl_cap = cap;
    return Status::Ok;
}

static Status ensure_edges(ScopeGraph* graph) noexcept {
    if (graph->edge_count < graph->edge_cap) return Status::Ok;
    U32 cap = next_cap(graph->edge_cap);
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->edge_from), sizeof(ScopeId), graph->edge_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->edge_to), sizeof(ScopeId), graph->edge_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->edge_label), sizeof(U8), graph->edge_cap, cap) != Status::Ok) return Status::Full;
    graph->edge_cap = cap;
    return Status::Ok;
}

static Status ensure_refs(ScopeGraph* graph) noexcept {
    if (graph->ref_count < graph->ref_cap) return Status::Ok;
    U32 cap = next_cap(graph->ref_cap);
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->ref_scope), sizeof(ScopeId), graph->ref_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->ref_name), sizeof(SymId), graph->ref_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->ref_ns), sizeof(U8), graph->ref_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(graph->arena, reinterpret_cast<Void**>(&graph->ref_decl), sizeof(DefId), graph->ref_cap, cap) != Status::Ok) return Status::Full;
    graph->ref_cap = cap;
    return Status::Ok;
}

static ScopeId add_scope(ScopeGraph* graph, ScopeId parent, ScopeKind kind, UnitId unit) noexcept {
    if (ensure_scopes(graph) != Status::Ok) return kNoScope;
    ScopeId id = scope_id(graph->scope_count++);
    graph->scope_parent[id.idx] = parent;
    graph->scope_kind[id.idx] = static_cast<U8>(kind);
    graph->scope_unit[id.idx] = unit;
    graph->scope_decl[id.idx] = kNoDef;
    if (!scope_none(parent)) {
        if (ensure_edges(graph) != Status::Ok) return kNoScope;
        EdgeId edge = edge_id(graph->edge_count++);
        graph->edge_from[edge.idx] = id;
        graph->edge_to[edge.idx] = parent;
        graph->edge_label[edge.idx] = static_cast<U8>(EdgeLabel::Parent);
    }
    return id;
}

static DefId scope_decl_in(const ScopeGraph* graph, ScopeId scope, SymId name, U8 ns) noexcept {
    if (scope.idx >= graph->scope_count) return kNoDef;
    for (DefId decl = graph->scope_decl[scope.idx]; !def_none(decl); decl = graph->decl_next[decl.idx]) {
        if (graph->decl_name[decl.idx] == name && graph->decl_ns[decl.idx] == ns) return decl;
    }
    return kNoDef;
}

static DefId add_decl(ScopeGraph* graph, ScopeId scope, SymId name, NameNs ns, DeclKind kind, U8 type, DefTarget target) noexcept {
    DefId existing = scope_decl_in(graph, scope, name, static_cast<U8>(ns));
    if (!def_none(existing)) return existing;
    if (ensure_decls(graph) != Status::Ok) return kNoDef;
    DefId id = def_id(graph->decl_count++);
    graph->decl_scope[id.idx] = scope;
    graph->decl_name[id.idx] = name;
    graph->decl_ns[id.idx] = static_cast<U8>(ns);
    graph->decl_kind[id.idx] = static_cast<U8>(kind);
    graph->decl_type[id.idx] = type;
    graph->decl_target[id.idx] = target;
    graph->decl_next[id.idx] = graph->scope_decl[scope.idx];
    graph->scope_decl[scope.idx] = id;
    return id;
}

static Status add_ref(ScopeGraph* graph, ScopeId scope, SymId name, NameNs ns) noexcept {
    if (ensure_refs(graph) != Status::Ok) return Status::Full;
    UseId id = use_id(graph->ref_count++);
    graph->ref_scope[id.idx] = scope;
    graph->ref_name[id.idx] = name;
    graph->ref_ns[id.idx] = static_cast<U8>(ns);
    graph->ref_decl[id.idx] = kNoDef;
    return Status::Ok;
}

DefId scope_resolve(const Ast* ast, ScopeId scope, SymId name, NameNs ns) noexcept {
    if (ast == nullptr || ast->names == nullptr) return kNoDef;
    const ScopeGraph* graph = ast->names;
    ScopeId at = scope;
    U32 guard = 0;
    while (!scope_none(at) && at.idx < graph->scope_count && guard++ < graph->scope_count + 1u) {
        DefId decl = scope_decl_in(graph, at, name, static_cast<U8>(ns));
        if (!def_none(decl)) return decl;
        ScopeId parent = kNoScope;
        for (U32 e = 0; e < graph->edge_count; ++e) {
            if (graph->edge_from[e] == at && graph->edge_label[e] == static_cast<U8>(EdgeLabel::Parent)) {
                parent = graph->edge_to[e];
                break;
            }
        }
        at = parent;
    }
    return kNoDef;
}

Bool scope_name_type(const Ast* ast, ScopeId scope, SymId name, U8* type) noexcept {
    DefId decl = scope_resolve(ast, scope, name, NameNs::Value);
    if (def_none(decl) || ast->names == nullptr) return false;
    DefTarget target = ast->names->decl_target[decl.idx];
    AstStmtId local = def_target_as_stmt(target);
    if (ast->names->decl_kind[decl.idx] == static_cast<U8>(DeclKind::Local) && ast_stmt_live(ast, local)) {
        *type = ast_stmt_type(ast, local);
        return true;
    }
    *type = ast->names->decl_type[decl.idx];
    return true;
}

Bool scope_name_class(const Ast* ast, ScopeId scope, SymId name, AstClassId* cls) noexcept {
    if (ast == nullptr || ast->names == nullptr || cls == nullptr) return false;
    DefId decl = scope_resolve(ast, scope, name, NameNs::Value);
    if (def_none(decl)) return false;
    U8 kind = ast->names->decl_kind[decl.idx];
    DefTarget target = ast->names->decl_target[decl.idx];
    if (kind == static_cast<U8>(DeclKind::Param)) {
        AstParamId param = def_target_as_param(target);
        if (!ast_param_live(ast, param) || ast_param_type(ast, param) != static_cast<U8>(AstType::Frame)) return false;
        *cls = ast_param_class(ast, param);
        return ast_class_live(ast, *cls);
    }
    if (kind == static_cast<U8>(DeclKind::Local)) {
        AstStmtId local = def_target_as_stmt(target);
        if (!ast_stmt_live(ast, local) || ast_stmt_type(ast, local) != static_cast<U8>(AstType::Frame)) return false;
        *cls = ast_find_class(ast, ast_stmt_sym(ast, local));
        return !ast_class_none(*cls);
    }
    return false;
}

ScopeId scope_unit(const Ast* ast, U8 unit_kind, UnitId unit) noexcept {
    if (ast == nullptr || ast->names == nullptr) return kNoScope;
    if (unit_kind == static_cast<U8>(AstUnitKind::Routine)) {
        AstRoutineId routine = unit_as_routine(unit);
        if (!ast_routine_live(ast, routine)) return kNoScope;
        return ast->names->routine_scope[routine.idx];
    }
    AstSpriteId sprite = unit_as_sprite(unit);
    if (!ast_sprite_live(ast, sprite)) return kNoScope;
    return ast->names->sprite_scope[sprite.idx];
}

static Status declare_unit_locals(Ast* ast, AstStmtId entry, ScopeId scope, ParseError* error) noexcept {
    U8* seen = static_cast<U8*>(arena_alloc(ast->arena, ast->stmt_count + 1u, 1));
    U32 cap = ast->stmt_count + 1u;
    AstStmtId* stack = static_cast<AstStmtId*>(arena_alloc(ast->arena, sizeof(AstStmtId) * cap, 4));
    if (seen == nullptr || stack == nullptr) return Status::Full;
    mem_set(seen, 0, ast->stmt_count);
    U32 sp = 0;
    if (ast_stmt_live(ast, entry)) {
        ast_stmt_mark(seen, entry);
        stack[sp++] = entry;
    }
    while (sp != 0) {
        AstStmtId pc = stack[--sp];
        if (!ast_stmt_live(ast, pc)) continue;
        U8 op = ast_stmt_op(ast, pc);
        if (op == static_cast<U8>(AstStmtOp::Label)) {
            if (def_none(add_decl(ast->names, scope, ast_stmt_dst(ast, pc), NameNs::Label, DeclKind::Label, 0, def_target_stmt(pc)))) return Status::Full;
        } else if (!sym_none(ast_stmt_dst(ast, pc)) && op != static_cast<U8>(AstStmtOp::Store) && op != static_cast<U8>(AstStmtOp::Br)) {
            DefId existing = scope_decl_in(ast->names, scope, ast_stmt_dst(ast, pc), static_cast<U8>(NameNs::Value));
            if (!def_none(existing) && ast->names->decl_kind[existing.idx] != static_cast<U8>(DeclKind::Local)) {
                scope_error(error, "name already declared in this scope");
                return Status::Parse;
            }
            if (def_none(add_decl(ast->names, scope, ast_stmt_dst(ast, pc), NameNs::Value, DeclKind::Local, ast_stmt_type(ast, pc), def_target_stmt(pc)))) return Status::Full;
        }
        AstStmtId edges[3] = {kNoAstStmt, kNoAstStmt, kNoAstStmt};
        U32 edge_n = 0;
        if (op == static_cast<U8>(AstStmtOp::If)) {
            edges[edge_n++] = ast_stmt_b_stmt(ast, pc);
            edges[edge_n++] = ast_stmt_c_stmt(ast, pc);
        } else if (op == static_cast<U8>(AstStmtOp::Jmp)) {
            if (!sym_none(ast_stmt_sym(ast, pc)) && add_ref(ast->names, scope, ast_stmt_sym(ast, pc), NameNs::Label) != Status::Ok) return Status::Full;
        }
        if (!ast_stmt_none(ast_stmt_next(ast, pc))) edges[edge_n++] = ast_stmt_next(ast, pc);
        for (U32 e = 0; e < edge_n; ++e) {
            AstStmtId next = edges[e];
            if (!ast_stmt_live(ast, next) || ast_stmt_marked(seen, next) || sp >= cap) continue;
            ast_stmt_mark(seen, next);
            stack[sp++] = next;
        }
        if (op == static_cast<U8>(AstStmtOp::Br)) {
            if (!sym_none(ast_stmt_sym(ast, pc)) && add_ref(ast->names, scope, ast_stmt_sym(ast, pc), NameNs::Label) != Status::Ok) return Status::Full;
            if (!sym_none(ast_stmt_dst(ast, pc)) && add_ref(ast->names, scope, ast_stmt_dst(ast, pc), NameNs::Label) != Status::Ok) return Status::Full;
        }
    }
    return Status::Ok;
}

static Status add_expr_ref(Ast* ast, ScopeId scope, AstExprId expr) noexcept {
    if (!ast_expr_live(ast, expr)) return Status::Ok;
    U8 op = ast_expr_op(ast, expr);
    if (op == static_cast<U8>(ExprOp::Slot)) {
        AstExprId frame = ast_expr_a(ast, expr);
        if (ast_expr_live(ast, frame) && ast_expr_op(ast, frame) == static_cast<U8>(ExprOp::Local)) {
            if (add_ref(ast->names, scope, ast_expr_name(ast, frame), NameNs::Value) != Status::Ok) return Status::Full;
        }
        return Status::Ok;
    }
    if (op == static_cast<U8>(ExprOp::Buf)) {
        AstBufId buf = ast_expr_buf(ast, expr);
        if (!ast_buf_live(ast, buf)) return Status::Ok;
        return add_ref(ast->names, ast->names->root, ast_buf_name(ast, buf), NameNs::Buffer);
    }
    if (op == static_cast<U8>(ExprOp::Local)) {
        return add_ref(ast->names, scope, ast_expr_name(ast, expr), NameNs::Value);
    }
    if (ast_expr_live(ast, ast_expr_a(ast, expr)) && add_expr_ref(ast, scope, ast_expr_a(ast, expr)) != Status::Ok) return Status::Full;
    if (ast_expr_live(ast, ast_expr_b(ast, expr)) && add_expr_ref(ast, scope, ast_expr_b(ast, expr)) != Status::Ok) return Status::Full;
    if (op == static_cast<U8>(ExprOp::Select)) {
        AstExprId other = ast_expr_select_alt(ast, expr);
        if (ast_expr_live(ast, other) && add_expr_ref(ast, scope, other) != Status::Ok) return Status::Full;
    }
    return Status::Ok;
}

static Status collect_unit_refs(Ast* ast, AstStmtId entry, ScopeId scope) noexcept {
    U8* seen = static_cast<U8*>(arena_alloc(ast->arena, ast->stmt_count + 1u, 1));
    U32 cap = ast->stmt_count + 1u;
    AstStmtId* stack = static_cast<AstStmtId*>(arena_alloc(ast->arena, sizeof(AstStmtId) * cap, 4));
    if (seen == nullptr || stack == nullptr) return Status::Full;
    mem_set(seen, 0, ast->stmt_count);
    U32 sp = 0;
    if (ast_stmt_live(ast, entry)) {
        ast_stmt_mark(seen, entry);
        stack[sp++] = entry;
    }
    while (sp != 0) {
        AstStmtId pc = stack[--sp];
        if (!ast_stmt_live(ast, pc)) continue;
        U8 op = ast_stmt_op(ast, pc);
        if (op == static_cast<U8>(AstStmtOp::If) || op == static_cast<U8>(AstStmtOp::Br)) {
            if (add_expr_ref(ast, scope, ast_stmt_a_expr(ast, pc)) != Status::Ok) return Status::Full;
        } else if (op != static_cast<U8>(AstStmtOp::Jmp) && op != static_cast<U8>(AstStmtOp::Call) && op != static_cast<U8>(AstStmtOp::Tail) && op != static_cast<U8>(AstStmtOp::Alloc) && op != static_cast<U8>(AstStmtOp::Phi) && op != static_cast<U8>(AstStmtOp::BufFree)) {
            if (add_expr_ref(ast, scope, ast_stmt_a_expr(ast, pc)) != Status::Ok) return Status::Full;
            if (add_expr_ref(ast, scope, ast_stmt_b_expr(ast, pc)) != Status::Ok) return Status::Full;
        }
        if (op == static_cast<U8>(AstStmtOp::AddrStore) && add_expr_ref(ast, scope, ast_stmt_c_expr(ast, pc)) != Status::Ok) return Status::Full;
        if (op == static_cast<U8>(AstStmtOp::BufAlloc) || op == static_cast<U8>(AstStmtOp::BufRealloc) || op == static_cast<U8>(AstStmtOp::BufFree)) {
            AstBufId buf = ast_stmt_c_buf(ast, pc);
            if (ast_buf_live(ast, buf) && add_ref(ast->names, ast->names->root, ast_buf_name(ast, buf), NameNs::Buffer) != Status::Ok) return Status::Full;
            if (op != static_cast<U8>(AstStmtOp::BufFree) && add_expr_ref(ast, scope, ast_stmt_a_expr(ast, pc)) != Status::Ok) return Status::Full;
        }
        for (U32 i = 0; i < ast_stmt_arg_count(ast, pc); ++i) {
            AstArgId at = ast_arg_at(ast_stmt_arg_begin(ast, pc), i);
            if (add_expr_ref(ast, scope, ast_arg_expr(ast, at)) != Status::Ok) return Status::Full;
            if (op == static_cast<U8>(AstStmtOp::Phi) && !sym_none(ast_arg_pred(ast, at))) {
                SymId pred = ast_arg_pred(ast, at);
                Bool entry_pred = ast->syms != nullptr && sym_is(ast->syms, pred, "entry", 5);
                if (!entry_pred && add_ref(ast->names, scope, pred, NameNs::Label) != Status::Ok) return Status::Full;
            }
        }
        if (op == static_cast<U8>(AstStmtOp::Call) && !sym_none(ast_stmt_sym(ast, pc))) {
            if (add_ref(ast->names, ast->names->root, ast_stmt_sym(ast, pc), NameNs::Routine) != Status::Ok) return Status::Full;
        }
        if (op == static_cast<U8>(AstStmtOp::Tail) && !sym_none(ast_stmt_sym(ast, pc))) {
            if (!ast_sprite_none(ast_find_sprite(ast, ast_stmt_sym(ast, pc)))) {
                if (add_ref(ast->names, ast->names->root, ast_stmt_sym(ast, pc), NameNs::Sprite) != Status::Ok) return Status::Full;
            } else if (add_ref(ast->names, scope, ast_stmt_sym(ast, pc), NameNs::Value) != Status::Ok) return Status::Full;
        }
        if ((op == static_cast<U8>(AstStmtOp::Alloc) || (op == static_cast<U8>(AstStmtOp::Let) && ast_stmt_type(ast, pc) == static_cast<U8>(AstType::Frame))) && !sym_none(ast_stmt_sym(ast, pc))) {
            if (add_ref(ast->names, ast->names->root, ast_stmt_sym(ast, pc), NameNs::Type) != Status::Ok) return Status::Full;
        }
        if (op == static_cast<U8>(AstStmtOp::Jmp) && !sym_none(ast_stmt_sym(ast, pc))) {
            if (add_ref(ast->names, scope, ast_stmt_sym(ast, pc), NameNs::Label) != Status::Ok) return Status::Full;
        }
        if (op == static_cast<U8>(AstStmtOp::Br)) {
            if (!sym_none(ast_stmt_sym(ast, pc)) && add_ref(ast->names, scope, ast_stmt_sym(ast, pc), NameNs::Label) != Status::Ok) return Status::Full;
            if (!sym_none(ast_stmt_dst(ast, pc)) && add_ref(ast->names, scope, ast_stmt_dst(ast, pc), NameNs::Label) != Status::Ok) return Status::Full;
        }
        AstStmtId edges[3] = {kNoAstStmt, kNoAstStmt, kNoAstStmt};
        U32 edge_n = 0;
        if (op == static_cast<U8>(AstStmtOp::If)) {
            edges[edge_n++] = ast_stmt_b_stmt(ast, pc);
            edges[edge_n++] = ast_stmt_c_stmt(ast, pc);
        }
        if (!ast_stmt_none(ast_stmt_next(ast, pc))) edges[edge_n++] = ast_stmt_next(ast, pc);
        for (U32 e = 0; e < edge_n; ++e) {
            AstStmtId next = edges[e];
            if (!ast_stmt_live(ast, next) || ast_stmt_marked(seen, next) || sp >= cap) continue;
            ast_stmt_mark(seen, next);
            stack[sp++] = next;
        }
    }
    return Status::Ok;
}

Status scope_build(Ast* ast, ParseError* error) noexcept {
    if (ast == nullptr || ast->names == nullptr) return Status::BadArg;
    ScopeGraph* graph = ast->names;
    if (scope_init(graph, ast->arena) != Status::Ok) return Status::Full;
    graph->routine_scope = static_cast<ScopeId*>(arena_alloc(ast->arena, sizeof(ScopeId) * (ast->routine_count + 1u), 4));
    graph->sprite_scope = static_cast<ScopeId*>(arena_alloc(ast->arena, sizeof(ScopeId) * (ast->sprite_count + 1u), 4));
    if (graph->routine_scope == nullptr || graph->sprite_scope == nullptr) return Status::Full;
    graph->root = add_scope(graph, kNoScope, ScopeKind::Root, kNoUnit);
    if (scope_none(graph->root)) return Status::Full;

    for (AstClassId c = ast_class_first(); ast_class_live(ast, c); c = ast_class_succ(c)) {
        if (!def_none(scope_decl_in(graph, graph->root, ast_class_name(ast, c), static_cast<U8>(NameNs::Type)))) {
            scope_error(error, "duplicate sprite class");
            return Status::Parse;
        }
        if (def_none(add_decl(graph, graph->root, ast_class_name(ast, c), NameNs::Type, DeclKind::Class, static_cast<U8>(AstType::Frame), def_target_class(c)))) return Status::Full;
    }
    for (AstBufId b = ast_buf_first(); ast_buf_live(ast, b); b = ast_buf_succ(b)) {
        if (!def_none(scope_decl_in(graph, graph->root, ast_buf_name(ast, b), static_cast<U8>(NameNs::Buffer)))) {
            scope_error(error, "duplicate buffer");
            return Status::Parse;
        }
        if (def_none(add_decl(graph, graph->root, ast_buf_name(ast, b), NameNs::Buffer, DeclKind::Buffer, static_cast<U8>(AstType::Buffer), def_target_buf(b)))) return Status::Full;
    }
    for (AstRoutineId r = ast_routine_first(); ast_routine_live(ast, r); r = ast_routine_succ(r)) {
        if (!def_none(scope_decl_in(graph, graph->root, ast_routine_name(ast, r), static_cast<U8>(NameNs::Routine))) || !def_none(scope_decl_in(graph, graph->root, ast_routine_name(ast, r), static_cast<U8>(NameNs::Sprite)))) {
            scope_error(error, "duplicate name");
            return Status::Parse;
        }
        if (def_none(add_decl(graph, graph->root, ast_routine_name(ast, r), NameNs::Routine, DeclKind::Routine, ast_routine_result(ast, r), def_target_routine(r)))) return Status::Full;
        ScopeId scope = add_scope(graph, graph->root, ScopeKind::Routine, unit_from_routine(r));
        if (scope_none(scope)) return Status::Full;
        graph->routine_scope[r.idx] = scope;
        for (U32 i = 0; i < ast_routine_param_count(ast, r); ++i) {
            AstParamId at = ast_param_at(ast_routine_param_begin(ast, r), i);
            if (def_none(add_decl(graph, scope, ast_param_name(ast, at), NameNs::Value, DeclKind::Param, ast_param_type(ast, at), def_target_param(at)))) return Status::Full;
        }
    }
    for (AstSpriteId s = ast_sprite_first(); ast_sprite_live(ast, s); s = ast_sprite_succ(s)) {
        if (!def_none(scope_decl_in(graph, graph->root, ast_sprite_name(ast, s), static_cast<U8>(NameNs::Sprite))) || !def_none(scope_decl_in(graph, graph->root, ast_sprite_name(ast, s), static_cast<U8>(NameNs::Routine)))) {
            scope_error(error, "duplicate name");
            return Status::Parse;
        }
        if (def_none(add_decl(graph, graph->root, ast_sprite_name(ast, s), NameNs::Sprite, DeclKind::Sprite, static_cast<U8>(AstType::Frame), def_target_sprite(s)))) return Status::Full;
        ScopeId scope = add_scope(graph, graph->root, ScopeKind::Sprite, unit_from_sprite(s));
        if (scope_none(scope)) return Status::Full;
        graph->sprite_scope[s.idx] = scope;
        for (U32 i = 0; i < ast_sprite_param_count(ast, s); ++i) {
            AstParamId at = ast_param_at(ast_sprite_param_begin(ast, s), i);
            if (def_none(add_decl(graph, scope, ast_param_name(ast, at), NameNs::Value, DeclKind::Param, ast_param_type(ast, at), def_target_param(at)))) return Status::Full;
        }
        for (AstSlotId i = ast_slot_first(); ast_slot_live(ast, i); i = ast_slot_succ(i)) {
            if (ast_slot_sprite(ast, i) != s) continue;
            if (def_none(add_decl(graph, scope, ast_slot_name(ast, i), NameNs::Value, DeclKind::Slot, ast_slot_type(ast, i), def_target_slot(i)))) return Status::Full;
        }
        if (ast_class_live(ast, ast_sprite_class(ast, s))) {
            if (add_ref(graph, graph->root, ast_class_name(ast, ast_sprite_class(ast, s)), NameNs::Type) != Status::Ok) return Status::Full;
        }
    }

    for (AstRoutineId r = ast_routine_first(); ast_routine_live(ast, r); r = ast_routine_succ(r)) {
        Status st = declare_unit_locals(ast, ast_routine_entry(ast, r), graph->routine_scope[r.idx], error);
        if (st != Status::Ok) return st;
        st = collect_unit_refs(ast, ast_routine_entry(ast, r), graph->routine_scope[r.idx]);
        if (st != Status::Ok) return st;
    }
    for (AstSpriteId s = ast_sprite_first(); ast_sprite_live(ast, s); s = ast_sprite_succ(s)) {
        Status st = declare_unit_locals(ast, ast_sprite_entry(ast, s), graph->sprite_scope[s.idx], error);
        if (st != Status::Ok) return st;
        st = collect_unit_refs(ast, ast_sprite_entry(ast, s), graph->sprite_scope[s.idx]);
        if (st != Status::Ok) return st;
    }

    for (U32 i = 0; i < graph->ref_count; ++i) {
        DefId decl = scope_resolve(ast, graph->ref_scope[i], graph->ref_name[i], static_cast<NameNs>(graph->ref_ns[i]));
        if (def_none(decl)) {
            scope_error(error, "unresolved name");
            return Status::Parse;
        }
        graph->ref_decl[i] = decl;
    }
    return Status::Ok;
}

} // namespace pe
