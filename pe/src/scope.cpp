#include "pe/api.hpp"
#include "pe/scope.hpp"
#include "scope_store.hpp"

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
    graph->root = ScopeId{};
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
    if (ensure_scopes(graph) != Status::Ok) return ScopeId{};
    ScopeId id = ScopeStore::make_scope(graph->scope_count++);
    graph->scope_parent[ScopeStore::scope(id)] = parent;
    graph->scope_kind[ScopeStore::scope(id)] = static_cast<U8>(kind);
    graph->scope_unit[ScopeStore::scope(id)] = unit;
    graph->scope_decl[ScopeStore::scope(id)] = DefId{};
    if (!scope_none(parent)) {
        if (ensure_edges(graph) != Status::Ok) return ScopeId{};
        EdgeId edge = ScopeStore::make_edge(graph->edge_count++);
        graph->edge_from[ScopeStore::edge(edge)] = id;
        graph->edge_to[ScopeStore::edge(edge)] = parent;
        graph->edge_label[ScopeStore::edge(edge)] = static_cast<U8>(EdgeLabel::Parent);
    }
    return id;
}

static DefId scope_decl_in(const ScopeGraph* graph, ScopeId scope, SymId name, U8 ns) noexcept {
    if (!scope_live(graph, scope)) return DefId{};
    for (DefId decl = graph->scope_decl[ScopeStore::scope(scope)]; !def_none(decl); decl = graph->decl_next[ScopeStore::def(decl)]) {
        if (graph->decl_name[ScopeStore::def(decl)] == name && graph->decl_ns[ScopeStore::def(decl)] == ns) return decl;
    }
    return DefId{};
}

static DefId add_decl(ScopeGraph* graph, ScopeId scope, SymId name, NameNs ns, DeclKind kind, U8 type, DefTarget target) noexcept {
    DefId existing = scope_decl_in(graph, scope, name, static_cast<U8>(ns));
    if (!def_none(existing)) return existing;
    if (ensure_decls(graph) != Status::Ok) return DefId{};
    DefId id = ScopeStore::make_def(graph->decl_count++);
    graph->decl_scope[ScopeStore::def(id)] = scope;
    graph->decl_name[ScopeStore::def(id)] = name;
    graph->decl_ns[ScopeStore::def(id)] = static_cast<U8>(ns);
    graph->decl_kind[ScopeStore::def(id)] = static_cast<U8>(kind);
    graph->decl_type[ScopeStore::def(id)] = type;
    graph->decl_target[ScopeStore::def(id)] = target;
    graph->decl_next[ScopeStore::def(id)] = graph->scope_decl[ScopeStore::scope(scope)];
    graph->scope_decl[ScopeStore::scope(scope)] = id;
    return id;
}

static Status add_ref(ScopeGraph* graph, ScopeId scope, SymId name, NameNs ns) noexcept {
    if (ensure_refs(graph) != Status::Ok) return Status::Full;
    UseId id = ScopeStore::make_use(graph->ref_count++);
    graph->ref_scope[ScopeStore::use(id)] = scope;
    graph->ref_name[ScopeStore::use(id)] = name;
    graph->ref_ns[ScopeStore::use(id)] = static_cast<U8>(ns);
    graph->ref_decl[ScopeStore::use(id)] = DefId{};
    return Status::Ok;
}

static DefId scope_resolve_ast(const Ast* ast, ScopeId scope, SymId name, NameNs ns) noexcept {
    if (ast == nullptr || ast_names(ast) == nullptr) return DefId{};
    const ScopeGraph* graph = ast_names(ast);
    ScopeId at = scope;
    U32 guard = 0;
    while (!scope_none(at) && scope_live(graph, at) && guard++ < graph->scope_count + 1u) {
        DefId decl = scope_decl_in(graph, at, name, static_cast<U8>(ns));
        if (!def_none(decl)) return decl;
        ScopeId parent = ScopeId{};
        for (U32 e = 0; e < graph->edge_count; ++e) {
            if (graph->edge_from[e] == at && graph->edge_label[e] == static_cast<U8>(EdgeLabel::Parent)) {
                parent = graph->edge_to[e];
                break;
            }
        }
        at = parent;
    }
    return DefId{};
}

DefId scope_resolve(ArcState* st, ScopeId scope, SymId name, NameNs ns) noexcept {
    const Ast* ast = st == nullptr ? nullptr : &st->ast;
    return scope_resolve_ast(ast, scope, name, ns);
}

