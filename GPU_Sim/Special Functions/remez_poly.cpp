
#include "remez_poly.hpp"

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <iostream>
#include <cassert>
#include <cmath>
#include <cstdlib>

#include "sollya.h"

namespace SFU
{

float recp_coefficient_a0[64];
float recp_coefficient_a1[64];
float recp_coefficient_a2[64];
float recp_max_error_a[64];
int32_t recp_coefficient_a0fxp[64];
int32_t recp_coefficient_a1fxp[64];
int32_t recp_coefficient_a2fxp[64];

float exp2_coefficient_a0[64];
float exp2_coefficient_a1[64];
float exp2_coefficient_a2[64];
float exp2_max_error_a[64];
int32_t exp2_coefficient_a0fxp[64];
int32_t exp2_coefficient_a1fxp[64];
int32_t exp2_coefficient_a2fxp[64];

float log2_coefficient_a0[64];
float log2_coefficient_a1[64];
float log2_coefficient_a2[64];
float log2_max_error_a[64];
int32_t log2_coefficient_a0fxp[64];
int32_t log2_coefficient_a1fxp[64];
int32_t log2_coefficient_a2fxp[64];

float cos_coefficient_a0[64];
float cos_coefficient_a1[64];
float cos_coefficient_a2[64];
float cos_max_error_a[64];
int32_t cos_coefficient_a0fxp[64];
int32_t cos_coefficient_a1fxp[64];
int32_t cos_coefficient_a2fxp[64];

float recsqrt1_coefficient_a0[64];
float recsqrt1_coefficient_a1[64];
float recsqrt1_coefficient_a2[64];
float recsqrt1_max_error_a[64];
int32_t recsqrt1_coefficient_a0fxp[64];
int32_t recsqrt1_coefficient_a1fxp[64];
int32_t recsqrt1_coefficient_a2fxp[64];

float recsqrt2_coefficient_a0[64];
float recsqrt2_coefficient_a1[64];
float recsqrt2_coefficient_a2[64];
float recsqrt2_max_error_a[64];
int32_t recsqrt2_coefficient_a0fxp[64];
int32_t recsqrt2_coefficient_a1fxp[64];
int32_t recsqrt2_coefficient_a2fxp[64];

float sqrt1_coefficient_a0[64];
float sqrt1_coefficient_a1[64];
float sqrt1_coefficient_a2[64];
float sqrt1_max_error_a[64];
int32_t sqrt1_coefficient_a0fxp[64];
int32_t sqrt1_coefficient_a1fxp[64];
int32_t sqrt1_coefficient_a2fxp[64];

float sqrt2_coefficient_a0[64];
float sqrt2_coefficient_a1[64];
float sqrt2_coefficient_a2[64];
float sqrt2_max_error_a[64];
int32_t sqrt2_coefficient_a0fxp[64];
int32_t sqrt2_coefficient_a1fxp[64];
int32_t sqrt2_coefficient_a2fxp[64];


#define SOLLYA_VERBOSE 0
constexpr const float SOLLYA_VERB_LEVEL = SOLLYA_VERBOSE ? 1.0f : 0.0f;
constexpr const char* SOLLYA_VERB_STR = SOLLYA_VERBOSE ? "on" : "off";

sollya_obj_t idx0, idx1, idx2;

void ComputeCoefficients()
{
    sollya_lib_init();
    
    // Silence all warnings and info messages
    sollya_obj_t verbosity_level = sollya_lib_constant_from_double(SOLLYA_VERB_LEVEL);
    sollya_lib_set_verbosity(verbosity_level);
    sollya_lib_clear_obj(verbosity_level);

    // Optional: Turn off general display messages
    sollya_obj_t off_val = sollya_lib_parse_string(SOLLYA_VERB_STR);
    sollya_lib_set_display(off_val);
    sollya_lib_clear_obj(off_val);
        
    
    sollya_obj_t degree = sollya_lib_constant_from_double(2.0);
    
    // Pre-verify base objects
    if (sollya_lib_obj_is_error(degree))
    {
        std::cerr << "Initialization failed: f or deg is an error object." << std::endl;
        return;
    }
    
    // Pre-create index objects to avoid memory leaks in the loop
    idx0 = sollya_lib_constant_from_double(0.0);
    idx1 = sollya_lib_constant_from_double(1.0);
    idx2 = sollya_lib_constant_from_double(2.0);
    
    ComputeRecpCoeficients(degree);
    
    ComputeExp2Coefficients(degree);
    
    ComputeLog2Coefficients(degree);
    
    ComputeCosCoefficients(degree);
    
    ComputeRecSqrtCoefficients(degree);
    
    ComputeSqrtCoefficients(degree);
    
    

    // 5. Final Global Cleanup
    sollya_lib_clear_obj(idx0);
    sollya_lib_clear_obj(idx1);
    sollya_lib_clear_obj(idx2);
    sollya_lib_clear_obj(degree);
    sollya_lib_close();
}

void SollyaMinimaxSmallRange(float x_base, float width, sollya_obj_t f, sollya_obj_t degree, sollya_obj_t range_offset, float* tablec0, float* tablec1, float* tablec2, float* error, int32_t* tablec0fxp, int32_t* tablec1fxp, int32_t* tablec2fxp, int i, float c1_rescale, float c2_rescale)
{
    // Fit directly in fixed point: c1 and c2 are per unit of the fit variable (the offset in
    // [0, width]), so they need the table's fraction bits plus the rescaling to t in [0,1)
    int c1_frac = FXP_C1_FRAC + (int)c1_rescale;
    int c2_frac = FXP_C2_FRAC + (int)c2_rescale;
    char formats_str[64];
    snprintf(formats_str, sizeof(formats_str), "[|%d, %d, %d|]", FXP_C0_FRAC, c1_frac, c2_frac);
    sollya_obj_t formats = sollya_lib_parse_string(formats_str);
    sollya_obj_t fixed_mode = sollya_lib_parse_string("fixed");
    sollya_obj_t absolute_mode = sollya_lib_parse_string("absolute");
    
    sollya_obj_t p = sollya_lib_fpminimax(f, degree, formats, range_offset, fixed_mode, absolute_mode, NULL);
    
    // Extract coefficients
    double c0, c1, c2;
    sollya_obj_t co0 = sollya_lib_coeff(p, idx0);
    sollya_obj_t co1 = sollya_lib_coeff(p, idx1);
    sollya_obj_t co2 = sollya_lib_coeff(p, idx2);

    sollya_lib_get_constant_as_double(&c0, co0);
    sollya_lib_get_constant_as_double(&c1, co1);
    sollya_lib_get_constant_as_double(&c2, co2);
    
    tablec0[i] = c0;
    tablec1[i] = c1;
    tablec2[i] = c2;
    
    int64_t C0_fxp = std::llround(std::ldexp(c0, FXP_C0_FRAC));
    int64_t C1_fxp = std::llround(std::ldexp(c1, c1_frac));
    int64_t C2_fxp = std::llround(std::ldexp(c2, c2_frac));
    
    // ---- Check that this entry works in approx() on the DSP48E2 ----
    // Prints what does not fit (which function, segment, value and allowed range) and stops
    auto require = [&](bool ok, const char* what, int64_t value, int64_t min, int64_t max)
    {
        if (ok)
            return;
        sollya_lib_printf("Coefficient table error: %s = %lld is outside [%lld, %lld] (function %b, segment %d)\n",
                          what, (long long)value, (long long)min, (long long)max, f, i);
        std::fflush(stdout);
        assert(false && "Coefficient does not fit the fixed-point format");
        std::abort();
    };
    auto signed_min = [](int bits) { return -((int64_t)1 << (bits - 1)); };
    auto signed_max = [](int bits) { return ((int64_t)1 << (bits - 1)) - 1; };
    auto fits = [&](int64_t v, int bits) { return signed_min(bits) <= v && v <= signed_max(bits); };
    
    // The fixed-point fit must give exact integers in the formats
    auto require_exact = [&](double c, int64_t fxp, int frac, const char* what)
    {
        if (std::ldexp((double)fxp, -frac) == c)
            return;
        sollya_lib_printf("Coefficient table error: %s = %.17g is not a multiple of 2^-%d (function %b, segment %d)\n",
                          what, c, frac, f, i);
        std::fflush(stdout);
        assert(false && "Coefficient is not exact in its fixed-point format");
        std::abort();
    };
    require_exact(c0, C0_fxp, FXP_C0_FRAC, "a0");
    require_exact(c1, C1_fxp, c1_frac, "a1");
    require_exact(c2, C2_fxp, c2_frac, "a2");
    
    // Table storage (int32_t)
    require(fits(C0_fxp, 32), "a0 (int32 table)", C0_fxp, signed_min(32), signed_max(32));
    require(fits(C1_fxp, 32), "a1 (int32 table)", C1_fxp, signed_min(32), signed_max(32));
    
    // Multiplier 1: a2 * xl, a2 on the 27-bit port
    require(fits(C2_fxp, DSP_A_BITS), "a2 (multiplier 1 operand)", C2_fxp, signed_min(DSP_A_BITS), signed_max(DSP_A_BITS));
    
    // Multiplier 2: (a1 + round(a2 * t)) * xl, the sum on the 27-bit port. It is monotonic in xl,
    // so its extremes are at the first and last xl. Same arithmetic as approx().
    const int shift1 = FXP_C2_FRAC + FXP_XL_BITS - FXP_C1_FRAC;
    const int64_t xl_max = ((int64_t)1 << FXP_XL_BITS) - 1;
    int64_t inner_first = C1_fxp;
    int64_t inner_last = C1_fxp + ((C2_fxp * xl_max + ((int64_t)1 << (shift1 - 1))) >> shift1);
    require(fits(inner_first, DSP_A_BITS), "a1 + a2 * t at t = 0 (multiplier 2 operand)", inner_first, signed_min(DSP_A_BITS), signed_max(DSP_A_BITS));
    require(fits(inner_last, DSP_A_BITS), "a1 + a2 * t at t = max (multiplier 2 operand)", inner_last, signed_min(DSP_A_BITS), signed_max(DSP_A_BITS));
    
    // Accumulator: a0 aligned to the product, plus the largest possible product
    int64_t c0_aligned = C0_fxp * ((int64_t)1 << (FXP_C1_FRAC + FXP_XL_BITS - FXP_C0_FRAC));
    int64_t largest_product = std::max(std::llabs(inner_first), std::llabs(inner_last)) * xl_max;
    int64_t largest_sum = std::llabs(c0_aligned) + largest_product;
    require(largest_sum <= signed_max(DSP_ACC_BITS), "|a0| + |(a1 + a2 * t) * t| (accumulator)", largest_sum, signed_min(DSP_ACC_BITS), signed_max(DSP_ACC_BITS));
    
    tablec0fxp[i] = (int32_t)C0_fxp;
    tablec1fxp[i] = (int32_t)C1_fxp;
    tablec2fxp[i] = (int32_t)C2_fxp;
    
    // Max error: the polynomial with these exact coefficients against f over the segment,
    // plus the rounding error of approx()'s fixed-point evaluation
    char range_str[128];
    snprintf(range_str, sizeof(range_str), "[0; %1.20e]", width);
    sollya_obj_t local_range = sollya_lib_parse_string(range_str);
    
    char quadratic_func_str[512];
    snprintf(quadratic_func_str, sizeof(quadratic_func_str), "(%1.30e) + x * ((%1.30e) + x * (%1.30e))", c0, c1, c2);
    sollya_obj_t quad_func = sollya_lib_parse_string(quadratic_func_str);
    sollya_obj_t err_func = sollya_lib_sub(quad_func, f);
    sollya_obj_t max_err_obj = sollya_lib_infnorm(err_func, local_range, NULL);
    
    double max_err = 0;
    sollya_obj_t upper_bound_obj = sollya_lib_sup(max_err_obj);
    sollya_lib_get_constant_as_double(&max_err, upper_bound_obj);

    error[i] = (float)(max_err + FXP_EVAL_ERROR);
    
    sollya_lib_clear_obj(fixed_mode);
    sollya_lib_clear_obj(absolute_mode);
    sollya_lib_clear_obj(local_range);
    sollya_lib_clear_obj(quad_func);
    sollya_lib_clear_obj(err_func);
    sollya_lib_clear_obj(max_err_obj);
    sollya_lib_clear_obj(upper_bound_obj);
    sollya_lib_clear_obj(p);
    sollya_lib_clear_obj(co0);
    sollya_lib_clear_obj(co1);
    sollya_lib_clear_obj(co2);
    sollya_lib_clear_obj(formats);
}

void ComputeRecpCoeficients(sollya_obj_t degree)
{
//    int m = 6;
//    int num_ranges = 64;
    double width = 1.0 / 64.0;
    for (int i = 0; i < 64; ++i)
    {
        //sollya_obj_t formats = sollya_lib_parse_string("[|single, single, single|]");
        sollya_obj_t range_offset = sollya_lib_parse_string("[0; 1/64]");
        //sollya_obj_t degree = sollya_lib_constant_from_double(2.0);
        
        double x_base = 1.0 + i * width;
        
        char buf[256];
        snprintf(buf, sizeof(buf), "1/(%1.20f + x)", x_base);
        sollya_obj_t fshifted = sollya_lib_parse_string(buf);
        
        SollyaMinimaxSmallRange(x_base, width, fshifted, degree, range_offset, recp_coefficient_a0, recp_coefficient_a1, recp_coefficient_a2, recp_max_error_a, recp_coefficient_a0fxp, recp_coefficient_a1fxp, recp_coefficient_a2fxp, i, -6, -12);
        //sollya_obj_t p = sollya_lib_fpminimax(g, degree, formats, range_offset, NULL);
        sollya_lib_clear_obj(range_offset);
        sollya_lib_clear_obj(fshifted);
    }
    
}

void ComputeExp2Coefficients(sollya_obj_t degree)
{
double width = 1.0 / 64.0;
    for (int i = 0; i < 64; ++i)
    {
        //sollya_obj_t formats = sollya_lib_parse_string("[|single, single, single|]");
        sollya_obj_t range_offset = sollya_lib_parse_string("[0; 1/64]");
        
        double x_base = i * width;
        
        char buf[256];
        snprintf(buf, sizeof(buf), "2^(%1.20f + x)", x_base);
        sollya_obj_t fshifted = sollya_lib_parse_string(buf);
        
        SollyaMinimaxSmallRange(x_base, width, fshifted, degree, range_offset, exp2_coefficient_a0, exp2_coefficient_a1, exp2_coefficient_a2, exp2_max_error_a, exp2_coefficient_a0fxp, exp2_coefficient_a1fxp, exp2_coefficient_a2fxp, i, -6, -12);
        //sollya_obj_t p = sollya_lib_fpminimax(g, degree, formats, range_offset, NULL);
        sollya_lib_clear_obj(range_offset);
        sollya_lib_clear_obj(fshifted);
    }
}

void ComputeLog2Coefficients(sollya_obj_t degree)
{
double width = 1.0 / 64.0;
    for (int i = 0; i < 64; ++i)
    {
        //sollya_obj_t formats = sollya_lib_parse_string("[|single, single, single|]");
        sollya_obj_t range_offset = sollya_lib_parse_string("[0; 1/64]");
        //sollya_obj_t degree = sollya_lib_constant_from_double(2.0);
        
        double x_base = 1.0 + i * width;
        
        char buf[256];
        snprintf(buf, sizeof(buf), "log2(%1.20f + x)", x_base);
        sollya_obj_t fshifted = sollya_lib_parse_string(buf);
        
        SollyaMinimaxSmallRange(x_base, width, fshifted, degree, range_offset, log2_coefficient_a0, log2_coefficient_a1, log2_coefficient_a2, log2_max_error_a, log2_coefficient_a0fxp, log2_coefficient_a1fxp, log2_coefficient_a2fxp, i, -6, -12);
        //sollya_obj_t p = sollya_lib_fpminimax(g, degree, formats, range_offset, NULL);
        sollya_lib_clear_obj(range_offset);
        sollya_lib_clear_obj(fshifted);
    }
}

void ComputeCosCoefficients(sollya_obj_t degree)
{
// Range [0,pi/2)
    //double width = (M_PI/2.0) / 64.0;
    double width = 1.0 / 32.0;
    //double scale = std::pow(2,24);
    for (int i = 0; i < 64; ++i)
    {
        //sollya_obj_t formats = sollya_lib_parse_string("[|single, single, single|]");
        sollya_obj_t range_offset = sollya_lib_parse_string("[0; 1.0/32.0]");
        //sollya_obj_t degree = sollya_lib_constant_from_double(2.0);
        
        double x_base = i * width;
        
        char buf[256];
        snprintf(buf, sizeof(buf), "cos((%1.20f + x) * pi)", x_base);
        sollya_obj_t fshifted = sollya_lib_parse_string(buf);
        
        SollyaMinimaxSmallRange(x_base, width, fshifted, degree, range_offset, cos_coefficient_a0, cos_coefficient_a1, cos_coefficient_a2, cos_max_error_a, cos_coefficient_a0fxp, cos_coefficient_a1fxp, cos_coefficient_a2fxp, i, -5, -10);
        
        sollya_lib_clear_obj(range_offset);
        sollya_lib_clear_obj(fshifted);
    }
}

void ComputeRecSqrtCoefficients(sollya_obj_t degree)
{
    // Range [1,2)
    double width = 1.0 / 64.0;
    for (int i = 0; i < 64; ++i)
    {
        //sollya_obj_t formats = sollya_lib_parse_string("[|single, single, single|]");
        sollya_obj_t range_offset = sollya_lib_parse_string("[0; 1/64]");
        //sollya_obj_t degree = sollya_lib_constant_from_double(2.0);
        
        double x_base = 1.0 + i * width;
        
        char buf[256];
        snprintf(buf, sizeof(buf), "1/sqrt(%1.20f + x)", x_base);
        sollya_obj_t fshifted = sollya_lib_parse_string(buf);
        
        SollyaMinimaxSmallRange(x_base, width, fshifted, degree, range_offset, recsqrt1_coefficient_a0, recsqrt1_coefficient_a1, recsqrt1_coefficient_a2, recsqrt1_max_error_a, recsqrt1_coefficient_a0fxp, recsqrt1_coefficient_a1fxp, recsqrt1_coefficient_a2fxp, i, -6, -12);
        //sollya_obj_t p = sollya_lib_fpminimax(g, degree, formats, range_offset, NULL);
        sollya_lib_clear_obj(range_offset);
        sollya_lib_clear_obj(fshifted);
    }
    
    // Range [2,4)
    for (int i = 0; i < 64; ++i)
    {
        //sollya_obj_t formats = sollya_lib_parse_string("[|single, single, single|]");
        sollya_obj_t range_offset = sollya_lib_parse_string("[0; 2/64]");
        
        double x_base = 1.0 + i * width;
        x_base *= 2.0f;
        
        char buf[256];
        snprintf(buf, sizeof(buf), "1/sqrt(%1.20f + x)", x_base);
        sollya_obj_t fshifted = sollya_lib_parse_string(buf);
        
        SollyaMinimaxSmallRange(x_base, 2.0 * width, fshifted, degree, range_offset, recsqrt2_coefficient_a0, recsqrt2_coefficient_a1, recsqrt2_coefficient_a2, recsqrt2_max_error_a, recsqrt2_coefficient_a0fxp, recsqrt2_coefficient_a1fxp, recsqrt2_coefficient_a2fxp, i, -5, -10);
        //sollya_obj_t p = sollya_lib_fpminimax(g, degree, formats, range_offset, NULL);
        sollya_lib_clear_obj(range_offset);
        sollya_lib_clear_obj(fshifted);
    }
}

// sqrt(x) / 2 on [1,2) (even input exponent) and [2,4) (odd input exponent).
// Halving keeps every result in [0.5, 1), like recp, so the SFU packs both the same way.
void ComputeSqrtCoefficients(sollya_obj_t degree)
{
    // Fixed-point coefficients, as a polynomial in the mantissa offset dx in [0, 1/64)
    // from the segment base. For [2,4) the input is 2 * mantissa, so the function is
    // written in terms of the same dx and both tables use the same rescaling.
    double width = 1.0 / 64.0;
    for (int i = 0; i < 64; ++i)
    {
        sollya_obj_t range_offset = sollya_lib_parse_string("[0; 1/64]");
        double x_base = 1.0 + i * width;
        
        char buf[256];
        snprintf(buf, sizeof(buf), "sqrt(%1.20f + x)/2", x_base);
        sollya_obj_t fshifted = sollya_lib_parse_string(buf);
        SollyaMinimaxSmallRange(x_base, width, fshifted, degree, range_offset, sqrt1_coefficient_a0, sqrt1_coefficient_a1, sqrt1_coefficient_a2, sqrt1_max_error_a, sqrt1_coefficient_a0fxp, sqrt1_coefficient_a1fxp, sqrt1_coefficient_a2fxp, i, -6, -12);
        sollya_lib_clear_obj(fshifted);
        
        snprintf(buf, sizeof(buf), "sqrt(2*(%1.20f + x))/2", x_base);
        fshifted = sollya_lib_parse_string(buf);
        SollyaMinimaxSmallRange(x_base, width, fshifted, degree, range_offset, sqrt2_coefficient_a0, sqrt2_coefficient_a1, sqrt2_coefficient_a2, sqrt2_max_error_a, sqrt2_coefficient_a0fxp, sqrt2_coefficient_a1fxp, sqrt2_coefficient_a2fxp, i, -6, -12);
        sollya_lib_clear_obj(fshifted);
        
        sollya_lib_clear_obj(range_offset);
    }
}


}
