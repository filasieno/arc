#pragma once

#include "pe/env.hpp"
#include "pe/ir.hpp"
#include "pe/num.hpp"
#include "pe/piece.hpp"
#include "pe/sym.hpp"

namespace pe {

struct ArcState;

enum class KontOp : U8 { Halt = 0, Return = 1 };

struct Cesk {
private:
    alignas(8) [[maybe_unused]] U8 opaque_[176];
};

Status cesk_run(ArcState* st, const Program* program, const Value* args, U32 argc, Value* result) noexcept;
Status cesk_run_slots(ArcState* st, const Program* program, const Value* args, U32 argc, const Bind* binds, U32 bind_count, Value* result) noexcept;
Status cesk_run_trace(ArcState* st, const Program* program, const Value* args, U32 argc, Value* result, IrStmtId* trace, U32 cap, U32* n) noexcept;
Status cesk_run_kont_peak(ArcState* st, const Program* program, const Value* args, U32 argc, Value* result, U32* peak) noexcept;

} // namespace pe
