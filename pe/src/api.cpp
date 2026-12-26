#include "pe/api.hpp"
#include "api_store.hpp"
#include "pe/frontend.hpp"
#include "pe/ir_gen.hpp"

namespace pe {

static_assert(sizeof(ArcState) == sizeof(ArcStateLayout));
static_assert(alignof(ArcState) == alignof(ArcStateLayout));


Status arc_open(ArcState* st) noexcept {
    if (st == nullptr) return Status::BadArg;
    mem_set(st, 0, sizeof(ArcState));
    Status created = arena_create(&arcstore(st)->arena, 1u << 20);
    if (created != Status::Ok) return created;
    arcstore(st)->source_root = PieceRoot{};
    arcstore(st)->saved_source_root = PieceRoot{};
    if (piece_init(&arcstore(st)->source, &arcstore(st)->arena) != Status::Ok) return Status::Full;
    if (sym_init(&arcstore(st)->syms, &arcstore(st)->arena) != Status::Ok) return Status::Full;
    if (sym_init(&arcstore(st)->residual_syms, &arcstore(st)->arena) != Status::Ok) return Status::Full;
    if (scope_init(&arcstore(st)->scopes, &arcstore(st)->arena) != Status::Ok) return Status::Full;
    if (ast_init(&arcstore(st)->ast, &arcstore(st)->arena, &arcstore(st)->syms) != Status::Ok) return Status::Full;
    ast_set_names(&arcstore(st)->ast, &arcstore(st)->scopes);
    return program_init(&arcstore(st)->program, &arcstore(st)->arena, &arcstore(st)->syms);
}

Void arc_close(ArcState* st) noexcept {
    if (st == nullptr) return;
    arena_destroy(&arcstore(st)->arena);
}

Status arc_load(ArcState* st, const Char* src, U32 len) noexcept {
    if (st == nullptr || src == nullptr) return Status::BadArg;
    arcstore(st)->saved_source_root = arcstore(st)->source_root;
    if (piece_load_text(&arcstore(st)->source, src, len) != Status::Ok) return Status::Full;
    arcstore(st)->source_root = piece_table_root(&arcstore(st)->source);
    Char* copy = static_cast<Char*>(arena_alloc(&arcstore(st)->arena, static_cast<Size>(len) + 1u, 1));
    if (copy == nullptr) return Status::Full;
    U32 flat = 0;
    if (piece_flatten_text(&arcstore(st)->source, arcstore(st)->source_root, copy, len + 1u, &flat) != Status::Ok) return Status::Full;
    if (sym_init(&arcstore(st)->syms, &arcstore(st)->arena) != Status::Ok) return Status::Full;
    if (scope_init(&arcstore(st)->scopes, &arcstore(st)->arena) != Status::Ok) return Status::Full;
    if (ast_init(&arcstore(st)->ast, &arcstore(st)->arena, &arcstore(st)->syms) != Status::Ok) return Status::Full;
    ast_set_names(&arcstore(st)->ast, &arcstore(st)->scopes);
    if (program_init(&arcstore(st)->program, &arcstore(st)->arena, &arcstore(st)->syms) != Status::Ok) return Status::Full;
    return parse_program(st, copy, flat);
}

Status arc_source(const ArcState* st, PieceRoot root, Char* out, U32 cap, U32* len) noexcept {
    if (st == nullptr) return Status::BadArg;
    return piece_flatten_text(&arcstore(st)->source, root, out, cap, len);
}

PieceRoot arc_source_root(const ArcState* st) noexcept { return st == nullptr ? PieceRoot{} : arcstore(st)->source_root; }

Status arc_run(ArcState* st, const Value* args, U32 argc, Value* result) noexcept {
    if (st == nullptr) return Status::BadArg;
    return cesk_run(st, &arcstore(st)->program, args, argc, result);
}

Status arc_specialize(ArcState* st, const Bind* binds, U32 bind_count, const AbsVal* main_args, U32 main_argc, Program* residual) noexcept {
    if (st == nullptr || residual == nullptr) return Status::BadArg;
    return pe_specialize(st, binds, bind_count, main_args, main_argc, residual);
}

Arena* arc_arena(ArcState* st) noexcept { return st == nullptr ? nullptr : &arcstore(st)->arena; }
SymTab* arc_syms(ArcState* st) noexcept { return st == nullptr ? nullptr : &arcstore(st)->syms; }
Ast* arc_ast(ArcState* st) noexcept { return st == nullptr ? nullptr : &arcstore(st)->ast; }
Program* arc_program(ArcState* st) noexcept { return st == nullptr ? nullptr : &arcstore(st)->program; }
ParseError* arc_error(ArcState* st) noexcept { return st == nullptr ? nullptr : &arcstore(st)->error; }
ScopeGraph* arc_scopes(ArcState* st) noexcept { return st == nullptr ? nullptr : &arcstore(st)->scopes; }
SymTab* arc_residual_syms(ArcState* st) noexcept { return st == nullptr ? nullptr : &arcstore(st)->residual_syms; }

} // namespace pe
