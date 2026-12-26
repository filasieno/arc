#include "pe/api.hpp"
#include "api_store.hpp"
#include "pe/frontend.hpp"
#include "pe/ir_gen.hpp"

#include <sys/mman.h>
#include <unistd.h>

namespace pe {

static Size arc_map_bytes() noexcept {
    long page = sysconf(_SC_PAGESIZE);
    Size n = page <= 0 ? 4096 : static_cast<Size>(page);
    Size need = sizeof(ArcState);
    return ((need + n - 1u) / n) * n;
}

ArcState* arc_alloc() noexcept {
    Size bytes = arc_map_bytes();
    void* p = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) return nullptr;
    mem_set(p, 0, bytes);
    return static_cast<ArcState*>(p);
}

Status arc_open(ArcState* st) noexcept {
    if (st == nullptr) return Status::BadArg;
    mem_set(st, 0, sizeof(ArcState));
    Status created = arena_create(&st->arena, 1u << 20);
    if (created != Status::Ok) return created;
    st->source_root = PieceRoot{};
    st->saved_source_root = PieceRoot{};
    if (piece_init(&st->source, &st->arena) != Status::Ok) return Status::Full;
    if (sym_init(&st->syms, &st->arena) != Status::Ok) return Status::Full;
    if (sym_init(&st->residual_syms, &st->arena) != Status::Ok) return Status::Full;
    if (scope_init(st) != Status::Ok) return Status::Full;
    if (ast_init(&st->ast, &st->arena, &st->syms) != Status::Ok) return Status::Full;
    ast_set_names(&st->ast, &st->scopes);
    if (program_init(&st->program, &st->arena, &st->syms) != Status::Ok) return Status::Full;
    return program_init(&st->residual, &st->arena, &st->residual_syms);
}

Void arc_close(ArcState* st) noexcept {
    if (st == nullptr) return;
    arena_destroy(&st->arena);
    munmap(st, arc_map_bytes());
}

Status arc_load(ArcState* st, const Char* src, U32 len) noexcept {
    if (st == nullptr || src == nullptr) return Status::BadArg;
    st->saved_source_root = st->source_root;
    if (piece_load_text(&st->source, src, len) != Status::Ok) return Status::Full;
    st->source_root = piece_table_root(&st->source);
    Char* copy = static_cast<Char*>(arena_alloc(&st->arena, static_cast<Size>(len) + 1u, 1));
    if (copy == nullptr) return Status::Full;
    U32 flat = 0;
    if (piece_flatten_text(&st->source, st->source_root, copy, len + 1u, &flat) != Status::Ok) return Status::Full;
    if (sym_init(&st->syms, &st->arena) != Status::Ok) return Status::Full;
    if (scope_init(st) != Status::Ok) return Status::Full;
    if (ast_init(&st->ast, &st->arena, &st->syms) != Status::Ok) return Status::Full;
    ast_set_names(&st->ast, &st->scopes);
    if (program_init(&st->program, &st->arena, &st->syms) != Status::Ok) return Status::Full;
    if (program_init(&st->residual, &st->arena, &st->residual_syms) != Status::Ok) return Status::Full;
    return parse_program(st, copy, flat);
}

Status arc_source(const ArcState* st, PieceRoot root, Char* out, U32 cap, U32* len) noexcept {
    if (st == nullptr) return Status::BadArg;
    return piece_flatten_text(&st->source, root, out, cap, len);
}

PieceRoot arc_source_root(const ArcState* st) noexcept { return st == nullptr ? PieceRoot{} : st->source_root; }

Status arc_run(ArcState* st, const Value* args, U32 argc, Value* result) noexcept {
    if (st == nullptr) return Status::BadArg;
    return cesk_run(st, args, argc, result);
}

Status arc_specialize(ArcState* st, const Bind* binds, U32 bind_count, const AbsVal* main_args, U32 main_argc) noexcept {
    if (st == nullptr) return Status::BadArg;
    return pe_specialize(st, binds, bind_count, main_args, main_argc);
}

Arena* arc_arena(ArcState* st) noexcept { return st == nullptr ? nullptr : &st->arena; }
SymTab* arc_syms(ArcState* st) noexcept { return st == nullptr ? nullptr : &st->syms; }
Ast* arc_ast(ArcState* st) noexcept { return st == nullptr ? nullptr : &st->ast; }
Program* arc_program(ArcState* st) noexcept { return st == nullptr ? nullptr : &st->program; }
Program* arc_residual(ArcState* st) noexcept { return st == nullptr ? nullptr : &st->residual; }
ParseError* arc_error(ArcState* st) noexcept { return st == nullptr ? nullptr : &st->error; }
ScopeGraph* arc_scopes(ArcState* st) noexcept { return st == nullptr ? nullptr : &st->scopes; }
SymTab* arc_residual_syms(ArcState* st) noexcept { return st == nullptr ? nullptr : &st->residual_syms; }

} // namespace pe
