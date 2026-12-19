
#ifndef SFU_HPP
#define SFU_HPP

#include "sollya.h"

namespace SFU
{

// Fixed-point format of the small-range tables (the a*fxp tables), sized for one Xilinx
// DSP48E2 multiplier (27 x 18 bits signed) per product in approx(). With t = xl * 2^-17 in [0,1)
// the offset in the segment, each segment is a0 + a1 * t + a2 * t^2, stored with:
constexpr int FXP_C0_FRAC = 26;  // a0: |a0| < 2, 28 bits signed (adder input, not a multiplier operand)
constexpr int FXP_C1_FRAC = 28;  // a1: and a1 + a2 * t, multiplier operand, must fit 27 bits signed
constexpr int FXP_C2_FRAC = 32;  // a2: multiplier operand, must fit 27 bits signed
constexpr int FXP_XL_BITS = 17;  // xl: unsigned, the multipliers' 18-bit operand
constexpr int FXP_RESULT_FRAC = 24;

// DSP48E2 port widths (two's complement): every table entry is checked against these when generated
constexpr int DSP_A_BITS = 27;    // Multiplier operand: a2, and a1 + a2 * t
constexpr int DSP_B_BITS = 18;    // Multiplier operand: xl
constexpr int DSP_ACC_BITS = 48;  // Accumulator: a0 + (a1 + a2 * t) * t
static_assert(FXP_XL_BITS <= DSP_B_BITS - 1, "xl (unsigned) must fit the signed B port");

// Rounding error of approx() itself (on top of the polynomial's own error): rounding a2 * t
// to a1's format, then rounding the result to 24 fraction bits, each at most half an LSB
const double FXP_EVAL_ERROR = 0x1p-29 + 0x1p-25;  // 2^-(FXP_C1_FRAC + 1) + 2^-(FXP_RESULT_FRAC + 1)

extern float recp_coefficient_a0[64];
extern float recp_coefficient_a1[64];
extern float recp_coefficient_a2[64];
extern float recp_max_error_a[64];
extern int32_t recp_coefficient_a0fxp[64];
extern int32_t recp_coefficient_a1fxp[64];
extern int32_t recp_coefficient_a2fxp[64];

extern float exp2_coefficient_a0[64];
extern float exp2_coefficient_a1[64];
extern float exp2_coefficient_a2[64];
extern float exp2_max_error_a[64];
extern int32_t exp2_coefficient_a0fxp[64];
extern int32_t exp2_coefficient_a1fxp[64];
extern int32_t exp2_coefficient_a2fxp[64];

extern float log2_coefficient_a0[64];
extern float log2_coefficient_a1[64];
extern float log2_coefficient_a2[64];
extern float log2_max_error_a[64];
extern int32_t log2_coefficient_a0fxp[64];
extern int32_t log2_coefficient_a1fxp[64];
extern int32_t log2_coefficient_a2fxp[64];

extern float cos_coefficient_a0[64];
extern float cos_coefficient_a1[64];
extern float cos_coefficient_a2[64];
extern float cos_max_error_a[64];
extern int32_t cos_coefficient_a0fxp[64];
extern int32_t cos_coefficient_a1fxp[64];
extern int32_t cos_coefficient_a2fxp[64];

extern float recsqrt1_coefficient_a0[64];
extern float recsqrt1_coefficient_a1[64];
extern float recsqrt1_coefficient_a2[64];
extern float recsqrt1_max_error_a[64];
extern int32_t recsqrt1_coefficient_a0fxp[64];
extern int32_t recsqrt1_coefficient_a1fxp[64];
extern int32_t recsqrt1_coefficient_a2fxp[64];

extern float recsqrt2_coefficient_a0[64];
extern float recsqrt2_coefficient_a1[64];
extern float recsqrt2_coefficient_a2[64];
extern float recsqrt2_max_error_a[64];
extern int32_t recsqrt2_coefficient_a0fxp[64];
extern int32_t recsqrt2_coefficient_a1fxp[64];
extern int32_t recsqrt2_coefficient_a2fxp[64];

// sqrt(x) / 2 (halved so results are in [0.5, 1), the same fixed-point format as recp)
extern float sqrt1_coefficient_a0[64];
extern float sqrt1_coefficient_a1[64];
extern float sqrt1_coefficient_a2[64];
extern float sqrt1_max_error_a[64];
extern int32_t sqrt1_coefficient_a0fxp[64];
extern int32_t sqrt1_coefficient_a1fxp[64];
extern int32_t sqrt1_coefficient_a2fxp[64];

extern float sqrt2_coefficient_a0[64];
extern float sqrt2_coefficient_a1[64];
extern float sqrt2_coefficient_a2[64];
extern float sqrt2_max_error_a[64];
extern int32_t sqrt2_coefficient_a0fxp[64];
extern int32_t sqrt2_coefficient_a1fxp[64];
extern int32_t sqrt2_coefficient_a2fxp[64];


void ComputeRecpCoeficients(sollya_obj_t degree);
void ComputeExp2Coefficients(sollya_obj_t degree);
void ComputeLog2Coefficients(sollya_obj_t degree);
void ComputeCosCoefficients(sollya_obj_t degree);
void ComputeRecSqrtCoefficients(sollya_obj_t degree);
void ComputeSqrtCoefficients(sollya_obj_t degree);

void ComputeCoefficients();


}

#endif // !SFU_HPP
