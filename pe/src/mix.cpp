#include "pe/api.hpp"
#include "pe/mix.hpp"

namespace pe {

Status mix_check(ArcState* st, const Value* args, U32 argc, const Bind* binds, U32 bind_count, const AbsVal* main_args, U32 main_argc, Value* source_result, Value* residual_result) noexcept {
    if (st == nullptr || source_result == nullptr || residual_result == nullptr) return Status::BadArg;
    Status ran = arc_run(st, args, argc, source_result);
    if (ran != Status::Ok) return ran;
    Program* residual = program_alloc(arc_arena(st));
    if (residual == nullptr) return Status::Full;
    Status specialized = arc_specialize(st, binds, bind_count, main_args, main_argc, residual);
    if (specialized != Status::Ok) return specialized;
    Status residual_ran = cesk_run(st, residual, args, argc, residual_result);
    if (residual_ran != Status::Ok) return residual_ran;
    if (source_result->data != residual_result->data || source_result->kind != residual_result->kind) return Status::Runtime;
    return Status::Ok;
}

} // namespace pe
