#include "pe/api.hpp"
#include "pe/mix.hpp"

namespace pe {

Status mix_check(Session* session, const Value* args, U32 argc, const Bind* binds, U32 bind_count, const AbsVal* main_args, U32 main_argc, Value* source_result, Value* residual_result) noexcept {
    if (session == nullptr || source_result == nullptr || residual_result == nullptr) return Status::BadArg;
    Status ran = session_run(session, args, argc, source_result);
    if (ran != Status::Ok) return ran;
    Program residual{};
    Status specialized = session_specialize(session, binds, bind_count, main_args, main_argc, &residual);
    if (specialized != Status::Ok) return specialized;
    Status residual_ran = cesk_run(&residual, &session->arena, args, argc, residual_result);
    if (residual_ran != Status::Ok) return residual_ran;
    if (source_result->data != residual_result->data || source_result->kind != residual_result->kind) return Status::Runtime;
    return Status::Ok;
}

} // namespace pe
