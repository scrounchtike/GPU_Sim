
#ifndef SFU_HPP
#define SFU_HPP

#include "sollya.h"

namespace SFU
{

extern float recp_coefficient_c0[64];
extern float recp_coefficient_c1[64];
extern float recp_coefficient_c2[64];
extern float recp_max_error[64];
extern float recp_coefficient_a0[64];
extern float recp_coefficient_a1[64];
extern float recp_coefficient_a2[64];
extern float recp_max_error_a[64];
extern int32_t recp_coefficient_a0fxp[64];
extern int32_t recp_coefficient_a1fxp[64];
extern int32_t recp_coefficient_a2fxp[64];

extern float exp2_coefficient_c0[64];
extern float exp2_coefficient_c1[64];
extern float exp2_coefficient_c2[64];
extern float exp2_max_error[64];
extern float exp2_coefficient_a0[64];
extern float exp2_coefficient_a1[64];
extern float exp2_coefficient_a2[64];
extern float exp2_max_error_a[64];
extern int32_t exp2_coefficient_a0fxp[64];
extern int32_t exp2_coefficient_a1fxp[64];
extern int32_t exp2_coefficient_a2fxp[64];

extern float log2_coefficient_c0[64];
extern float log2_coefficient_c1[64];
extern float log2_coefficient_c2[64];
extern float log2_max_error[64];
extern float log2_coefficient_a0[64];
extern float log2_coefficient_a1[64];
extern float log2_coefficient_a2[64];
extern float log2_max_error_a[64];
extern int32_t log2_coefficient_a0fxp[64];
extern int32_t log2_coefficient_a1fxp[64];
extern int32_t log2_coefficient_a2fxp[64];

extern float cos_coefficient_c0[64];
extern float cos_coefficient_c1[64];
extern float cos_coefficient_c2[64];
extern float cos_max_error[64];
extern float cos_coefficient_a0[64];
extern float cos_coefficient_a1[64];
extern float cos_coefficient_a2[64];
extern float cos_max_error_a[64];
extern int32_t cos_coefficient_a0fxp[64];
extern int32_t cos_coefficient_a1fxp[64];
extern int32_t cos_coefficient_a2fxp[64];

extern float recsqrt1_coefficient_c0[64];
extern float recsqrt1_coefficient_c1[64];
extern float recsqrt1_coefficient_c2[64];
extern float recsqrt1_max_error[64];
extern float recsqrt1_coefficient_a0[64];
extern float recsqrt1_coefficient_a1[64];
extern float recsqrt1_coefficient_a2[64];
extern float recsqrt1_max_error_a[64];
extern int32_t recsqrt1_coefficient_a0fxp[64];
extern int32_t recsqrt1_coefficient_a1fxp[64];
extern int32_t recsqrt1_coefficient_a2fxp[64];

extern float recsqrt2_coefficient_c0[64];
extern float recsqrt2_coefficient_c1[64];
extern float recsqrt2_coefficient_c2[64];
extern float recsqrt2_max_error[64];
extern float recsqrt2_coefficient_a0[64];
extern float recsqrt2_coefficient_a1[64];
extern float recsqrt2_coefficient_a2[64];
extern float recsqrt2_max_error_a[64];
extern int32_t recsqrt2_coefficient_a0fxp[64];
extern int32_t recsqrt2_coefficient_a1fxp[64];
extern int32_t recsqrt2_coefficient_a2fxp[64];


void ComputeRecpCoeficients(sollya_obj_t f, sollya_obj_t degree);
void ComputeExp2Coefficients(sollya_obj_t f, sollya_obj_t degree);
void ComputeLog2Coefficients(sollya_obj_t f, sollya_obj_t degree);
void ComputeCosCoefficients(sollya_obj_t f, sollya_obj_t degree);
void ComputeRecSqrtCoefficients(sollya_obj_t f, sollya_obj_t degree);

void ComputeCoefficients();


}

#endif // !SFU_HPP
