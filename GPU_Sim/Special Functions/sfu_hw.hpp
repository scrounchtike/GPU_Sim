#ifndef SFU_HW_HPP
#define SFU_HW_HPP

#include "remez/remez_poly.hpp"

#include <cmath>

#define NUM_OPERANDS 7
enum class SFU_OP
{
    RECIP, EXP2, LOG2, COS, SIN, RECSQRT, SQRT
};

namespace SFU_HW
{

#define NUM_LUTS 8
#define LUT_RECIP 0
#define LUT_EXP2 1
#define LUT_LOG2 2
#define LUT_COS 3      // cos(pi * x) on [0,0.5), also used for sin
#define LUT_RECSQRT1 4 // 1/sqrt on [1,2): even input exponent
#define LUT_RECSQRT2 5 // 1/sqrt on [2,4): odd input exponent
#define LUT_SQRT1 6    // sqrt/2 on [1,2): even input exponent
#define LUT_SQRT2 7    // sqrt/2 on [2,4): odd input exponent
extern int32_t sfu_coefficient_c0fxp[NUM_LUTS][64];
extern int32_t sfu_coefficient_c1fxp[NUM_LUTS][64];
extern int32_t sfu_coefficient_c2fxp[NUM_LUTS][64];

struct FloatParts
{
    int8_t sign;
    int32_t exponent; // Unbiased
    int32_t mantissa; // Without implicit 1
};

// What the tables need to compute a result:
//   result = (-1)^negate * (offset + table(position)) * 2^exponent
struct SmallScaleArg
{
    int32_t lut = 0;
    uint32_t position = 0; // 23 bits: top 6 = table index, low 17 = xl
    int32_t offset = 0;    // Only used by LOG2
    int32_t exponent = 0;
    bool negate = false;
    bool zero = false;     // Only used by COS and SIN: the table value is cos(pi/2) = 0
};

// x must already be in the table's range: RECIP, LOG2 [1,2), RECSQRT, SQRT [1,4), EXP2 [0,1),
// and COS, SIN [0,0.5) where they compute cos(pi * x) and sin(pi * x)
float ExecuteSFU_SmallScale(float x, SFU_OP op);

// Any x: range reduction, then the small scale. COS and SIN take radians
float ExecuteSFU(float x, SFU_OP op);

// Range reductions
SmallScaleArg RangeReduceRecip(const FloatParts& parts);
SmallScaleArg RangeReduceExp2(const FloatParts& parts);
SmallScaleArg RangeReduceLog2(const FloatParts& parts);
SmallScaleArg RangeReduceSinCos(const FloatParts& parts, SFU_OP op);
SmallScaleArg RangeReduceRecSqrt(const FloatParts& parts);
SmallScaleArg RangeReduceSqrt(const FloatParts& parts);

FloatParts DecomposeFloat(float x);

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
            return (float)(1.0 / std::sqrt((double)x)); // In double: only one float rounding
        case SFU_OP::SQRT:
            return std::sqrtf(x);
        default:
            return x;
    };
}

}

#endif // !SFU_HW_HPP
