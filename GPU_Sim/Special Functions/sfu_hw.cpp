
#include "sfu_hw.hpp"

#include <bit>
#include <cassert>
#include <cinttypes>
#include <cstring>

namespace SFU_HW
{

using namespace SFU; // Fixed-point formats (FXP_*)

int32_t sfu_coefficient_c0fxp[NUM_LUTS][64];
int32_t sfu_coefficient_c1fxp[NUM_LUTS][64];
int32_t sfu_coefficient_c2fxp[NUM_LUTS][64];

FloatParts DecomposeFloat(float x)
{
    uint32_t bits = std::bit_cast<uint32_t>(x);
    FloatParts parts;
    parts.sign = (bits >> 31) & 0x1;
    parts.exponent = ((bits >> 23) & 0xFF) - 127; // Unbias the exponent
    parts.mantissa = bits & 0x7FFFFF; // Get mantissa bits without implicit 1
    return parts;
}

// Max error of each operation, in LSB of the table's output (1 LSB = 2^-24), before the result's
// exponent is applied. The SFU tests compute these limits in MaxError() (test_sfu_hw.cpp).
//
//   Op                         | Sollya fit | approx() | Range     | Rounding | Total
//                              |            | rounding | reduction | to float |
//   ---------------------------+------------+----------+-----------+----------+-------------
//   RECIP                      |    2.00    |   0.53   |   0       |  0       | 2.53
//   SQRT (table is sqrt / 2)   |    0.16    |   0.53   |   0       |  0       | 0.69
//   RECSQRT                    |    0.63    |   0.53   |   0       |  0       | 1.16
//   EXP2                       |    0.34    |   0.53   |   1.39    |  1.00    | 3.25
//   LOG2, |result| < 1         |    1.00    |   0.53   |   0       |  0       | 1.53
//   LOG2, |result| >= 1        |    1.00    |   0.53   |   0       |  1 to 64 | 2.53 to 65.5
//   COS, SIN                   |    1.39    |   0.53   |   2.36    |  0       | 4.27
//   SIN, |x| < 2^-8 (bypass)   |     -      |    -     |   0.17    |  -       | 0.17
//
//   Sollya fit + approx() rounding: *_max_error_a in remez_poly, worst segment
//   Range reduction: EXP2 rounds x to 23 fraction bits (2^-24 * slope 2 ln(2)). COS and SIN round
//     the position to 24 fraction bits and ignore the last bits of 1/pi ((2^-25 + 2^-26) * slope pi).
//     The bypass returns x, off by x^3 / 6. The others are exact
//   Rounding to float: half an ulp of the result when it is 1 or more, exact below 1

int32_t approx(int32_t xl, int32_t c0x, int32_t c1x, int32_t c2x)
{
    // Horner: a0 + (a1 + a2 * t) * t, with t = xl * 2^-17. Each product is one 27 x 18 multiplier.
    const int shift1 = FXP_C2_FRAC + FXP_XL_BITS - FXP_C1_FRAC;      // a2 * t -> a1's format
    const int shift2 = FXP_C1_FRAC + FXP_XL_BITS - FXP_RESULT_FRAC;  // sum -> 24 fraction bits
    
    int64_t product1 = (int64_t)c2x * xl;                                  // Multiplier 1
    int64_t inner = c1x + ((product1 + ((int64_t)1 << (shift1 - 1))) >> shift1);  // Rounded, fits 27 bits
    int64_t product2 = inner * xl;                                         // Multiplier 2
    int64_t sum = ((int64_t)c0x << (FXP_C1_FRAC + FXP_XL_BITS - FXP_C0_FRAC)) + product2;
    return (int32_t)((sum + ((int64_t)1 << (shift2 - 1))) >> shift2);      // Rounded to 24 fraction bits
}

void LookupTablesOp(uint32_t index, int32_t lut, int32_t& c0x, int32_t& c1x, int32_t& c2x)
{
    c0x = sfu_coefficient_c0fxp[lut][index];
    c1x = sfu_coefficient_c1fxp[lut][index];
    c2x = sfu_coefficient_c2fxp[lut][index];
}

enum class ArgTypes
{
    ZERO,
    POSI,
    NEGA,
    PINF,
    NINF,
    NANF,
    POSDNORM,
    NEGDNORM,
    
