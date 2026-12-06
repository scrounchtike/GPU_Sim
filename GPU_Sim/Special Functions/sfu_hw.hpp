#ifndef SFU_HW_HPP
#define SFU_HW_HPP

#include "remez_poly.hpp"

#include <cmath>

#define NUM_OPERANDS 6
enum class SFU_OP
{
    RECIP, EXP2, LOG2, COS, SIN, RECSQRT
};

namespace SFU_HW
{

// Recp, exp2, log2, cos, recsqrt1, recsqrt2
#define NUM_LUTS 6
extern int32_t sfu_coefficient_c0fxp[NUM_LUTS][64];
extern int32_t sfu_coefficient_c1fxp[NUM_LUTS][64];
extern int32_t sfu_coefficient_c2fxp[NUM_LUTS][64];

struct FloatParts
{
    int8_t sign;
    int32_t exponent; // Unbiased
    int32_t mantissa; // Without implicit 1
};

float ExecuteSFU(float x, SFU_OP op);

void LoadLUTs();

}




namespace SFU_SW
{

inline float ExecuteSFU_SW(float x, SFU_OP op)
{
    switch (op)
    {
        case SFU_OP::RECIP:
            return 1.0f / x;
        case SFU_OP::EXP2:
            return std::exp2f(x);
        case SFU_OP::LOG2:
            return std::log2f(x);
        case SFU_OP::COS:
            return std::cosf(x);
        case SFU_OP::SIN:
            return sinf(x);
        case SFU_OP::RECSQRT:
            return 1.0f / std::sqrtf(x);
        default:
            return x;
    };
}

}

#endif // !SFU_HW_HPP
