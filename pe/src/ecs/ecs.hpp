#pragma once

#include "ecs/comp.hpp"
#include "ecs/entity.hpp"
#include "ecs/id.hpp"
#include "ecs/multi.hpp"
#include "ecs/sparse.hpp"
#include "ecs/var.hpp"

namespace pe {

Status ecs_compile_smoke(Arena* arena) noexcept;

} // namespace pe
