#pragma once

#include "pe/types.hpp"

namespace pe {

using MachineStep = Status (*)(Void* machine, Bool* done) noexcept;

Status step_drive(Void* machine, MachineStep step, U32* steps, U32 limit) noexcept;

} // namespace pe
