
#include "sfu_hw.hpp"

#include <cinttypes>
#include <iostream>
#include <cassert>

namespace SFU_HW
{

int32_t sfu_coefficient_c0fxp[NUM_LUTS][64];
int32_t sfu_coefficient_c1fxp[NUM_LUTS][64];
int32_t sfu_coefficient_c2fxp[NUM_LUTS][64];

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
}

void LookupTablesOp(uint32_t index, SFU_OP op, int32_t& c0x, int32_t& c1x, int32_t& c2x)
{
    int32_t op_idx = (int32_t)op;
    
    c0x = sfu_coefficient_c0fxp[op_idx][index];
    c1x = sfu_coefficient_c1fxp[op_idx][index];
    c2x = sfu_coefficient_c2fxp[op_idx][index];
}

void Modf(float x, int32_t& intpart, uint32_t& f_fixed)
{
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
    
    NUM_SPECIAL_RETURNS
};

SR SpecialReturnsTable[NUM_OPERANDS][(int)ArgTypes::NUM_ARG_TYPE] =
{
// -  ZERO      POSI        NEGA        PINF        NINF        NANF        POSDNORM    NEGDNORM
    // RECIP
    { SR::PINF, SR::VALF,   SR::VALF,   SR::ZERO,   SR::ZERO,   SR::NANF,   SR::PINF,   SR::NINF },
    // EXP2
    { SR::ONEF, SR::VALF,   SR::VALF,   SR::PINF,   SR::ZERO,   SR::NANF,   SR::ONEF,   SR::ONEF },
    // LOG2
    { SR::NINF, SR::VALF,   SR::NANF,   SR::PINF,   SR::NANF,   SR::NANF,   SR::NANF,   SR::NANF },
    // COS
    { SR::ONEF, SR::VALF,   SR::VALF,   SR::NANF,   SR::NANF,   SR::NANF,   SR::ONEF,   SR::ONEF },
    // SIN
    { SR::ZERO, SR::VALF,   SR::VALF,   SR::NANF,   SR::NANF,   SR::NANF,   SR::ZERO,   SR::ZERO },
    // RECSQRT
    { SR::PINF, SR::VALF,   SR::NANF,   SR::ZERO,   SR::NANF,   SR::NANF,   SR::NANF,   SR::NANF }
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
            default:
                return NAN; // Should never hit
        }
    }
    
    //assert(false);
    
    // Perform range reduction before getting xl and LUT index
    
    
    uint32_t xl = parts.mantissa & 0x01FFFF; // Get 17 lower bits
    int32_t lut_index = (parts.mantissa >> 17) & 0x3F; // top 6 bits
    
    int32_t c0x, c1x, c2x;
    LookupTablesOp(lut_index, op, c0x, c1x, c2x);
    
    int32_t result_fxp = approx(xl, c0x, c1x, c2x);
    //assert(result_fxp >= 0x400000 && result_fxp < 0x800000); // Result should be in [1, 2) in fixed point
    
    
    // Repack result
    //int32_t res_exp = ((res_bits >> 23) & 0xFF) - parts.exponent;
    // For RECIP
    int32_t res_exp = 126 - parts.exponent;
    
    // Handle Underflow/Overflow for the exponent
    if (res_exp <= 0)
        return 0.0f;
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
}

}
