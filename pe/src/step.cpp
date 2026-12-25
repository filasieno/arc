#include "pe/step.hpp"

namespace pe {

Status step_drive(Void* machine, MachineStep step, U32* steps, U32 limit) noexcept {
    if (machine == nullptr || step == nullptr || steps == nullptr) return Status::BadArg;
    Bool done = false;
    while (!done) {
        if (*steps >= limit) return Status::Limit;
        *steps += 1;
        Status st = step(machine, &done);
        if (st != Status::Ok) return st;
    }
    return Status::Ok;
}

} // namespace pe
