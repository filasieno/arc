#pragma once

#include "ecs/arena.hpp"
#include "pe/types.hpp"

#include <concepts>
#include <type_traits>

namespace pe {

struct Id {
private:
    U32 bits;
    friend U32 id_bits(Id id) noexcept;
    friend U32 id_index(Id id) noexcept;
    friend U32 get_generation(Id id) noexcept;
    friend Bool is_invalid(Id id) noexcept;
    friend Bool operator==(Id a, Id b) noexcept;
    friend Bool operator!=(Id a, Id b) noexcept;
    friend Id id_pack(U32 index, U32 gen) noexcept;
    friend Id id_pack_bits(U32 index, U32 gen) noexcept;
public:
    constexpr Id() : bits(id_none()) {}
    explicit constexpr Id(U32 raw) : bits(raw) {}
};

template<typename T>
concept TypeID = std::is_trivially_copyable_v<T>
    && sizeof(T) == sizeof(U32)
    && std::is_default_constructible_v<T>
    && std::is_constructible_v<T, U32>
    && !std::is_convertible_v<U32, T>
    && requires(T a, T b) {
        { T{} } -> std::same_as<T>;
        { a == b } -> std::same_as<Bool>;
        { a != b } -> std::same_as<Bool>;
        { a < b } -> std::same_as<Bool>;
        { is_invalid(a) } -> std::same_as<Bool>;
        { hash(a) } -> std::same_as<U32>;
        { get_generation(a) } -> std::same_as<U32>;
        { compare(a, b) } -> std::same_as<I32>;
        { id_index(a) } -> std::same_as<U32>;
    };

template<typename E>
concept BitEnum = std::is_enum_v<E> && requires(E value) {
    { bitsize(value) } -> std::same_as<U32>;
};

constexpr U32 id_index_mask() noexcept { return 0x00ffffffu; }
constexpr U32 id_gen_shift() noexcept { return 25u; }
constexpr U32 id_gen_mask() noexcept { return 0x7fu; }
constexpr U32 id_index_none() noexcept { return 0x00ffffffu; }

Id id_pack_bits(U32 index, U32 gen) noexcept;
U32 id_bits(Id id) noexcept;
Bool operator==(Id a, Id b) noexcept;
Bool operator!=(Id a, Id b) noexcept;
Bool operator<(Id a, Id b) noexcept;
Bool is_invalid(Id id) noexcept;
U32 hash(Id id) noexcept;
U32 get_generation(Id id) noexcept;
I32 compare(Id a, Id b) noexcept;
U32 id_index(Id id) noexcept;
Id id_pack(U32 index, U32 gen) noexcept;

template<typename T>
T id_pack(U32 index, U32 gen) noexcept = delete;

inline Id id_pack_bits(U32 index, U32 gen) noexcept {
    ecs_assert(index < id_index_none());
    ecs_assert(gen <= id_gen_mask());
    Id id{((gen & id_gen_mask()) << id_gen_shift()) | (index & id_index_mask())};
    return id;
}

inline U32 id_bits(Id id) noexcept { return id.bits; }
inline Bool operator==(Id a, Id b) noexcept { return a.bits == b.bits; }
inline Bool operator!=(Id a, Id b) noexcept { return a.bits != b.bits; }
inline Bool is_invalid(Id id) noexcept { return id.bits == id_none(); }
inline U32 get_generation(Id id) noexcept { return (id.bits >> id_gen_shift()) & id_gen_mask(); }
inline U32 id_index(Id id) noexcept { return id.bits & id_index_mask(); }
inline Id id_pack(U32 index, U32 gen) noexcept { return id_pack_bits(index, gen); }

template<>
inline Id id_pack<Id>(U32 index, U32 gen) noexcept { return id_pack_bits(index, gen); }

inline U32 hash(Id id) noexcept {
    if (is_invalid(id)) return id_none();
    U32 h = id_index(id) * 2654435761u;
    h ^= get_generation(id) * 2246822519u;
    return h == id_none() ? 1u : h;
}

inline I32 compare(Id a, Id b) noexcept {
    Bool ia = is_invalid(a);
    Bool ib = is_invalid(b);
    if (ia || ib) return ia == ib ? 0 : (ia ? -1 : 1);
    U32 ai = id_index(a);
    U32 bi = id_index(b);
    if (ai != bi) return ai < bi ? -1 : 1;
    U32 ag = get_generation(a);
    U32 bg = get_generation(b);
    if (ag != bg) return ag < bg ? -1 : 1;
    return 0;
}

inline Bool operator<(Id a, Id b) noexcept { return compare(a, b) < 0; }

} // namespace pe
