#include "pe/ast_num.hpp"
#include "pe/mem.hpp"

namespace pe {

Bool ast_type_is_uint(U8 type) noexcept {
    return type == static_cast<U8>(AstType::U8) || type == static_cast<U8>(AstType::U16) || type == static_cast<U8>(AstType::U32) || type == static_cast<U8>(AstType::U64);
}

Bool ast_type_is_int(U8 type) noexcept {
    return type == static_cast<U8>(AstType::Int) || type == static_cast<U8>(AstType::I8) || type == static_cast<U8>(AstType::I16) || type == static_cast<U8>(AstType::I32) || ast_type_is_uint(type);
}

Bool ast_type_is_float(U8 type) noexcept {
    return type == static_cast<U8>(AstType::F16) || type == static_cast<U8>(AstType::F32) || type == static_cast<U8>(AstType::F64);
}

Bool ast_type_is_num(U8 type) noexcept { return ast_type_is_int(type) || ast_type_is_float(type); }

U8 ast_type_kind(U8 type) noexcept { return type; }

static U64 ast_bits_u64(I64 v) noexcept { return static_cast<U64>(v); }

static I64 ast_mask_signed(I64 v, U32 bits) noexcept {
    if (bits >= 64u) return v;
    U64 mask = (1ull << bits) - 1ull;
    U64 u = ast_bits_u64(v) & mask;
    U64 sign = 1ull << (bits - 1u);
    if (u & sign) u |= ~mask;
    return static_cast<I64>(u);
}

static I64 ast_mask_unsigned(I64 v, U32 bits) noexcept {
    if (bits >= 64u) return v;
    U64 mask = (1ull << bits) - 1ull;
    return static_cast<I64>(ast_bits_u64(v) & mask);
}

Bool ast_literal_fits(I64 payload, U8 literal_type, U8 want) noexcept {
    if (literal_type == want) {
        if ((want == static_cast<U8>(AstType::Int) || want == static_cast<U8>(AstType::I64)) && payload < 0) return false;
        return true;
    }
    if (ast_type_is_int(literal_type) && ast_type_is_int(want)) {
        if (want == static_cast<U8>(AstType::Int) || want == static_cast<U8>(AstType::I64)) return payload >= 0;
        if (want == static_cast<U8>(AstType::I8)) return payload >= -128 && payload <= 127;
        if (want == static_cast<U8>(AstType::I16)) return payload >= -32768 && payload <= 32767;
        if (want == static_cast<U8>(AstType::I32)) return payload >= -2147483647 - 1 && payload <= 2147483647;
        if (want == static_cast<U8>(AstType::U8)) return payload >= 0 && payload <= 255;
        if (want == static_cast<U8>(AstType::U16)) return payload >= 0 && payload <= 65535;
        if (want == static_cast<U8>(AstType::U32)) return payload >= 0 && ast_bits_u64(payload) <= 4294967295ull;
        if (want == static_cast<U8>(AstType::U64)) return true;
    }
    if (ast_type_is_float(literal_type) && ast_type_is_float(want)) return true;
    if (ast_type_is_int(literal_type) && ast_type_is_float(want)) return true;
    return false;
}

static U16 ast_f32_to_f16(float f) noexcept {
    U32 x = 0;
    mem_copy(&x, &f, 4);
    U32 sign = (x >> 16) & 0x8000u;
    U32 exp = (x >> 23) & 0xffu;
    U32 mant = x & 0x7fffffu;
    if (exp == 255u) {
        if (mant == 0) return static_cast<U16>(sign | 0x7c00u);
        U32 nan = mant >> 13;
        if (nan == 0) nan = 1;
        return static_cast<U16>(sign | 0x7c00u | nan);
    }
    I32 half_exp = static_cast<I32>(exp) - 127 + 15;
    if (half_exp >= 31) return static_cast<U16>(sign | 0x7c00u);
    if (half_exp <= 0) {
        if (half_exp < -10) return static_cast<U16>(sign);
        mant |= 0x800000u;
        U32 shift = static_cast<U32>(14 - half_exp);
        U32 half_mant = mant >> shift;
        U32 round = mant & ((1u << shift) - 1u);
        U32 halfway = 1u << (shift - 1u);
        if (round > halfway || (round == halfway && (half_mant & 1u) != 0)) ++half_mant;
        return static_cast<U16>(sign | half_mant);
    }
    U32 half_mant = mant >> 13;
    U32 round = mant & 0x1fffu;
    if (round > 0x1000u || (round == 0x1000u && (half_mant & 1u) != 0)) {
        ++half_mant;
        if (half_mant == 0x400u) {
            half_mant = 0;
            ++half_exp;
            if (half_exp >= 31) return static_cast<U16>(sign | 0x7c00u);
        }
    }
    return static_cast<U16>(sign | (static_cast<U32>(half_exp) << 10) | half_mant);
}

static float ast_f16_to_f32(U16 h) noexcept {
    U32 sign = (static_cast<U32>(h) & 0x8000u) << 16;
    U32 exp = (static_cast<U32>(h) >> 10) & 0x1fu;
    U32 mant = static_cast<U32>(h) & 0x3ffu;
    U32 out = 0;
    if (exp == 0) {
        if (mant == 0) out = sign;
        else {
            I32 unbiased = 1;
            while ((mant & 0x400u) == 0) {
                mant <<= 1;
                --unbiased;
            }
            mant &= 0x3ffu;
            out = sign | (static_cast<U32>(unbiased + 127 - 15) << 23) | (mant << 13);
        }
    } else if (exp == 31) out = sign | 0x7f800000u | (mant << 13);
    else out = sign | ((exp + 112u) << 23) | (mant << 13);
    float f = 0;
    mem_copy(&f, &out, 4);
    return f;
}

static float ast_as_f32(AstValue v) noexcept {
    if (v.kind == static_cast<U8>(AstValKind::F64)) {
        double d = 0;
        mem_copy(&d, &v.data, 8);
        return static_cast<float>(d);
    }
    if (v.kind == static_cast<U8>(AstValKind::F32)) {
        float f = 0;
        U32 bits = static_cast<U32>(v.data);
        mem_copy(&f, &bits, 4);
        return f;
    }
    return ast_f16_to_f32(static_cast<U16>(v.data));
}

static double ast_as_f64(AstValue v) noexcept {
    if (v.kind == static_cast<U8>(AstValKind::F64)) {
        double d = 0;
        mem_copy(&d, &v.data, 8);
        return d;
    }
    return static_cast<double>(ast_as_f32(v));
}

static AstValue ast_from_f64(double d, U8 kind) noexcept {
    AstValue r{};
    r.kind = kind;
    if (kind == static_cast<U8>(AstValKind::F64)) {
        mem_copy(&r.data, &d, 8);
        return r;
    }
    float f = static_cast<float>(d);
    if (kind == static_cast<U8>(AstValKind::F32)) {
        U32 bits = 0;
        mem_copy(&bits, &f, 4);
        r.data = static_cast<I64>(bits);
        return r;
    }
    r.data = static_cast<I64>(ast_f32_to_f16(f));
    return r;
}

static I64 ast_wrap_int(I64 v, U8 kind) noexcept {
    if (kind == static_cast<U8>(AstValKind::I8)) return ast_mask_signed(v, 8);
    if (kind == static_cast<U8>(AstValKind::I16)) return ast_mask_signed(v, 16);
    if (kind == static_cast<U8>(AstValKind::I32)) return ast_mask_signed(v, 32);
    if (kind == static_cast<U8>(AstValKind::U8)) return ast_mask_unsigned(v, 8);
    if (kind == static_cast<U8>(AstValKind::U16)) return ast_mask_unsigned(v, 16);
    if (kind == static_cast<U8>(AstValKind::U32)) return ast_mask_unsigned(v, 32);
    return v;
}

I64 ast_float_bits_as(I64 f64_bits, U8 type) noexcept {
    AstValue v{f64_bits, static_cast<U8>(AstValKind::F64)};
    return ast_from_f64(ast_as_f64(v), ast_type_kind(type)).data;
}

Bool ast_num_cast(AstValue in, U8 want, AstValue* out) noexcept {
    if (out == nullptr) return false;
    U8 kind = ast_type_kind(want);
    if (in.kind == kind) {
        *out = in;
        return true;
    }
    if (ast_type_is_int(in.kind) && ast_type_is_int(kind)) {
        out->data = ast_wrap_int(in.data, kind);
        out->kind = kind;
        return true;
    }
    if ((ast_type_is_float(in.kind) || ast_type_is_int(in.kind)) && ast_type_is_float(kind)) {
        double d = 0;
        if (ast_type_is_float(in.kind)) d = ast_as_f64(in);
        else if (ast_type_is_uint(in.kind)) d = static_cast<double>(ast_bits_u64(in.data));
        else d = static_cast<double>(in.data);
        *out = ast_from_f64(d, kind);
        return true;
    }
    return false;
}

Bool ast_num_convert(AstValue in, U8 want, AstValue* out) noexcept {
    if (ast_num_cast(in, want, out)) return true;
    if (out == nullptr) return false;
    U8 kind = ast_type_kind(want);
    if (in.kind == static_cast<U8>(AstValKind::Bool) && ast_type_is_int(kind)) {
        out->data = in.data != 0 ? 1 : 0;
        out->kind = kind;
        return true;
    }
    if ((ast_type_is_int(in.kind) || ast_type_is_float(in.kind)) && kind == static_cast<U8>(AstValKind::Bool)) {
        Bool nonzero = ast_type_is_float(in.kind) ? ast_as_f64(in) != 0 : in.data != 0;
        out->data = nonzero ? 1 : 0;
        out->kind = kind;
        return true;
    }
    if (ast_type_is_float(in.kind) && ast_type_is_int(kind)) {
        double d = ast_as_f64(in);
        I64 converted = 0;
        if (d != d) converted = 0;
        else if (d >= 9223372036854775808.0) converted = 9223372036854775807ll;
        else if (d < -9223372036854775808.0) converted = static_cast<I64>(-9223372036854775807ll - 1);
        else converted = static_cast<I64>(d);
        if (ast_type_is_uint(kind)) {
            if (d != d || d < 0) converted = 0;
            else if (d >= 18446744073709551616.0) converted = static_cast<I64>(~0ull);
            else converted = static_cast<I64>(static_cast<U64>(d));
        }
        out->data = ast_wrap_int(converted, kind);
        out->kind = kind;
        return true;
    }
    if (in.kind == static_cast<U8>(AstValKind::Bool) && ast_type_is_float(kind)) {
        *out = ast_from_f64(in.data != 0 ? 1 : 0, kind);
        return true;
    }
    return false;
}

U8 ast_type_size(U8 type) noexcept {
    if (type == static_cast<U8>(AstType::Bool) || type == static_cast<U8>(AstType::I8) || type == static_cast<U8>(AstType::U8)) return 1;
    if (type == static_cast<U8>(AstType::I16) || type == static_cast<U8>(AstType::U16) || type == static_cast<U8>(AstType::F16)) return 2;
    if (type == static_cast<U8>(AstType::I32) || type == static_cast<U8>(AstType::U32) || type == static_cast<U8>(AstType::F32)) return 4;
    return 8;
}

} // namespace pe
