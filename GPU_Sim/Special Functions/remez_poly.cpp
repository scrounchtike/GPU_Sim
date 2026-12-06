
#include "remez_poly.hpp"

#include <cinttypes>
#include <iostream>
#include <cassert>

#include "sollya.h"

namespace SFU
{

float recp_coefficient_c0[64];
float recp_coefficient_c1[64];
float recp_coefficient_c2[64];
float recp_max_error[64];
float recp_coefficient_a0[64];
float recp_coefficient_a1[64];
float recp_coefficient_a2[64];
float recp_max_error_a[64];
int32_t recp_coefficient_a0fxp[64];
int32_t recp_coefficient_a1fxp[64];
int32_t recp_coefficient_a2fxp[64];

float exp2_coefficient_c0[64];
float exp2_coefficient_c1[64];
float exp2_coefficient_c2[64];
float exp2_max_error[64];
float exp2_coefficient_a0[64];
float exp2_coefficient_a1[64];
float exp2_coefficient_a2[64];
float exp2_max_error_a[64];
int32_t exp2_coefficient_a0fxp[64];
int32_t exp2_coefficient_a1fxp[64];
int32_t exp2_coefficient_a2fxp[64];

float log2_coefficient_c0[64];
float log2_coefficient_c1[64];
float log2_coefficient_c2[64];
float log2_max_error[64];
float log2_coefficient_a0[64];
float log2_coefficient_a1[64];
float log2_coefficient_a2[64];
float log2_max_error_a[64];
int32_t log2_coefficient_a0fxp[64];
int32_t log2_coefficient_a1fxp[64];
int32_t log2_coefficient_a2fxp[64];

float cos_coefficient_c0[64];
float cos_coefficient_c1[64];
float cos_coefficient_c2[64];
float cos_max_error[64];
float cos_coefficient_a0[64];
float cos_coefficient_a1[64];
float cos_coefficient_a2[64];
float cos_max_error_a[64];
int32_t cos_coefficient_a0fxp[64];
int32_t cos_coefficient_a1fxp[64];
int32_t cos_coefficient_a2fxp[64];

float recsqrt1_coefficient_c0[64]; // Range [1,2)
float recsqrt1_coefficient_c1[64];
float recsqrt1_coefficient_c2[64];
float recsqrt1_max_error[64];
float recsqrt1_coefficient_a0[64];
float recsqrt1_coefficient_a1[64];
float recsqrt1_coefficient_a2[64];
float recsqrt1_max_error_a[64];
int32_t recsqrt1_coefficient_a0fxp[64];
int32_t recsqrt1_coefficient_a1fxp[64];
int32_t recsqrt1_coefficient_a2fxp[64];

float recsqrt2_coefficient_c0[64]; // Range [2,4)
float recsqrt2_coefficient_c1[64];
float recsqrt2_coefficient_c2[64];
float recsqrt2_max_error[64];
float recsqrt2_coefficient_a0[64];
float recsqrt2_coefficient_a1[64];
float recsqrt2_coefficient_a2[64];
float recsqrt2_max_error_a[64];
int32_t recsqrt2_coefficient_a0fxp[64];
int32_t recsqrt2_coefficient_a1fxp[64];
int32_t recsqrt2_coefficient_a2fxp[64];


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
    
    // Define function 1/x
    sollya_obj_t frecp = sollya_lib_parse_string("1/x");
    ComputeRecpCoeficients(frecp, degree);
    sollya_lib_clear_obj(frecp);
    
    sollya_obj_t fexp2 = sollya_lib_parse_string("2^x");
    ComputeExp2Coefficients(fexp2, degree);
    sollya_lib_clear_obj(fexp2);
    
    sollya_obj_t flog2 = sollya_lib_parse_string("log2(x)");
    ComputeLog2Coefficients(flog2, degree);
    sollya_lib_clear_obj(flog2);
    
    sollya_obj_t fcos = sollya_lib_parse_string("cos(x)");
    ComputeCosCoefficients(fcos, degree);
    sollya_lib_clear_obj(fcos);
    
    sollya_obj_t frecsqrt = sollya_lib_parse_string("1/sqrt(x)");
    ComputeRecSqrtCoefficients(frecsqrt, degree);
    sollya_lib_clear_obj(frecsqrt);
    
    

    // 5. Final Global Cleanup
    sollya_lib_clear_obj(idx0);
    sollya_lib_clear_obj(idx1);
    sollya_lib_clear_obj(idx2);
    sollya_lib_clear_obj(degree);
    sollya_lib_close();
}

