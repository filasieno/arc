#pragma once

#include <cstdint>

namespace pe {

using Void = void;
using Bool = bool;
using Char = char;

using U64 = unsigned long long;
using U32 = std::uint32_t;
using U16 = unsigned short;
using U8 = unsigned char;

using I64 = signed long long;
using I32 = signed int;
using I16 = signed short;
using I8 = signed char;

using Size = unsigned long long;

enum class Status : I32 {
    Ok = 0,
    End = 1,
    Full = -2,
    NotFound = -3,
    BadArg = -6,
    Type = -8,
    Parse = -13,
    Runtime = -14,
    Limit = -15,
};

constexpr U32 id_none() noexcept { return 0xffffffffu; }
constexpr U32 max_steps() noexcept { return 10000000u; }
constexpr U32 max_pe_steps() noexcept { return 1000000u; }

} // namespace pe