Bool scope_name_type(ArcState* st, ScopeId scope, SymId name, U8* type) noexcept {
    const Ast* ast = st == nullptr ? nullptr : &st->ast;
    DefId decl = scope_resolve_ast(ast, scope, name, NameNs::Value);
    if (def_none(decl) || ast_names(ast) == nullptr) return false;
    DefTarget target = ast_names(ast)->decl_target[ScopeStore::def(decl)];
    AstStmtId local = def_target_as_stmt(target);
    if (ast_names(ast)->decl_kind[ScopeStore::def(decl)] == static_cast<U8>(DeclKind::Local) && ast_stmt_live(ast, local)) {
        *type = ast_stmt_type(ast, local);
        return true;
    }
    *type = ast_names(ast)->decl_type[ScopeStore::def(decl)];
    return true;
}

Bool scope_name_class(ArcState* st, ScopeId scope, SymId name, AstClassId* cls) noexcept {
    const Ast* ast = st == nullptr ? nullptr : &st->ast;
    if (ast == nullptr || ast_names(ast) == nullptr || cls == nullptr) return false;
    DefId decl = scope_resolve_ast(ast, scope, name, NameNs::Value);
    if (def_none(decl)) return false;
    U8 kind = ast_names(ast)->decl_kind[ScopeStore::def(decl)];
    DefTarget target = ast_names(ast)->decl_target[ScopeStore::def(decl)];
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

static U32 routine_slot(const Ast* ast, AstRoutineId routine) noexcept {
    U32 slot = 0;
    for (AstRoutineId cur = ast_routine_first(ast); !ast_routine_none(cur); cur = ast_next_routine(ast, cur)) {
        if (cur == routine) return slot;
        slot += 1;
    }
    return id_none();
}

static U32 sprite_slot(const Ast* ast, AstSpriteId sprite) noexcept {
    U32 slot = 0;
    for (AstSpriteId cur = ast_sprite_first(ast); !ast_sprite_none(cur); cur = ast_next_sprite(ast, cur)) {
        if (cur == sprite) return slot;
        slot += 1;
    }
    return id_none();
}

ScopeId scope_unit(ArcState* st, U8 unit_kind, UnitId unit) noexcept {
    const Ast* ast = st == nullptr ? nullptr : &st->ast;
    if (ast == nullptr || ast_names(ast) == nullptr) return ScopeId{};
    if (unit_kind == static_cast<U8>(AstUnitKind::Routine)) {
        AstRoutineId routine = unit_as_routine(unit);
        U32 slot = routine_slot(ast, routine);
        if (slot == id_none()) return ScopeId{};
        return ast_names(ast)->routine_scope[slot];
    }
    AstSpriteId sprite = unit_as_sprite(unit);
    U32 slot = sprite_slot(ast, sprite);
    if (slot == id_none()) return ScopeId{};
    return ast_names(ast)->sprite_scope[slot];
}

static Status declare_unit_locals(Ast* ast, AstStmtId entry, ScopeId scope, ParseError* error) noexcept {
    U8* seen = static_cast<U8*>(arena_alloc(ast_arena(ast), ast_stmt_count(ast) + 1u, 1));
    U32 cap = ast_stmt_count(ast) + 1u;
    AstStmtId* stack = static_cast<AstStmtId*>(arena_alloc(ast_arena(ast), sizeof(AstStmtId) * cap, 4));
    if (seen == nullptr || stack == nullptr) return Status::Full;
    mem_set(seen, 0, ast_stmt_count(ast));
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
            if (def_none(add_decl(ast_names(ast), scope, ast_stmt_dst(ast, pc), NameNs::Label, DeclKind::Label, 0, def_target_stmt(pc)))) return Status::Full;
        } else if (!sym_none(ast_stmt_dst(ast, pc)) && op != static_cast<U8>(AstStmtOp::Store) && op != static_cast<U8>(AstStmtOp::Br)) {
            DefId existing = scope_decl_in(ast_names(ast), scope, ast_stmt_dst(ast, pc), static_cast<U8>(NameNs::Value));
            if (!def_none(existing) && ast_names(ast)->decl_kind[ScopeStore::def(existing)] != static_cast<U8>(DeclKind::Local)) {
                scope_error(error, "name already declared in this scope");
                return Status::Parse;
            }
            if (def_none(add_decl(ast_names(ast), scope, ast_stmt_dst(ast, pc), NameNs::Value, DeclKind::Local, ast_stmt_type(ast, pc), def_target_stmt(pc)))) return Status::Full;
        }
        AstStmtId edges[3] = {AstStmtId{}, AstStmtId{}, AstStmtId{}};
        U32 edge_n = 0;
        if (op == static_cast<U8>(AstStmtOp::If)) {
            edges[edge_n++] = ast_stmt_b_stmt(ast, pc);
            edges[edge_n++] = ast_stmt_c_stmt(ast, pc);
        } else if (op == static_cast<U8>(AstStmtOp::Jmp)) {
            if (!sym_none(ast_stmt_sym(ast, pc)) && add_ref(ast_names(ast), scope, ast_stmt_sym(ast, pc), NameNs::Label) != Status::Ok) return Status::Full;
        }
        if (!ast_stmt_none(ast_stmt_next(ast, pc))) edges[edge_n++] = ast_stmt_next(ast, pc);
        for (U32 e = 0; e < edge_n; ++e) {
            AstStmtId next = edges[e];
            if (!ast_stmt_live(ast, next) || ast_stmt_marked(seen, next) || sp >= cap) continue;
            ast_stmt_mark(seen, next);
            stack[sp++] = next;
        }
        if (op == static_cast<U8>(AstStmtOp::Br)) {
            if (!sym_none(ast_stmt_sym(ast, pc)) && add_ref(ast_names(ast), scope, ast_stmt_sym(ast, pc), NameNs::Label) != Status::Ok) return Status::Full;
            if (!sym_none(ast_stmt_dst(ast, pc)) && add_ref(ast_names(ast), scope, ast_stmt_dst(ast, pc), NameNs::Label) != Status::Ok) return Status::Full;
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
            if (add_ref(ast_names(ast), scope, ast_expr_name(ast, frame), NameNs::Value) != Status::Ok) return Status::Full;
        }
        return Status::Ok;
    }
    if (op == static_cast<U8>(ExprOp::Buf)) {
        AstBufId buf = ast_expr_buf(ast, expr);
        if (!ast_buf_live(ast, buf)) return Status::Ok;
        return add_ref(ast_names(ast), ast_names(ast)->root, ast_buf_name(ast, buf), NameNs::Buffer);
    }
    if (op == static_cast<U8>(ExprOp::Local)) {
        return add_ref(ast_names(ast), scope, ast_expr_name(ast, expr), NameNs::Value);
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
    U8* seen = static_cast<U8*>(arena_alloc(ast_arena(ast), ast_stmt_count(ast) + 1u, 1));
    U32 cap = ast_stmt_count(ast) + 1u;
    AstStmtId* stack = static_cast<AstStmtId*>(arena_alloc(ast_arena(ast), sizeof(AstStmtId) * cap, 4));
    if (seen == nullptr || stack == nullptr) return Status::Full;
    mem_set(seen, 0, ast_stmt_count(ast));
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
            if (ast_buf_live(ast, buf) && add_ref(ast_names(ast), ast_names(ast)->root, ast_buf_name(ast, buf), NameNs::Buffer) != Status::Ok) return Status::Full;
            if (op != static_cast<U8>(AstStmtOp::BufFree) && add_expr_ref(ast, scope, ast_stmt_a_expr(ast, pc)) != Status::Ok) return Status::Full;
        }
        for (AstArgId at = ast_stmt_arg_first(ast, pc); !ast_arg_none(at); at = ast_stmt_arg_next(ast, pc, at)) {
            if (add_expr_ref(ast, scope, ast_arg_expr(ast, at)) != Status::Ok) return Status::Full;
            if (op == static_cast<U8>(AstStmtOp::Phi) && !sym_none(ast_arg_pred(ast, at))) {
                SymId pred = ast_arg_pred(ast, at);
                Bool entry_pred = ast_syms(ast) != nullptr && sym_is(ast_syms(ast), pred, "entry", 5);
                if (!entry_pred && add_ref(ast_names(ast), scope, pred, NameNs::Label) != Status::Ok) return Status::Full;
            }
        }
        if (op == static_cast<U8>(AstStmtOp::Call) && !sym_none(ast_stmt_sym(ast, pc))) {
            if (add_ref(ast_names(ast), ast_names(ast)->root, ast_stmt_sym(ast, pc), NameNs::Routine) != Status::Ok) return Status::Full;
        }
        if (op == static_cast<U8>(AstStmtOp::Tail) && !sym_none(ast_stmt_sym(ast, pc))) {
            if (!ast_sprite_none(ast_find_sprite(ast, ast_stmt_sym(ast, pc)))) {
                if (add_ref(ast_names(ast), ast_names(ast)->root, ast_stmt_sym(ast, pc), NameNs::Sprite) != Status::Ok) return Status::Full;
            } else if (add_ref(ast_names(ast), scope, ast_stmt_sym(ast, pc), NameNs::Value) != Status::Ok) return Status::Full;
        }
        if ((op == static_cast<U8>(AstStmtOp::Alloc) || (op == static_cast<U8>(AstStmtOp::Let) && ast_stmt_type(ast, pc) == static_cast<U8>(AstType::Frame))) && !sym_none(ast_stmt_sym(ast, pc))) {
            if (add_ref(ast_names(ast), ast_names(ast)->root, ast_stmt_sym(ast, pc), NameNs::Type) != Status::Ok) return Status::Full;
        }
        if (op == static_cast<U8>(AstStmtOp::Jmp) && !sym_none(ast_stmt_sym(ast, pc))) {
            if (add_ref(ast_names(ast), scope, ast_stmt_sym(ast, pc), NameNs::Label) != Status::Ok) return Status::Full;
        }
        if (op == static_cast<U8>(AstStmtOp::Br)) {
            if (!sym_none(ast_stmt_sym(ast, pc)) && add_ref(ast_names(ast), scope, ast_stmt_sym(ast, pc), NameNs::Label) != Status::Ok) return Status::Full;
            if (!sym_none(ast_stmt_dst(ast, pc)) && add_ref(ast_names(ast), scope, ast_stmt_dst(ast, pc), NameNs::Label) != Status::Ok) return Status::Full;
        }
        AstStmtId edges[3] = {AstStmtId{}, AstStmtId{}, AstStmtId{}};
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

