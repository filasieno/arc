#include "pe/api.hpp"

namespace pe {

Status session_open(Session* session) noexcept {
    if (session == nullptr) return Status::BadArg;
    mem_set(session, 0, sizeof(Session));
    Status st = arena_create(&session->arena, 1u << 20);
    if (st != Status::Ok) return st;
    session->source_root = kNone;
    session->saved_source_root = kNone;
    if (piece_init(&session->source, &session->arena) != Status::Ok) return Status::Full;
    return program_init(&session->program, &session->arena);
}

Void session_close(Session* session) noexcept {
    if (session == nullptr) return;
    arena_destroy(&session->arena);
}

Status session_load(Session* session, const Char* src, U32 len) noexcept {
    if (session == nullptr || src == nullptr) return Status::BadArg;
    session->saved_source_root = session->source_root;
    if (piece_load_text(&session->source, src, len) != Status::Ok) return Status::Full;
    session->source_root = session->source.root;
    Char* copy = static_cast<Char*>(arena_alloc(&session->arena, static_cast<Size>(len) + 1u, 1));
    if (copy == nullptr) return Status::Full;
    U32 flat = 0;
    if (piece_flatten_text(&session->source, session->source_root, copy, len + 1u, &flat) != Status::Ok) return Status::Full;
    Status st = program_init(&session->program, &session->arena);
    if (st != Status::Ok) return st;
    return parse_program(&session->program, copy, flat, &session->error);
}

Status session_source(const Session* session, U32 root, Char* out, U32 cap, U32* len) noexcept {
    if (session == nullptr) return Status::BadArg;
    return piece_flatten_text(&session->source, root, out, cap, len);
}

Status session_run(Session* session, const Value* args, U32 argc, Value* result) noexcept {
    if (session == nullptr) return Status::BadArg;
    return cesk_run(&session->program, &session->arena, args, argc, result);
}

Status session_specialize(Session* session, const Bind* binds, U32 bind_count, const AbsVal* main_args, U32 main_argc, Program* residual) noexcept {
    if (session == nullptr || residual == nullptr) return Status::BadArg;
    return pe_specialize(&session->program, &session->arena, binds, bind_count, main_args, main_argc, residual);
}

} // namespace pe
