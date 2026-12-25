#pragma once

#include "pe/cesk.hpp"
#include "pe/ir.hpp"
#include "pe/peval.hpp"

namespace pe {

struct Session;

Status mix_check(Session* session, const Value* args, U32 argc, const Bind* binds, U32 bind_count, const AbsVal* main_args, U32 main_argc, Value* source_result, Value* residual_result) noexcept;

} // namespace pe
