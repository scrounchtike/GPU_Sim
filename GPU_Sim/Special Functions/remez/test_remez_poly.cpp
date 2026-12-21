#include "test_remez_poly.hpp"

#include <cmath>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <random>

// Tests each fixed-point coefficient table on the small range it was fitted on (no range
// reduction). Each test draws random x in that range, takes the LUT index (top 6 bits) and the
// offset xl (next 17 bits) from x, evaluates approx() and checks that the error against cmath
// is within the table entry's max error: Sollya's bound for the polynomial plus approx()'s
// own rounding error (FXP_EVAL_ERROR).

namespace SFU
{

static std::mt19937 rng(1);
static int failures = 0;

// Quadratic evaluation in fixed point, as in the SFU: result with 24 fraction bits
static int32_t approx(int32_t xl, int32_t c0x, int32_t c1x, int32_t c2x)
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

// Random float in [low, high)
static float RandomIn(float low, float high)
{
    return low + (high - low) * std::uniform_real_distribution<float>(0.0f, 1.0f)(rng);
}

// Mantissa field of x (the fraction bits of x in [1,2), or of x / 2 in [2,4))
static uint32_t Mantissa(float x)
{
    uint32_t bits;
    std::memcpy(&bits, &x, sizeof(float));
    return bits & 0x7FFFFF;
}

// Compares one approx() result with the cmath value, within the entry's max error
static void Check(const char* name, float x, int32_t result_fxp, double expected, float max_error)
{
    double result = result_fxp / 16777216.0; // 24 fraction bits
    double error = std::fabs(result - expected);
    if (error <= max_error)
        return;
    if (failures++ < 3)
        std::cout << std::setprecision(9) << "    failed: " << name << "(" << x << ") = " << expected
                  << ", got " << result << " (error " << error << " > max " << max_error << ")" << std::endl;
}

// Prints the PASS/FAIL line for the test that just ran
static bool Report(const char* name)
{
    bool passed = failures == 0;
    if (passed)
        std::cout << "[PASS] LUT " << name << std::endl;
    else
        std::cout << "[FAIL] LUT " << name << " (" << failures << " failures)" << std::endl;
    failures = 0;
    return passed;
}

static bool TestRecp()
{
    for (int n = 0; n < 10000; ++n)
    {
        float x = RandomIn(1.0f, 2.0f);
        uint32_t m = Mantissa(x);
        int i = m >> 17;
        int32_t xl = m & 0x1FFFF;
        int32_t result = approx(xl, recp_coefficient_a0fxp[i], recp_coefficient_a1fxp[i], recp_coefficient_a2fxp[i]);
        Check("recp", x, result, 1.0 / x, recp_max_error_a[i]);
    }
    return Report("recp [1,2)");
}

static bool TestExp2()
{
    for (int n = 0; n < 10000; ++n)
    {
        uint32_t f = rng() & 0x7FFFFF;           // x in [0,1) with 23 fraction bits
        float x = std::ldexp((float)f, -23);
        int i = f >> 17;
        int32_t xl = f & 0x1FFFF;
        int32_t result = approx(xl, exp2_coefficient_a0fxp[i], exp2_coefficient_a1fxp[i], exp2_coefficient_a2fxp[i]);
        Check("exp2", x, result, std::exp2((double)x), exp2_max_error_a[i]);
    }
    return Report("exp2 [0,1)");
}

static bool TestLog2()
{
    for (int n = 0; n < 10000; ++n)
    {
        float x = RandomIn(1.0f, 2.0f);
        uint32_t m = Mantissa(x);
        int i = m >> 17;
        int32_t xl = m & 0x1FFFF;
        int32_t result = approx(xl, log2_coefficient_a0fxp[i], log2_coefficient_a1fxp[i], log2_coefficient_a2fxp[i]);
        Check("log2", x, result, std::log2((double)x), log2_max_error_a[i]);
    }
    return Report("log2 [1,2)");
}

static bool TestCos()
{
    // The table is cos(pi * x) on [0,0.5), 64 entries of width 1/128
    for (int n = 0; n < 10000; ++n)
    {
        uint32_t f = rng() & 0x7FFFFF;           // x in [0,0.5) with 24 fraction bits
        float x = std::ldexp((float)f, -24);
        int i = f >> 17;
        int32_t xl = f & 0x1FFFF;
        int32_t result = approx(xl, cos_coefficient_a0fxp[i], cos_coefficient_a1fxp[i], cos_coefficient_a2fxp[i]);
        Check("cos(pi x)", x, result, std::cos(M_PI * x), cos_max_error_a[i]);
    }
    return Report("cos(pi x) [0,0.5)");
}

static bool TestRecSqrt()
{
    for (int n = 0; n < 10000; ++n)
    {
        float x = RandomIn(1.0f, 2.0f);
        uint32_t m = Mantissa(x);
        int i = m >> 17;
        int32_t xl = m & 0x1FFFF;
        int32_t result = approx(xl, recsqrt1_coefficient_a0fxp[i], recsqrt1_coefficient_a1fxp[i], recsqrt1_coefficient_a2fxp[i]);
        Check("recsqrt", x, result, 1.0 / std::sqrt((double)x), recsqrt1_max_error_a[i]);
    }
    for (int n = 0; n < 10000; ++n)
    {
        float x = RandomIn(2.0f, 4.0f);
        uint32_t m = Mantissa(x);
        int i = m >> 17;
        int32_t xl = m & 0x1FFFF;
        int32_t result = approx(xl, recsqrt2_coefficient_a0fxp[i], recsqrt2_coefficient_a1fxp[i], recsqrt2_coefficient_a2fxp[i]);
        Check("recsqrt", x, result, 1.0 / std::sqrt((double)x), recsqrt2_max_error_a[i]);
    }
    return Report("recsqrt [1,2) and [2,4)");
}

static bool TestSqrt()
{
    // The tables are sqrt(x) / 2
    for (int n = 0; n < 10000; ++n)
    {
        float x = RandomIn(1.0f, 2.0f);
        uint32_t m = Mantissa(x);
        int i = m >> 17;
        int32_t xl = m & 0x1FFFF;
        int32_t result = approx(xl, sqrt1_coefficient_a0fxp[i], sqrt1_coefficient_a1fxp[i], sqrt1_coefficient_a2fxp[i]);
        Check("sqrt/2", x, result, std::sqrt((double)x) / 2.0, sqrt1_max_error_a[i]);
    }
    for (int n = 0; n < 10000; ++n)
    {
        float x = RandomIn(2.0f, 4.0f);
        uint32_t m = Mantissa(x);
        int i = m >> 17;
        int32_t xl = m & 0x1FFFF;
        int32_t result = approx(xl, sqrt2_coefficient_a0fxp[i], sqrt2_coefficient_a1fxp[i], sqrt2_coefficient_a2fxp[i]);
        Check("sqrt/2", x, result, std::sqrt((double)x) / 2.0, sqrt2_max_error_a[i]);
    }
    return Report("sqrt [1,2) and [2,4)");
}

bool TestCoefficients()
{
    std::cout << "Running coefficient table tests..." << std::endl;
    int passed = 0;
    passed += TestRecp();
    passed += TestExp2();
    passed += TestLog2();
    passed += TestCos();
    passed += TestRecSqrt();
    passed += TestSqrt();
    std::cout << "Coefficient table tests: " << passed << "/6 passed" << std::endl;
    return passed == 6;
}

}