Status scope_build(ArcState* st, ParseError* error) noexcept {
    if (st == nullptr) return Status::BadArg;
    Ast* ast = &st->ast;
    if (ast_names(ast) == nullptr) return Status::BadArg;
    ScopeGraph* graph = ast_names(ast);
    if (scope_init(graph, ast_arena(ast)) != Status::Ok) return Status::Full;
    graph->routine_scope = static_cast<ScopeId*>(arena_alloc(ast_arena(ast), sizeof(ScopeId) * (ast_routine_count(ast) + 1u), 4));
    graph->sprite_scope = static_cast<ScopeId*>(arena_alloc(ast_arena(ast), sizeof(ScopeId) * (ast_sprite_count(ast) + 1u), 4));
    if (graph->routine_scope == nullptr || graph->sprite_scope == nullptr) return Status::Full;
    graph->root = add_scope(graph, ScopeId{}, ScopeKind::Root, UnitId{});
    if (scope_none(graph->root)) return Status::Full;

    for (AstClassId c = ast_class_first(ast); !ast_class_none(c); c = ast_next_class(ast, c)) {
        if (!def_none(scope_decl_in(graph, graph->root, ast_class_name(ast, c), static_cast<U8>(NameNs::Type)))) {
            scope_error(error, "duplicate sprite class");
            return Status::Parse;
        }
        if (def_none(add_decl(graph, graph->root, ast_class_name(ast, c), NameNs::Type, DeclKind::Class, static_cast<U8>(AstType::Frame), def_target_class(c)))) return Status::Full;
    }
    for (AstBufId b = ast_buf_first(ast); !ast_buf_none(b); b = ast_next_buf(ast, b)) {
        if (!def_none(scope_decl_in(graph, graph->root, ast_buf_name(ast, b), static_cast<U8>(NameNs::Buffer)))) {
            scope_error(error, "duplicate buffer");
            return Status::Parse;
        }
        if (def_none(add_decl(graph, graph->root, ast_buf_name(ast, b), NameNs::Buffer, DeclKind::Buffer, static_cast<U8>(AstType::Buffer), def_target_buf(b)))) return Status::Full;
    }
    U32 routine_i = 0;
    for (AstRoutineId r = ast_routine_first(ast); !ast_routine_none(r); r = ast_next_routine(ast, r)) {
        if (!def_none(scope_decl_in(graph, graph->root, ast_routine_name(ast, r), static_cast<U8>(NameNs::Routine))) || !def_none(scope_decl_in(graph, graph->root, ast_routine_name(ast, r), static_cast<U8>(NameNs::Sprite)))) {
            scope_error(error, "duplicate name");
            return Status::Parse;
        }
        if (def_none(add_decl(graph, graph->root, ast_routine_name(ast, r), NameNs::Routine, DeclKind::Routine, ast_routine_result(ast, r), def_target_routine(r)))) return Status::Full;
        ScopeId scope = add_scope(graph, graph->root, ScopeKind::Routine, unit_from_routine(r));
        if (scope_none(scope)) return Status::Full;
        graph->routine_scope[routine_i++] = scope;
        for (AstParamId at = ast_routine_param_first(ast, r); !ast_param_none(at); at = ast_routine_param_next(ast, r, at)) {
            if (def_none(add_decl(graph, scope, ast_param_name(ast, at), NameNs::Value, DeclKind::Param, ast_param_type(ast, at), def_target_param(at)))) return Status::Full;
        }
    }
    U32 sprite_i = 0;
    for (AstSpriteId s = ast_sprite_first(ast); !ast_sprite_none(s); s = ast_next_sprite(ast, s)) {
        if (!def_none(scope_decl_in(graph, graph->root, ast_sprite_name(ast, s), static_cast<U8>(NameNs::Sprite))) || !def_none(scope_decl_in(graph, graph->root, ast_sprite_name(ast, s), static_cast<U8>(NameNs::Routine)))) {
            scope_error(error, "duplicate name");
            return Status::Parse;
        }
        if (def_none(add_decl(graph, graph->root, ast_sprite_name(ast, s), NameNs::Sprite, DeclKind::Sprite, static_cast<U8>(AstType::Frame), def_target_sprite(s)))) return Status::Full;
        ScopeId scope = add_scope(graph, graph->root, ScopeKind::Sprite, unit_from_sprite(s));
        if (scope_none(scope)) return Status::Full;
        graph->sprite_scope[sprite_i++] = scope;
        for (AstParamId at = ast_sprite_param_first(ast, s); !ast_param_none(at); at = ast_sprite_param_next(ast, s, at)) {
            if (def_none(add_decl(graph, scope, ast_param_name(ast, at), NameNs::Value, DeclKind::Param, ast_param_type(ast, at), def_target_param(at)))) return Status::Full;
        }
        for (AstSlotId i = ast_slot_first(ast); !ast_slot_none(i); i = ast_next_slot(ast, i)) {
            if (ast_slot_sprite(ast, i) != s) continue;
            if (def_none(add_decl(graph, scope, ast_slot_name(ast, i), NameNs::Value, DeclKind::Slot, ast_slot_type(ast, i), def_target_slot(i)))) return Status::Full;
        }
        if (ast_class_live(ast, ast_sprite_class(ast, s))) {
            if (add_ref(graph, graph->root, ast_class_name(ast, ast_sprite_class(ast, s)), NameNs::Type) != Status::Ok) return Status::Full;
        }
    }

    routine_i = 0;
    for (AstRoutineId r = ast_routine_first(ast); !ast_routine_none(r); r = ast_next_routine(ast, r)) {
        Status status = declare_unit_locals(ast, ast_routine_entry(ast, r), graph->routine_scope[routine_i], error);
        if (status != Status::Ok) return status;
        status = collect_unit_refs(ast, ast_routine_entry(ast, r), graph->routine_scope[routine_i]);
        if (status != Status::Ok) return status;
        routine_i += 1;
    }
    sprite_i = 0;
    for (AstSpriteId s = ast_sprite_first(ast); !ast_sprite_none(s); s = ast_next_sprite(ast, s)) {
        Status status = declare_unit_locals(ast, ast_sprite_entry(ast, s), graph->sprite_scope[sprite_i], error);
        if (status != Status::Ok) return status;
        status = collect_unit_refs(ast, ast_sprite_entry(ast, s), graph->sprite_scope[sprite_i]);
        if (status != Status::Ok) return status;
        sprite_i += 1;
    }

    for (U32 i = 0; i < graph->ref_count; ++i) {
        DefId decl = scope_resolve_ast(ast, graph->ref_scope[i], graph->ref_name[i], static_cast<NameNs>(graph->ref_ns[i]));
        if (def_none(decl)) {
            scope_error(error, "unresolved name");
            return Status::Parse;
        }
        graph->ref_decl[i] = decl;
    }
    return Status::Ok;
}

} // namespace pe
