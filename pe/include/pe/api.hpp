#pragma once

#include "pe/cesk.hpp"
#include "pe/parse.hpp"
#include "pe/peval.hpp"
#include "pe/piece.hpp"
#include "pe/print.hpp"

namespace pe {

struct Session {
    Arena arena;
    Program program;
    ParseError error;
    PieceTable source;
    U32 source_root;
    U32 saved_source_root;
};

Status session_open(Session* session) noexcept;
Void session_close(Session* session) noexcept;
Status session_load(Session* session, const Char* src, U32 len) noexcept;
Status session_run(Session* session, const Value* args, U32 argc, Value* result) noexcept;
Status session_specialize(Session* session, const Bind* binds, U32 bind_count, const AbsVal* main_args, U32 main_argc, Program* residual) noexcept;
Status session_source(const Session* session, U32 root, Char* out, U32 cap, U32* len) noexcept;

} // namespace pe
