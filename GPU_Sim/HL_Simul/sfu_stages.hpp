
#ifndef SFU_STAGES_HPP
#define SFU_STAGES_HPP

#include <cstdint>

#include "../Special Functions/sfu_hw.hpp"

// Defined in sfu_hw.cpp, but not declared in sfu_hw.hpp
namespace SFU_HW
{
enum class SR;
SR CheckSpecialValues(const FloatParts& parts, SFU_OP op); // 0 (SR::VALF) when the operation must be computed
float SpecialValue(SR special, bool sign);
uint32_t ReadOneOverPi(int32_t start);
SmallScaleArg QuarterCosine(uint32_t r, bool mirrored);
float NormalizeAndPack(bool sign, uint32_t magnitude, int32_t exponent);
}

// The steps of SFU_HW::ExecuteSFU(), each one combinational. PipelinedSFU puts a latch after each one.
//
// They call SFU_HW's functions, except where one of them is too long for a single stage:
// RangeReduceSinCos(), approx() and Evaluate() are cut in several steps here. A change to one of
// these in sfu_hw.cpp must be repeated here: Testbench::TestPipelinedSFU() checks that the
// results are the same, bit for bit.
namespace HLSimul::SFUStages
{

// 1. Decode: unpack x, detect the special values, read the bits of 1/pi that x needs
struct Decoded
{
    SFU_HW::FloatParts parts;
    uint32_t one_over_pi[3]; // Only used by COS and SIN: 3 chunks of 17 bits
    bool bypass;             // The result is already known: special value or small angle
    float bypass_value;
};

inline Decoded Decode(float x, SFU_OP op)
{
    Decoded decoded = {};
    decoded.parts = SFU_HW::DecomposeFloat(x);
    
    // Start of RangeReduceSinCos()
    int32_t e = decoded.parts.exponent < -27 ? -27 : decoded.parts.exponent;
    int32_t start = e + 40;
    for (int i = 0; i < 3; ++i)
        decoded.one_over_pi[i] = SFU_HW::ReadOneOverPi(start + 17 * i);
    
    SFU_HW::SR special = SFU_HW::CheckSpecialValues(decoded.parts, op);
    if ((int)special != 0)
    {
        decoded.bypass = true;
        decoded.bypass_value = SFU_HW::SpecialValue(special, decoded.parts.sign);
    }
    else if (op == SFU_OP::SIN && decoded.parts.exponent < -8) // Small angle: sin(x) = x
    {
        decoded.bypass = true;
        decoded.bypass_value = x;
    }
    return decoded;
}

// 2. Reduce multiply: COS and SIN compute x * 1/pi, the other operations finish their range reduction
struct ReduceProducts
{
    uint64_t hi, mid, lo;      // Only used by COS and SIN
    SFU_HW::SmallScaleArg arg; // Only used by the other operations
};

inline ReduceProducts ReduceMultiply(const Decoded& decoded, SFU_OP op)
{
    ReduceProducts res = {};
    switch (op)
    {
        case SFU_OP::RECIP:   res.arg = SFU_HW::RangeReduceRecip(decoded.parts);   break;
        case SFU_OP::EXP2:    res.arg = SFU_HW::RangeReduceExp2(decoded.parts);    break;
        case SFU_OP::LOG2:    res.arg = SFU_HW::RangeReduceLog2(decoded.parts);    break;
        case SFU_OP::RECSQRT: res.arg = SFU_HW::RangeReduceRecSqrt(decoded.parts); break;
        case SFU_OP::SQRT:    res.arg = SFU_HW::RangeReduceSqrt(decoded.parts);    break;
        case SFU_OP::COS:
        case SFU_OP::SIN:
        {
            uint64_t significand = 0x800000 | decoded.parts.mantissa;
            res.hi  = significand * decoded.one_over_pi[0]; // Multiplier 1
            res.mid = significand * decoded.one_over_pi[1]; // Multiplier 2
            res.lo  = significand * decoded.one_over_pi[2]; // Multiplier 3
            break;
        }
    }
    return res;
}

// 3. Reduce fold: COS and SIN add the products, and fold the angle into the first quarter
inline SFU_HW::SmallScaleArg ReduceFold(const ReduceProducts& products, SFU_OP op, bool sign)
{
    if (op != SFU_OP::COS && op != SFU_OP::SIN)
        return products.arg;
    
    uint64_t sum = (products.hi << 34) + (products.mid << 17) + products.lo;
    uint32_t p = ((sum + (1ull << 25)) >> 26) & 0x1FFFFFF; // 24 fraction bits, modulo 2
    if (op == SFU_OP::SIN)
        p = (p + 0x1800000) & 0x1FFFFFF; // sin(pi * p) = cos(pi * (p + 1.5))
    
    uint32_t quarter = p >> 23;
    SFU_HW::SmallScaleArg arg = SFU_HW::QuarterCosine(p & 0x7FFFFF, quarter == 1 || quarter == 3);
    arg.negate = quarter == 1 || quarter == 2;
    if (op == SFU_OP::SIN && sign)
        arg.negate = !arg.negate;
    return arg;
}

// 4. Lookup: read the segment's coefficients in SFU_HW's tables, which come from remez
struct Coefficients
{
    int32_t c0, c1, c2;
    int32_t xl; // Offset in the segment
};

inline Coefficients Lookup(const SFU_HW::SmallScaleArg& arg)
{
    uint32_t index = arg.position >> ::SFU::FXP_XL_BITS;              // Top 6 bits
    Coefficients coefficients;
    coefficients.c0 = SFU_HW::sfu_coefficient_c0fxp[arg.lut][index];
    coefficients.c1 = SFU_HW::sfu_coefficient_c1fxp[arg.lut][index];
    coefficients.c2 = SFU_HW::sfu_coefficient_c2fxp[arg.lut][index];
    coefficients.xl = arg.position & ((1 << ::SFU::FXP_XL_BITS) - 1); // Low 17 bits
    return coefficients;
}

// 5. Slope: first half of approx(), c1 + c2 * t with t = xl * 2^-17
inline int32_t InterpolateSlope(const Coefficients& coefficients)
{
    const int shift = ::SFU::FXP_C2_FRAC + ::SFU::FXP_XL_BITS - ::SFU::FXP_C1_FRAC;
    int64_t product = (int64_t)coefficients.c2 * coefficients.xl;
    return (int32_t)(coefficients.c1 + ((product + ((int64_t)1 << (shift - 1))) >> shift)); // Fits 27 bits
}

// 6. Value: second half of approx(), c0 + slope * t, with 24 fraction bits
inline int32_t InterpolateValue(int32_t c0, int32_t slope, int32_t xl)
{
    const int shift = ::SFU::FXP_C1_FRAC + ::SFU::FXP_XL_BITS - ::SFU::FXP_RESULT_FRAC;
    const int c0_align = ::SFU::FXP_C1_FRAC + ::SFU::FXP_XL_BITS - ::SFU::FXP_C0_FRAC;
    int64_t sum = ((int64_t)c0 << c0_align) + (int64_t)slope * xl;
    return (int32_t)((sum + ((int64_t)1 << (shift - 1))) >> shift);
}

// 7. Offset: saturate, add LOG2's exponent, separate the sign
struct SignMagnitude
{
    bool negative;
    uint32_t magnitude; // 24 fraction bits
};

inline SignMagnitude ApplyOffset(int32_t value, const SFU_HW::SmallScaleArg& arg, SFU_OP op)
{
    const int32_t one = 1 << ::SFU::FXP_RESULT_FRAC;
    if (op == SFU_OP::RECIP && value < one / 2)
        value = one / 2;
    if (op == SFU_OP::COS || op == SFU_OP::SIN)
        value = (arg.zero || value < 0) ? 0 : (value > one ? one : value);
    // Unsigned: can wrap when x is Inf or NaN, whose result comes from the bypass
    value = (int32_t)((uint32_t)value + (uint32_t)arg.offset * one);
    
    bool negative = value < 0;
    return { negative != arg.negate, negative ? -(uint32_t)value : (uint32_t)value };
}

// 8. Pack: SFU_HW::NormalizeAndPack(), rounds magnitude * 2^-24 * 2^exponent to a float

}

#endif // !SFU_STAGES_HPP
