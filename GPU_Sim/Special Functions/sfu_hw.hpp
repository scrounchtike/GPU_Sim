#ifndef SFU_HW_HPP
#define SFU_HW_HPP

#include "remez_poly.hpp"

#include <cmath>

#define NUM_OPERANDS 7
enum class SFU_OP
{
    RECIP, EXP2, LOG2, COS, SIN, RECSQRT, SQRT
};

namespace SFU_HW
{

// Recp, exp2, log2, cos, recsqrt1, recsqrt2, sqrt1, sqrt2
#define NUM_LUTS 8
#define LUT_SQRT1 6 // sqrt on [1,2): even input exponent
#define LUT_SQRT2 7 // sqrt on [2,4): odd input exponent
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
        case SFU_OP::SQRT:
            return std::sqrtf(x);
        default:
            return x;
    };
}

}

#endif // !SFU_HW_HPP
