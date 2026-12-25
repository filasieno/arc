#pragma once

#include "pe/types.hpp"

namespace pe {

struct ParseError {
    U32 line;
    U32 col;
    Char message[96];
};

} // namespace pe