void SollyaMinimaxSmallRange(float x_base, float width, sollya_obj_t f, sollya_obj_t degree, sollya_obj_t range_offset, float* tablec0, float* tablec1, float* tablec2, float* error, int32_t* tablec0fxp, int32_t* tablec1fxp, int32_t* tablec2fxp, int i, float c1_rescale, float c2_rescale)
{
    sollya_obj_t formats = sollya_lib_parse_string("[|single, single, single|]");
    //sollya_obj_t range_offset = sollya_lib_parse_string("[0; 1/64]");
    //sollya_obj_t degree = sollya_lib_constant_from_double(2.0);
    
    //double x_base = 1.0 + i * width;
    
    //sollya_obj_t weight = sollya_lib_constant_from_double(1.0);
    sollya_obj_t absolute_mode = sollya_lib_parse_string("absolute");
    
    //char buf[256];
    //snprintf(buf, sizeof(buf), "1/(%1.20f + x)", x_base);
    //sollya_obj_t g = sollya_lib_parse_string(buf);
    sollya_obj_t p = sollya_lib_fpminimax(f, degree, formats, range_offset, absolute_mode, NULL);
    
    // Extract coefficients
    double c0, c1, c2;
    sollya_obj_t co0 = sollya_lib_coeff(p, idx0);
    sollya_obj_t co1 = sollya_lib_coeff(p, idx1);
    sollya_obj_t co2 = sollya_lib_coeff(p, idx2);

    sollya_lib_get_constant_as_double(&c0, co0);
    sollya_lib_get_constant_as_double(&c1, co1);
    sollya_lib_get_constant_as_double(&c2, co2);
    
    assert(-2.0f <= c0 && c0 <= 2.0f);
    assert(-4.0f <= c1 && c1 <= 4.0f);
    assert(-10.0f <= c2 && c2 <= 10.0f);
    tablec0[i] = c0;
    tablec1[i] = c1;
    tablec2[i] = c2;
    
    auto to_fixed = [](float val, int fractional_bits)->int32_t
    {
        return (int32_t)std::round(val * (float)(1 << fractional_bits));
    };
    float rescaled_c1 = c1 * std::pow(2.0, c1_rescale);
    float rescaled_c2 = c2 * std::pow(2.0, c2_rescale);

    int32_t C0_fxp = to_fixed(c0, 24);
    int32_t C1_fxp = to_fixed(rescaled_c1, 24);
    int32_t C2_fxp = to_fixed(rescaled_c2, 24);
    tablec0fxp[i] = C0_fxp;
    tablec1fxp[i] = C1_fxp;
    tablec2fxp[i] = C2_fxp;
    
    // Compute max error with calculated coefficients
    
    // Create the shifted target function: f_shifted = 1/(x_base + x)
    //char shifted_f_str[256];
    //snprintf(shifted_f_str, sizeof(shifted_f_str), "1/(%1.20e + x)", x_base);
    //sollya_obj_t f_shifted = sollya_lib_parse_string(shifted_f_str);

    // Define the local range [0; width] correctly
    char range_str[128];
    snprintf(range_str, sizeof(range_str), "[0; %1.20e]", width);
    sollya_obj_t local_range = sollya_lib_parse_string(range_str);
    
    char quadratic_func_str[512];
    snprintf(quadratic_func_str, sizeof(quadratic_func_str),
        "single(single(%1.20e) + x * single(single(%1.20e) + x * single(%1.20e)))",
        c0, c1, c2);
    sollya_obj_t quad_func = sollya_lib_parse_string(quadratic_func_str);

    
    // 5. Compute error: |p(dx) - f(x_base + dx)|
//    sollya_obj_t err_func = sollya_lib_sub(quad_func, f_shifted);
    sollya_obj_t err_func = sollya_lib_sub(quad_func, f);

    // 6. Calculate infnorm over the local range
    // Third argument NULL uses the default tool precision
    sollya_obj_t max_err_obj = sollya_lib_infnorm(err_func, local_range, NULL);
    
    double max_err = 0;
    sollya_obj_t upper_bound_obj = sollya_lib_sup(max_err_obj);
    sollya_lib_get_constant_as_double(&max_err, upper_bound_obj);

    error[i] = (float)max_err;
    error[i] = std::max(1e-7f, error[i]);
    
    //sollya_lib_clear_obj(f_shifted);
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

void SollyaRemez(sollya_obj_t f, sollya_obj_t degree, sollya_obj_t range, float* tablec0, float* tablec1, float* tablec2, float* error, int i)
{
    sollya_obj_t p = sollya_lib_remez(f, degree, range, NULL);

    if (!sollya_lib_obj_is_error(p))
    {
        double c0, c1, c2;
        
        // Extract coefficients
        sollya_obj_t co0 = sollya_lib_coeff(p, idx0);
        sollya_obj_t co1 = sollya_lib_coeff(p, idx1);
        sollya_obj_t co2 = sollya_lib_coeff(p, idx2);

        sollya_lib_get_constant_as_double(&c0, co0);
        sollya_lib_get_constant_as_double(&c1, co1);
        sollya_lib_get_constant_as_double(&c2, co2);

        // Store results
        tablec0[i] = (float)c0;
        tablec1[i] = (float)c1;
        tablec2[i] = (float)c2;

        // Cleanup coefficient objects
        sollya_lib_clear_obj(co0);
        sollya_lib_clear_obj(co1);
        sollya_lib_clear_obj(co2);
        
        // Compute max error with calculated coefficients
        char quadratic_func_str[512];
        snprintf(quadratic_func_str, sizeof(quadratic_func_str),
            "single(single(single(%1.20e) + single(single(%1.20e) * x)) + single(single(%1.20e) * single(x * x)))",
            c0, c1, c2);
        sollya_obj_t quad_func = sollya_lib_parse_string(quadratic_func_str);
        sollya_obj_t err_func = sollya_lib_sub(quad_func, f);

        
        sollya_obj_t max_err_obj = sollya_lib_infnorm(err_func, range, NULL);
        
        double max_err = 0;
        sollya_obj_t upper_bound_obj = sollya_lib_sup(max_err_obj);
        sollya_lib_get_constant_as_double(&max_err, upper_bound_obj);
        
        error[i] = (float)max_err;
        error[i] = std::max(1e-7f, error[i]); // For single precision, any error below 1e-7 is kinda outside FP32 precision so we clamp it to 1e-7
        
        sollya_lib_clear_obj(quad_func);
        sollya_lib_clear_obj(err_func);
        sollya_lib_clear_obj(max_err_obj);
        sollya_lib_clear_obj(upper_bound_obj);
    }
    else
    {
        std::printf("Range %d: Remez Error\n", i);
    }
    
    sollya_lib_clear_obj(p);
}

void ComputeRecpCoeficients(sollya_obj_t f, sollya_obj_t degree)
{
    for (int i = 0; i < 64; ++i)
    {
        double low = (double)i / 64.0;
        double high = (double)(i + 1) / 64.0;
        low += 1.0;
        high += 1.0;
        // Range is [1;2]
        
        char range_str[200];
        snprintf(range_str, 200, "[%1.20e; %1.20e]", low, high);
        sollya_obj_t range = sollya_lib_parse_string(range_str);
        if (sollya_lib_obj_is_error(range))
        {
            std::cerr << "Range error at i=" << i << " string: " << range_str << std::endl;
            continue;
        }

        SollyaRemez(f, degree, range, recp_coefficient_c0, recp_coefficient_c1, recp_coefficient_c2, recp_max_error, i);

        // 4. Cleanup iteration objects
        
        sollya_lib_clear_obj(range);
    }
    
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

void ComputeExp2Coefficients(sollya_obj_t f, sollya_obj_t degree)
{
    for (int i = 0; i < 64; ++i)
    {
        double low = (double)i / 64.0;
        double high = (double)(i + 1) / 64.0;
        //low += 1.0;
        //high += 1.0;
        // Range is [0;1)
        
        char range_str[200];
        snprintf(range_str, 200, "[%1.20e; %1.20e]", low, high);
        sollya_obj_t range = sollya_lib_parse_string(range_str);
        if (sollya_lib_obj_is_error(range))
        {
            std::cerr << "Range error at i=" << i << " string: " << range_str << std::endl;
            continue;
        }

        SollyaRemez(f, degree, range, exp2_coefficient_c0, exp2_coefficient_c1, exp2_coefficient_c2, exp2_max_error, i);
        
        sollya_lib_clear_obj(range);
    }
    
    double width = 1.0 / 64.0;
    for (int i = 0; i < 64; ++i)
    {
        //sollya_obj_t formats = sollya_lib_parse_string("[|single, single, single|]");
        sollya_obj_t range_offset = sollya_lib_parse_string("[0; 1/64]");
        //sollya_obj_t degree = sollya_lib_constant_from_double(2.0);
        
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

void ComputeLog2Coefficients(sollya_obj_t f, sollya_obj_t degree)
{
    for (int i = 0; i < 64; ++i)
    {
        double low = 1.0 + (double)i / 64.0;
        double high = 1.0 + (double)(i + 1) / 64.0;
        // Range is [1;2)
        
        char range_str[200];
        snprintf(range_str, 200, "[%1.20e; %1.20e]", low, high);
        sollya_obj_t range = sollya_lib_parse_string(range_str);
        if (sollya_lib_obj_is_error(range))
        {
            std::cerr << "Range error at i=" << i << " string: " << range_str << std::endl;
            continue;
        }

        SollyaRemez(f, degree, range, log2_coefficient_c0, log2_coefficient_c1, log2_coefficient_c2, log2_max_error, i);
        
        sollya_lib_clear_obj(range);
    }
    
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

void ComputeCosCoefficients(sollya_obj_t f, sollya_obj_t degree)
{
    for (int i = 0; i < 64; ++i)
    {
        // Normalize range to [0, pi/2]  // [0, 1.570796]
        double low = (double)i / 64.0 * (M_PI / 2.0);
        double high = (double)(i + 1) / 64.0 * (M_PI / 2.0);
        //std::cout << "low = " << low << " high = " << high << std::endl;
        
        char range_str[200];
        snprintf(range_str, 200, "[%1.20e; %1.20e]", low, high);
        sollya_obj_t range = sollya_lib_parse_string(range_str);
        if (sollya_lib_obj_is_error(range))
        {
            std::cerr << "Range error at i=" << i << " string: " << range_str << std::endl;
            continue;
        }
        
        SollyaRemez(f, degree, range, cos_coefficient_c0, cos_coefficient_c1, cos_coefficient_c2, cos_max_error, i);
        
        sollya_lib_clear_obj(range);
    }
    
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
        
        /*
        
//        SollyaMinimaxSmallRange(x_base, width, fshifted, degree, range_offset, cos_coefficient_a0, cos_coefficient_a1, cos_coefficient_a2, cos_max_error_a, cos_coefficient_a0fxp, cos_coefficient_a1fxp, cos_coefficient_a2fxp, i, -6, -12);
//        //sollya_obj_t p = sollya_lib_fpminimax(g, degree, formats, range_offset, NULL);
        
        sollya_obj_t formats = sollya_lib_parse_string("[|single, single, single|]");
        
        sollya_obj_t absolute_mode = sollya_lib_parse_string("absolute");
        
        sollya_obj_t p = sollya_lib_fpminimax(fshifted, degree, formats, range_offset, absolute_mode, NULL);
        
        // Extract coefficients
        double c0, c1, c2;
        sollya_obj_t co0 = sollya_lib_coeff(p, idx0);
        sollya_obj_t co1 = sollya_lib_coeff(p, idx1);
        sollya_obj_t co2 = sollya_lib_coeff(p, idx2);

        sollya_lib_get_constant_as_double(&c0, co0);
        sollya_lib_get_constant_as_double(&c1, co1);
        sollya_lib_get_constant_as_double(&c2, co2);
        
        assert(-1.0f <= c0 && c0 <= 1.0f);
        assert(-2.0f <= c1 && c1 <= 2.0f);
        assert(-1.0f <= c2 && c2 <= 1.0f);
        cos_coefficient_a0[i] = c0;
        cos_coefficient_a1[i] = c1;
        cos_coefficient_a2[i] = c2;
        
        auto to_fixed = [](float val, int fractional_bits)->int32_t
        {
            return (int32_t)std::round(val * (float)(1 << fractional_bits));
        };
        //float rescaled_c0 = c0;
        float rescaled_c1 = c1 * width;
        float rescaled_c2 = c2 * (width*width);
        //c0_fxp = round(c0 * scale, 0, RN);
        //c1_fxp = round((c1_raw * width) * scale, 0, RN);
        //c2_fxp = round((c2_raw * width^2) * scale, 0, RN);
        
        int32_t C0_fxp = to_fixed(c0, 24);
        int32_t C1_fxp = to_fixed(rescaled_c1, 24);
        int32_t C2_fxp = to_fixed(rescaled_c2, 24);
        cos_coefficient_a0fxp[i] = C0_fxp;
        cos_coefficient_a1fxp[i] = C1_fxp;
        cos_coefficient_a2fxp[i] = C2_fxp;
        
        // Compute max error with calculated coefficients
        
        // Create the shifted target function: f_shifted = 1/(x_base + x)
        //char shifted_f_str[256];
        //snprintf(shifted_f_str, sizeof(shifted_f_str), "1/(%1.20e + x)", x_base);
        //sollya_obj_t f_shifted = sollya_lib_parse_string(shifted_f_str);

        // Define the local range [0; width] correctly
        char range_str[128];
        snprintf(range_str, sizeof(range_str), "[0; %1.20e]", width);
        sollya_obj_t local_range = sollya_lib_parse_string(range_str);
        
        char quadratic_func_str[512];
        snprintf(quadratic_func_str, sizeof(quadratic_func_str),
            "single(single(%1.20e) + x * single(single(%1.20e) + x * single(%1.20e)))",
            c0, c1, c2);
        sollya_obj_t quad_func = sollya_lib_parse_string(quadratic_func_str);

        
        // 5. Compute error: |p(dx) - f(x_base + dx)|
    //    sollya_obj_t err_func = sollya_lib_sub(quad_func, f_shifted);
        sollya_obj_t err_func = sollya_lib_sub(quad_func, fshifted);

        // 6. Calculate infnorm over the local range
        // Third argument NULL uses the default tool precision
        sollya_obj_t max_err_obj = sollya_lib_infnorm(err_func, local_range, NULL);
        
        double max_err = 0;
        sollya_obj_t upper_bound_obj = sollya_lib_sup(max_err_obj);
        sollya_lib_get_constant_as_double(&max_err, upper_bound_obj);

        cos_max_error_a[i] = (float)max_err;
        cos_max_error_a[i] = std::max(1e-7f, recp_max_error_a[i]);
        
    //        std::cout << "Range [" << x_base << "; " << (x_base + width) << "]: "
    //                    << " Max Error: " << max_err << std::endl;
        
        //sollya_lib_clear_obj(f_shifted);
        sollya_lib_clear_obj(absolute_mode);
        sollya_lib_clear_obj(local_range);
        sollya_lib_clear_obj(quad_func);
        sollya_lib_clear_obj(err_func);
        sollya_lib_clear_obj(max_err_obj);
        sollya_lib_clear_obj(upper_bound_obj);
        
        
        //sollya_lib_clear_obj(g);
        sollya_lib_clear_obj(p);
        sollya_lib_clear_obj(co0);
        sollya_lib_clear_obj(co1);
        sollya_lib_clear_obj(co2);
        
        sollya_lib_clear_obj(formats);
        */
        
        sollya_lib_clear_obj(range_offset);
        sollya_lib_clear_obj(fshifted);
    }
}

void ComputeRecSqrtCoefficients(sollya_obj_t f, sollya_obj_t degree)
{
    // Range [1,2)
    for (int i = 0; i < 64; ++i)
    {
        double low = 1.0 + (double)i / 64.0;
        double high = 1.0 + (double)(i + 1) / 64.0;
        // Range is [1;2)
        
        char range_str[200];
        snprintf(range_str, 200, "[%1.20e; %1.20e]", low, high);
        sollya_obj_t range = sollya_lib_parse_string(range_str);
        if (sollya_lib_obj_is_error(range))
        {
            std::cerr << "Range error at i=" << i << " string: " << range_str << std::endl;
            continue;
        }

        SollyaRemez(f, degree, range, recsqrt1_coefficient_c0, recsqrt1_coefficient_c1, recsqrt1_coefficient_c2, recsqrt1_max_error, i);
        
        sollya_lib_clear_obj(range);
    }
    
    // Range [2,4)
    for (int i = 0; i < 64; ++i)
    {
        double low = 1.0 + (double)i / 64.0;
        double high = 1.0 + (double)(i + 1) / 64.0;
        low *= 2.0f;
        high *= 2.0f;
        // Range is [2;4)
        
        char range_str[200];
        snprintf(range_str, 200, "[%1.20e; %1.20e]", low, high);
        sollya_obj_t range = sollya_lib_parse_string(range_str);
        if (sollya_lib_obj_is_error(range))
        {
            std::cerr << "Range error at i=" << i << " string: " << range_str << std::endl;
            continue;
        }

        SollyaRemez(f, degree, range, recsqrt2_coefficient_c0, recsqrt2_coefficient_c1, recsqrt2_coefficient_c2, recsqrt2_max_error, i);
        
        sollya_lib_clear_obj(range);
    }
    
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
        
        SollyaMinimaxSmallRange(x_base, width, fshifted, degree, range_offset, recsqrt2_coefficient_a0, recsqrt2_coefficient_a1, recsqrt2_coefficient_a2, recsqrt2_max_error_a, recsqrt2_coefficient_a0fxp, recsqrt2_coefficient_a1fxp, recsqrt2_coefficient_a2fxp, i, -5, -10);
        //sollya_obj_t p = sollya_lib_fpminimax(g, degree, formats, range_offset, NULL);
        sollya_lib_clear_obj(range_offset);
        sollya_lib_clear_obj(fshifted);
    }
}


}
