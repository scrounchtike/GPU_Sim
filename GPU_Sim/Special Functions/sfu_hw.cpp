
#include "sfu_hw.hpp"

#include <cinttypes>
#include <iostream>
#include <cassert>

namespace SFU_HW
{

int32_t sfu_coefficient_c0fxp[NUM_LUTS][64];
int32_t sfu_coefficient_c1fxp[NUM_LUTS][64];
int32_t sfu_coefficient_c2fxp[NUM_LUTS][64];

float fxp24_to_float(int32_t fxp24)
{
    bool sign = (fxp24 & 0x80000000) != 0; // Check sign bit
    uint32_t abs_fxp24 = (fxp24 < 0) ? -fxp24 : fxp24;
    int32_t clz = __builtin_clz(abs_fxp24);
    int32_t shift = clz - 8;
    
    uint32_t mantissa;
    if (shift >= 0)
    {
        mantissa = abs_fxp24 << shift;
    }
    else
    {
        // Rounding: check the bit that will be shifted out
        uint32_t round_bit = 1 << (-shift - 1);
        bool sticky = (abs_fxp24 & (round_bit - 1)) != 0;
        bool bit_to_round = (abs_fxp24 & round_bit) != 0;
        
        mantissa = abs_fxp24 >> (-shift);
        
        // Round to nearest, ties to even
        if (bit_to_round && (sticky || (mantissa & 1)))
        {
            mantissa++;
            //            if (mantissa >> 24)
            if (mantissa & 0x1000000)
            { // Carry overflow
                mantissa >>= 1;
                clz--;
            }
        }
    }
    // E = (31 - lz) - 24 + 127;
    uint32_t exp_bits = (134 - clz);
    
    uint32_t raw = (sign << 31) | ((exp_bits & 0xFF) << 23) | (mantissa & 0x7FFFFF);
    return *reinterpret_cast<float*>(&raw);
}

FloatParts DecomposeFloat(float x)
{
    int32_t bits = *reinterpret_cast<int32_t*>(&x);
    FloatParts parts;
    parts.sign = (bits >> 31) & 0x1;
    parts.exponent = ((bits >> 23) & 0xFF) - 127; // Unbias the exponent
    parts.mantissa = bits & 0x7FFFFF; // Get mantissa bits without implicit 1
    return parts;
}

int32_t approx(int32_t xl, int32_t c0x, int32_t c1x, int32_t c2x)
{
    using namespace SFU;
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

void Modf(float x, int32_t& intpart, uint32_t& f_fixed)
{
    int32_t xbits = *reinterpret_cast<int32_t*>(&x);
    int32_t exp = (int32_t)((xbits >> 23) & 0xFF) - 127;

    if (exp < 0)
    {
        // Case A: x is in [0.0, 1.0)
        // The integer part is automatically 0
        //intpart = 0.0f;
        intpart = 0;
        
        // The entire mantissa belongs to the fraction.
        // We just restore the implicit 1 and shift it to match the 23-bit fixed-point scale.
        uint32_t mantissa = xbits & 0x7FFFFF;
        uint32_t full_mantissa = 0x800000 | mantissa;
        
        // Shift right depending on how small the exponent is
        f_fixed = full_mantissa >> (-exp);
    }
    else if (exp >= 23)
    {
        // Case B: x is a pure integer or too large to have fractional bits left
        // We can calculate the integer value directly from the bits
        uint32_t mantissa = xbits & 0x7FFFFF;
        uint32_t full_mantissa = 0x800000 | mantissa;
        
        intpart = static_cast<int32_t>(full_mantissa << (exp - 23));
        f_fixed = 0;
    }
    else
    {
        // Case C: x is in [1.0, 8388608.0), meaning the decimal point splits the mantissa
        int32_t frac_bits_count = 23 - exp;
        uint32_t frac_mask = (1U << frac_bits_count) - 1U;
        
        // 1. Isolate and align fractional bits for the Q23 result
        uint32_t frac_bits = xbits & frac_mask;
        f_fixed = frac_bits << exp;
        
        // 2. Isolate integer bits from the mantissa and restore the implicit 1
        uint32_t mantissa = xbits & 0x7FFFFF;
        uint32_t full_mantissa = 0x800000 | mantissa;
        
        // Shift away the fractional bits to leave only the raw integer value
        intpart = static_cast<int32_t>(full_mantissa >> frac_bits_count);
    }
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

float ExecuteSFU(float x, SFU_OP op)
{
    // Extract float bits
    FloatParts parts = DecomposeFloat(x);
    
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
    /*
     ZERO,
     POSI,
     NEGA,
     PINF,
     NINF,
     NANF,
     POSDNORM,
     NEGDNORM,
     */
    ArgTypes arg_type = static_cast<ArgTypes>(__builtin_ffs(arg_type_mask) - 1); // Get index of first set bit
    SR special_ret = SpecialReturnsTable[(int)op][(int)arg_type];
    
    // Check if argument is valid for operation
    if (special_ret != SR::VALF)
    {
        switch (special_ret)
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
    
    //assert(false);
    
    // Perform range reduction before getting xl and LUT index
    
    
    uint32_t xl = parts.mantissa & 0x01FFFF; // Get 17 lower bits
    int32_t lut_index = (parts.mantissa >> 17) & 0x3F; // top 6 bits
    
    // LUT select: SQRT picks its table from the exponent's parity,
    // sqrt(m * 2^e) = sqrt(m) * 2^(e/2) for even e, sqrt(2m) * 2^((e-1)/2) for odd e
    bool odd_exponent = (parts.exponent & 1) != 0;
    int32_t lut = op == SFU_OP::SQRT ? (odd_exponent ? LUT_SQRT2 : LUT_SQRT1) : (int32_t)op;
    
    int32_t c0x, c1x, c2x;
    LookupTablesOp(lut_index, lut, c0x, c1x, c2x);
    
    int32_t result_fxp = approx(xl, c0x, c1x, c2x);
    
    // Normalization clamp: the result is in [0.5, 1), i.e. bit 23 set in 24-fraction-bit fixed
    // point. At the ends of a table the evaluation error can step just outside (e.g. 1/1.99999988
    // gives slightly below 0.5), which would wrap the mantissa. Saturate to the range instead.
    const int32_t fxp_half = 0x800000;  // 0.5
    const int32_t fxp_max = 0xFFFFFF;   // Largest value below 1
    bool below_range = result_fxp < fxp_half;
    bool above_range = result_fxp > fxp_max;
    result_fxp = below_range ? fxp_half
               : above_range ? fxp_max
               :               result_fxp;
    //assert(result_fxp >= 0x400000 && result_fxp < 0x800000); // Result should be in [1, 2) in fixed point
    
    
    // Repack result
    //int32_t res_exp = ((res_bits >> 23) & 0xFF) - parts.exponent;
    // The tables give a result in [0.5, 1), i.e. 2^-1 * (1 + mantissa)
    //   RECIP: 1/(m * 2^e)   = (1/m) * 2^-e        -> biased exponent 126 - e
    //   SQRT:  sqrt(m * 2^e) = (sqrt(..)/2) * 2^(floor(e/2) + 1) -> biased exponent 127 + floor(e/2)
    int32_t res_exp = op == SFU_OP::SQRT ? 127 + (parts.exponent >> 1)
                    :                      126 - parts.exponent;
    
    // Handle Underflow/Overflow for the exponent
    if (res_exp <= 0)
        return parts.sign ? -0.0f : 0.0f;  // Denormal result: flushed to zero
    if (res_exp >= 255)
        return (parts.sign) ? -INFINITY : INFINITY;
    
    // Pack result
    uint32_t final_bits = (parts.sign << 31) | ((uint32_t)res_exp << 23) | (result_fxp & 0x7FFFFF);
    return *reinterpret_cast<float*>(&final_bits);
}

void LoadLUTs()
{
#define LUT_SIZE (sizeof(int32_t) * 64)
    // Recp
    std::memcpy(sfu_coefficient_c0fxp[0], SFU::recp_coefficient_a0fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c1fxp[0], SFU::recp_coefficient_a1fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c2fxp[0], SFU::recp_coefficient_a2fxp, LUT_SIZE);
    // Exp2
    std::memcpy(sfu_coefficient_c0fxp[1], SFU::exp2_coefficient_a0fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c1fxp[1], SFU::exp2_coefficient_a1fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c2fxp[1], SFU::exp2_coefficient_a2fxp, LUT_SIZE);
    // Log2
    std::memcpy(sfu_coefficient_c0fxp[2], SFU::log2_coefficient_a0fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c1fxp[2], SFU::log2_coefficient_a1fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c2fxp[2], SFU::log2_coefficient_a2fxp, LUT_SIZE);
    // Cos
    std::memcpy(sfu_coefficient_c0fxp[3], SFU::cos_coefficient_a0fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c1fxp[3], SFU::cos_coefficient_a1fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c2fxp[3], SFU::cos_coefficient_a2fxp, LUT_SIZE);
    // Recsqrt1
    std::memcpy(sfu_coefficient_c0fxp[4], SFU::recsqrt1_coefficient_a0fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c1fxp[4], SFU::recsqrt1_coefficient_a1fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c2fxp[4], SFU::recsqrt1_coefficient_a2fxp, LUT_SIZE);
    // Recsqrt2
    std::memcpy(sfu_coefficient_c0fxp[5], SFU::recsqrt2_coefficient_a0fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c1fxp[5], SFU::recsqrt2_coefficient_a1fxp, LUT_SIZE);
    std::memcpy(sfu_coefficient_c2fxp[5], SFU::recsqrt2_coefficient_a2fxp, LUT_SIZE);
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