    NUM_ARG_TYPE
};

enum class SR
{
    VALF, // Not a return type, set when no special return type should be used
    ZERO,
    ONEF,
    PINF,
    NINF,
    NANF,
    SZERO, // Zero with the input's sign
    SINF,  // Inf with the input's sign
    
    NUM_SPECIAL_RETURNS
};

// Denormal inputs are treated as zeros of the same sign (flush to zero)
SR SpecialReturnsTable[NUM_OPERANDS][(int)ArgTypes::NUM_ARG_TYPE] =
{
// -  ZERO      POSI        NEGA        PINF        NINF        NANF        POSDNORM    NEGDNORM
    // RECIP: 1/±0 = ±Inf, 1/±Inf = ±0
    { SR::SINF,  SR::VALF,  SR::VALF,   SR::SZERO,  SR::SZERO,  SR::NANF,   SR::SINF,   SR::SINF },
    // EXP2: 2^0 = 1, 2^+Inf = +Inf, 2^-Inf = +0
    { SR::ONEF,  SR::VALF,  SR::VALF,   SR::PINF,   SR::ZERO,   SR::NANF,   SR::ONEF,   SR::ONEF },
    // LOG2: log2(±0) = -Inf, log2(+Inf) = +Inf, negative = NaN
    { SR::NINF,  SR::VALF,  SR::NANF,   SR::PINF,   SR::NANF,   SR::NANF,   SR::NINF,   SR::NINF },
    // COS: cos(±0) = 1, cos(±Inf) = NaN
    { SR::ONEF,  SR::VALF,  SR::VALF,   SR::NANF,   SR::NANF,   SR::NANF,   SR::ONEF,   SR::ONEF },
    // SIN: sin(±0) = ±0, sin(±Inf) = NaN
    { SR::SZERO, SR::VALF,  SR::VALF,   SR::NANF,   SR::NANF,   SR::NANF,   SR::SZERO,  SR::SZERO },
    // RECSQRT: 1/sqrt(±0) = ±Inf, 1/sqrt(+Inf) = +0, negative = NaN
    { SR::SINF,  SR::VALF,  SR::NANF,   SR::ZERO,   SR::NANF,   SR::NANF,   SR::SINF,   SR::SINF },
    // SQRT: sqrt(±0) = ±0, sqrt(+Inf) = +Inf, negative = NaN
    { SR::SZERO, SR::VALF,  SR::NANF,   SR::PINF,   SR::NANF,   SR::NANF,   SR::SZERO,  SR::SZERO }
};

// ---------------------------------------------------------------------------------------------
// Shared modules: used by every operation
// ---------------------------------------------------------------------------------------------

// Returns SR::VALF when the operation must be computed, or which special value to return
SR CheckSpecialValues(const FloatParts& parts, SFU_OP op)
{
    // Detect special arg types
    bool is_mantissa_zero = (parts.mantissa == 0);
    bool is_exponent_zero = (parts.exponent == -127);
    bool is_exponent_128 = (parts.exponent == 128);
    bool is_denorm = is_exponent_zero && !is_mantissa_zero;
    bool sign = (bool)(parts.sign & 0x1);
    
    bool is_zero = is_exponent_zero && is_mantissa_zero;
    bool is_nan = is_exponent_128 && !is_mantissa_zero;
    bool is_inf = is_exponent_128 && is_mantissa_zero;
    
    bool is_pos_inf = is_inf && !sign;
    bool is_neg_inf = is_inf && sign;
    
    bool is_pos_dnorm = is_denorm && !sign;
    bool is_neg_dnorm = is_denorm && sign;
    
    bool is_positive = !sign && !is_zero && !is_nan && !is_inf && !is_denorm;
    bool is_negative = sign && !is_zero && !is_nan && !is_inf && !is_denorm;
    
    // Create bitmask of all arg types
    uint32_t arg_type_mask = (is_zero << 0) | (is_positive << 1) | (is_negative << 2) | (is_pos_inf << 3) |
                             (is_neg_inf << 4) | (is_nan << 5) | (is_pos_dnorm << 6) | (is_neg_dnorm << 7);
    ArgTypes arg_type = static_cast<ArgTypes>(__builtin_ffs(arg_type_mask) - 1); // Get index of first set bit
    return SpecialReturnsTable[(int)op][(int)arg_type];
}

float SpecialValue(SR special, bool sign)
{
    switch (special)
    {
        case SR::ZERO:
            return 0.0f;
        case SR::ONEF:
            return 1.0f;
        case SR::PINF:
            return INFINITY;
        case SR::NINF:
            return -INFINITY;
        case SR::NANF:
            return NAN;
        case SR::SZERO:
            return sign ? -0.0f : 0.0f;
        case SR::SINF:
            return sign ? -INFINITY : INFINITY;
        default:
            return NAN; // Should never hit
    }
}

// |x| as unsigned fixed point: a shifter, rounded to nearest. The result must fit 32 bits
uint32_t FloatToFixed(const FloatParts& parts, int32_t fraction_bits)
{
    uint32_t significand = 0x800000 | parts.mantissa;
    int32_t shift = 23 - fraction_bits - parts.exponent;
    if (shift <= 0)
        return significand << -shift;
    if (shift > 24)
        return 0;
    return (significand + (1u << (shift - 1))) >> shift;
}

// cos(pi * r), or cos(pi * (0.5 - r)) if mirrored, for r in [0, 0.5] with 24 fraction bits.
// The table stops just before 0.5, where the cosine is exactly 0
SmallScaleArg QuarterCosine(uint32_t r, bool mirrored)
{
    const uint32_t half = 0x800000; // 0.5
    SmallScaleArg arg;
    arg.lut = LUT_COS;
    arg.position = mirrored ? half - r : r;
    arg.zero = arg.position == half;
    arg.position &= 0x7FFFFF;
    return arg;
}

// Packs magnitude * 2^-24 * 2^exponent into a float, rounded to nearest (ties to even)
float NormalizeAndPack(bool sign, uint32_t magnitude, int32_t exponent)
{
    uint32_t sign_bit = (uint32_t)sign << 31;
    if (magnitude == 0)
        return std::bit_cast<float>(sign_bit);
    
    // Normalize: move the leading 1 to bit 23
    int32_t msb = 31 - std::countl_zero(magnitude); // Leading zero counter
    int32_t shift = msb - 23;
    uint32_t significand;
    if (shift <= 0)
        significand = magnitude << -shift;
    else
    {
        significand = magnitude >> shift;
        uint32_t dropped = magnitude & ((1u << shift) - 1);
        uint32_t half = 1u << (shift - 1);
        if (dropped > half || (dropped == half && (significand & 1)))
            ++significand;
    }
    
    int32_t res_exp = 127 + (msb - FXP_RESULT_FRAC) + exponent;
    if (significand == 0x1000000) // Rounding carried into the next power of two
    {
        significand >>= 1;
        ++res_exp;
    }
    
    if (res_exp <= 0)
        return std::bit_cast<float>(sign_bit);              // Denormal result: flushed to zero
    if (res_exp >= 255)
        return std::bit_cast<float>(sign_bit | 0x7F800000); // Overflow: Inf
    return std::bit_cast<float>(sign_bit | ((uint32_t)res_exp << 23) | (significand & 0x7FFFFF));
}

// Table lookup, interpolation, then pack (-1)^negate * (offset + table value) * 2^exponent
float Evaluate(const SmallScaleArg& arg, SFU_OP op)
{
    uint32_t lut_index = arg.position >> FXP_XL_BITS;           // Top 6 bits
    int32_t xl = arg.position & ((1 << FXP_XL_BITS) - 1);       // Low 17 bits
    
    int32_t c0x, c1x, c2x;
    LookupTablesOp(lut_index, arg.lut, c0x, c1x, c2x);
    int32_t result_fxp = approx(xl, c0x, c1x, c2x);
    
    const int32_t one = 1 << FXP_RESULT_FRAC;
    
    // The interpolation error can step just outside the function's own range: saturate.
    if (op == SFU_OP::RECIP && result_fxp < one / 2)
        result_fxp = one / 2;                                   // 1/x > 0.5 on [1,2)
    if (op == SFU_OP::COS || op == SFU_OP::SIN)                 // The quarter cosine is in [0,1]
        result_fxp = (arg.zero || result_fxp < 0) ? 0
                   : result_fxp > one                ? one
                   :                                   result_fxp;
    
    result_fxp += arg.offset * one;
    
    bool negative = result_fxp < 0;
    uint32_t magnitude = negative ? -(uint32_t)result_fxp : (uint32_t)result_fxp;
    
    return NormalizeAndPack(negative != arg.negate, magnitude, arg.exponent);
}

// ---------------------------------------------------------------------------------------------
// Range reductions: one per operation, from any normal x to a position in a table
// ---------------------------------------------------------------------------------------------

// 1/(m * 2^e) = 1/m * 2^-e
SmallScaleArg RangeReduceRecip(const FloatParts& parts)
{
    SmallScaleArg arg;
    arg.lut = LUT_RECIP;
    arg.position = parts.mantissa;
    arg.exponent = -parts.exponent;
    arg.negate = parts.sign;
    return arg;
}

// 2^x = 2^fraction * 2^integer, with integer = floor(x) and fraction in [0,1)
SmallScaleArg RangeReduceExp2(const FloatParts& parts)
{
    SmallScaleArg arg;
    arg.lut = LUT_EXP2;
    if (parts.exponent >= 8) // |x| >= 256: always overflows or underflows
    {
        arg.position = 0;
        arg.exponent = parts.sign ? -256 : 256;
        return arg;
    }
    // In two's complement, the top bits are floor(x) and the low 23 bits are the fraction,
    // for negative x too
    uint32_t magnitude = FloatToFixed(parts, 23);
    int32_t fixed = parts.sign ? -(int32_t)magnitude : (int32_t)magnitude;
    arg.position = fixed & 0x7FFFFF;
    arg.exponent = fixed >> 23;
    return arg;
}

// log2(m * 2^e) = e + log2(m)
SmallScaleArg RangeReduceLog2(const FloatParts& parts)
{
    SmallScaleArg arg;
    arg.lut = LUT_LOG2;
    arg.position = parts.mantissa;
    arg.offset = parts.exponent;
    return arg;
}

// 1/sqrt(m * 2^e) = 1/sqrt(m) * 2^(-e/2) for even e, 1/sqrt(2m) * 2^(-(e-1)/2) for odd e
SmallScaleArg RangeReduceRecSqrt(const FloatParts& parts)
{
    bool odd_exponent = (parts.exponent & 1) != 0;
    SmallScaleArg arg;
    arg.lut = odd_exponent ? LUT_RECSQRT2 : LUT_RECSQRT1;
    arg.position = parts.mantissa;
    arg.exponent = -(parts.exponent >> 1);
    return arg;
}

// sqrt(m * 2^e) = sqrt(m) * 2^(e/2) for even e, sqrt(2m) * 2^((e-1)/2) for odd e
SmallScaleArg RangeReduceSqrt(const FloatParts& parts)
{
    bool odd_exponent = (parts.exponent & 1) != 0;
    SmallScaleArg arg;
    arg.lut = odd_exponent ? LUT_SQRT2 : LUT_SQRT1;
    arg.position = parts.mantissa;
    arg.exponent = (parts.exponent >> 1) + 1; // + 1: the tables store sqrt / 2
    return arg;
}

// Bits of 1/pi: 64 zeros (for small x), then the fraction bits of 1/pi from 2^-1 down
const uint32_t ONE_OVER_PI[8] =
{
    0x00000000, 0x00000000, 0x517CC1B7, 0x27220A94, 0xFE13ABE8, 0xFA9A6EE0, 0x6DB14ACC, 0x9E21C820
};

// 17 consecutive bits of the ROM, starting at bit 'start' (0 = most significant)
uint32_t ReadOneOverPi(int32_t start)
{
    int32_t word = start >> 5;
    uint64_t two_words = ((uint64_t)ONE_OVER_PI[word] << 32) | ONE_OVER_PI[word + 1];
    return (two_words >> (64 - 17 - (start & 31))) & 0x1FFFF;
}

// Payne-Hanek: computes p = |x| / pi modulo 2, the position in the period of cos(pi * p),
// then folds p into the first quarter of the period, which is the only one in the table.
//
// |x| / pi = significand * 2^(e-23) * (1/pi), with a 24-bit integer significand.
//   - Bits of 1/pi that are worth 2 or more once multiplied by 2^(e-23) only add multiples of 2,
//     i.e. whole periods. They are never read, and that is what does the modulo.
//   - The next 51 bits are multiplied. Their lowest bit is worth 2^-50.
//   - The bits after that add less than 2^24 * 2^-50 = 2^-26, and are ignored.
// The 51 bits are 3 chunks of 17, so each product is one 27 x 18 multiplier.
SmallScaleArg RangeReduceSinCos(const FloatParts& parts, SFU_OP op)
{
    uint64_t significand = 0x800000 | parts.mantissa;
    int32_t e = parts.exponent < -27 ? -27 : parts.exponent; // Below this, all the bits read are 0
    int32_t start = e + 40; // ROM position of the bit worth 2^0 (1/pi's 2^-(e-23) bit)
    
    uint64_t product_hi  = significand * ReadOneOverPi(start);      // Multiplier 1
    uint64_t product_mid = significand * ReadOneOverPi(start + 17); // Multiplier 2
    uint64_t product_lo  = significand * ReadOneOverPi(start + 34); // Multiplier 3
    uint64_t sum = (product_hi << 34) + (product_mid << 17) + product_lo;
    
    // 50 fraction bits -> 24, rounded. Keeping 25 bits (1 integer bit) drops the multiples of 2
    uint32_t p = ((sum + (1ull << 25)) >> 26) & 0x1FFFFFF;
    
    // sin(pi * p) = cos(pi * (p + 1.5))
    if (op == SFU_OP::SIN)
        p = (p + 0x1800000) & 0x1FFFFFF;
    
    // Fold with r = position in the quarter:
    //   quarter 0:  cos(pi * r)          quarter 1: -cos(pi * (0.5 - r))
    //   quarter 2: -cos(pi * r)          quarter 3:  cos(pi * (0.5 - r))
    uint32_t quarter = p >> 23;
    uint32_t r = p & 0x7FFFFF;
    SmallScaleArg arg = QuarterCosine(r, quarter == 1 || quarter == 3);
    arg.negate = quarter == 1 || quarter == 2;
    
    // sin(-x) = -sin(x), and cos(-x) = cos(x)
    if (op == SFU_OP::SIN && parts.sign)
        arg.negate = !arg.negate;
    return arg;
}

SmallScaleArg RangeReduce(const FloatParts& parts, SFU_OP op)
{
    switch (op)
    {
        case SFU_OP::RECIP:
            return RangeReduceRecip(parts);
        case SFU_OP::EXP2:
            return RangeReduceExp2(parts);
        case SFU_OP::LOG2:
            return RangeReduceLog2(parts);
        case SFU_OP::COS:
        case SFU_OP::SIN:
            return RangeReduceSinCos(parts, op);
        case SFU_OP::RECSQRT:
            return RangeReduceRecSqrt(parts);
        case SFU_OP::SQRT:
            return RangeReduceSqrt(parts);
    }
}

// ---------------------------------------------------------------------------------------------
// Small scale: x is already in the table's range, its bits directly give the table position
// ---------------------------------------------------------------------------------------------

SmallScaleArg NoRangeReduction(const FloatParts& parts, SFU_OP op)
{
    SmallScaleArg arg;
    switch (op)
    {
        case SFU_OP::RECIP:   // [1,2)
            assert(!parts.sign && parts.exponent == 0);
            arg.lut = LUT_RECIP;
            arg.position = parts.mantissa;
            break;
        case SFU_OP::LOG2:    // [1,2)
            assert(!parts.sign && parts.exponent == 0);
            arg.lut = LUT_LOG2;
            arg.position = parts.mantissa;
            break;
        case SFU_OP::RECSQRT: // [1,4)
            assert(!parts.sign && (parts.exponent == 0 || parts.exponent == 1));
            arg.lut = parts.exponent == 1 ? LUT_RECSQRT2 : LUT_RECSQRT1;
            arg.position = parts.mantissa;
            break;
        case SFU_OP::SQRT:    // [1,4)
            assert(!parts.sign && (parts.exponent == 0 || parts.exponent == 1));
            arg.lut = parts.exponent == 1 ? LUT_SQRT2 : LUT_SQRT1;
            arg.position = parts.mantissa;
            arg.exponent = 1; // The tables store sqrt / 2
            break;
        case SFU_OP::EXP2:    // [0,1), 23 fraction bits
            assert(!parts.sign && parts.exponent < 0);
            arg.lut = LUT_EXP2;
            arg.position = FloatToFixed(parts, 23);
            if (arg.position > 0x7FFFFF) // Rounded up to 1
                arg.position = 0x7FFFFF;
            break;
        case SFU_OP::COS:     // cos(pi * x), x in [0,0.5), 24 fraction bits
            assert(!parts.sign && parts.exponent < -1);
            arg = QuarterCosine(FloatToFixed(parts, 24), false);
            break;
        case SFU_OP::SIN:     // sin(pi * x) = cos(pi * (0.5 - x))
            assert(!parts.sign && parts.exponent < -1);
            arg = QuarterCosine(FloatToFixed(parts, 24), true);
            break;
    }
    return arg;
}

// ---------------------------------------------------------------------------------------------
// SFU pipelines
// ---------------------------------------------------------------------------------------------

float ExecuteSFU_SmallScale(float x, SFU_OP op)
{
    FloatParts parts = DecomposeFloat(x);
    SR special = CheckSpecialValues(parts, op);
    if (special != SR::VALF)
        return SpecialValue(special, parts.sign);
    
    SmallScaleArg arg = NoRangeReduction(parts, op);
    return Evaluate(arg, op);
}

float ExecuteSFU(float x, SFU_OP op)
{
    FloatParts parts = DecomposeFloat(x);
    SR special = CheckSpecialValues(parts, op);
    if (special != SR::VALF)
        return SpecialValue(special, parts.sign);
    
    // Small-angle bypass: sin(x) = x - x^3/6 + ..., so for |x| < 2^-8 returning x is off by
    // less than 2^-26, better than the table
    if (op == SFU_OP::SIN && parts.exponent < -8)
        return x;
    
    SmallScaleArg arg = RangeReduce(parts, op);
    return Evaluate(arg, op);
}

void LoadLUTs()
{
#define LUT_SIZE (sizeof(int32_t) * 64)
    // Recp
    std::memcpy(sfu_coefficient_c0fxp[LUT_RECIP], SFU::recp_coefficient_a0fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c1fxp[LUT_RECIP], SFU::recp_coefficient_a1fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c2fxp[LUT_RECIP], SFU::recp_coefficient_a2fxp, LUT_SIZE);
    // Exp2
    std::memcpy(sfu_coefficient_c0fxp[LUT_EXP2], SFU::exp2_coefficient_a0fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c1fxp[LUT_EXP2], SFU::exp2_coefficient_a1fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c2fxp[LUT_EXP2], SFU::exp2_coefficient_a2fxp, LUT_SIZE);
    // Log2
    std::memcpy(sfu_coefficient_c0fxp[LUT_LOG2], SFU::log2_coefficient_a0fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c1fxp[LUT_LOG2], SFU::log2_coefficient_a1fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c2fxp[LUT_LOG2], SFU::log2_coefficient_a2fxp, LUT_SIZE);
    // Cos
    std::memcpy(sfu_coefficient_c0fxp[LUT_COS], SFU::cos_coefficient_a0fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c1fxp[LUT_COS], SFU::cos_coefficient_a1fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c2fxp[LUT_COS], SFU::cos_coefficient_a2fxp, LUT_SIZE);
    // Recsqrt1
    std::memcpy(sfu_coefficient_c0fxp[LUT_RECSQRT1], SFU::recsqrt1_coefficient_a0fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c1fxp[LUT_RECSQRT1], SFU::recsqrt1_coefficient_a1fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c2fxp[LUT_RECSQRT1], SFU::recsqrt1_coefficient_a2fxp, LUT_SIZE);
    // Recsqrt2
    std::memcpy(sfu_coefficient_c0fxp[LUT_RECSQRT2], SFU::recsqrt2_coefficient_a0fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c1fxp[LUT_RECSQRT2], SFU::recsqrt2_coefficient_a1fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c2fxp[LUT_RECSQRT2], SFU::recsqrt2_coefficient_a2fxp, LUT_SIZE);
    // Sqrt1
    std::memcpy(sfu_coefficient_c0fxp[LUT_SQRT1], SFU::sqrt1_coefficient_a0fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c1fxp[LUT_SQRT1], SFU::sqrt1_coefficient_a1fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c2fxp[LUT_SQRT1], SFU::sqrt1_coefficient_a2fxp, LUT_SIZE);
    // Sqrt2
    std::memcpy(sfu_coefficient_c0fxp[LUT_SQRT2], SFU::sqrt2_coefficient_a0fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c1fxp[LUT_SQRT2], SFU::sqrt2_coefficient_a1fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c2fxp[LUT_SQRT2], SFU::sqrt2_coefficient_a2fxp, LUT_SIZE);
}

}
