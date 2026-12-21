#include "test_sfu_hw.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <random>

// Every test line runs one SFU operation:
//   Check            ExecuteSFU against the exact result, within MaxError (computed below)
//   CheckSmallScale  same for ExecuteSFU_SmallScale, with x in the table's range
//   CheckExact       ExecuteSFU must match the C library (SFU_SW) bit for bit (special values)
// Denormals are not supported: denormal inputs are treated as zeros of the same sign, and
// denormal results are flushed to zero.
//
// Hex float literals are used for exact edge values:
//   0x1p-149f         smallest denormal
//   0x1.fffffcp-127f  largest denormal
//   0x1p-126f         smallest normal
//   0x1.fffffep127f   largest finite value
//
using SFU_HW::ExecuteSFU;
using SFU_HW::ExecuteSFU_SmallScale;

static std::mt19937 rng(1);
static int failures = 0;

// Random normal float with any exponent and a random sign
static float RandomNormal()
{
    uint32_t bits = (rng() & 0x80000000) | (1 + rng() % 254) << 23 | (rng() & 0x7FFFFF);
    return std::bit_cast<float>(bits);
}

// Random float in [min, max). The distribution can round up to max, which is drawn again
static float RandomIn(float min, float max)
{
    float x = max;
    while (x >= max)
        x = std::uniform_real_distribution<float>(min, max)(rng);
    return x;
}

static void PrintFailure(const char* scale, SFU_OP op, float x, double expected, float result)
{
    const char* names[] = { "RECIP", "EXP2", "LOG2", "COS", "SIN", "RECSQRT", "SQRT" };
    if (failures++ < 3)
        std::cout << std::setprecision(9) << "    failed: " << scale << names[(int)op] << "(" << x << ") = "
                  << expected << ", got " << result << std::endl;
}

// Max error computed by Sollya for a table (includes approx()'s own rounding), worst segment
static double TableError(const float* max_error)
{
    return *std::max_element(max_error, max_error + 64);
}

// Largest error allowed for an operation: the table's max error from Sollya, plus the error of
// each step around it, scaled like the result. Nothing here is measured or adjusted.
static double MaxError(SFU_OP op, float x, float result, bool small_scale)
{
    // Static: only computed on the first call, the tables do not change during the tests
    static const double recip_error   = TableError(SFU::recp_max_error_a);
    static const double exp2_error    = TableError(SFU::exp2_max_error_a);
    static const double log2_error    = TableError(SFU::log2_max_error_a);
    static const double cos_error     = TableError(SFU::cos_max_error_a);
    static const double recsqrt_error = std::max(TableError(SFU::recsqrt1_max_error_a), TableError(SFU::recsqrt2_max_error_a));
    static const double sqrt_error    = std::max(TableError(SFU::sqrt1_max_error_a), TableError(SFU::sqrt2_max_error_a));

    int e = std::ilogb(x);
    int half_e = e >> 1; // floor(e / 2)

    // Packing: the fixed-point result has 24 fraction bits. Below 1 it fits a float exactly,
    // from 1 up it is rounded to 24 significant bits (half an ulp)
    double packing = result == 0.0f || std::isinf(result) ? 0.0 : std::ldexp(1.0, std::ilogb(result) - 24);

    switch (op)
    {
        // The range reduction of these three is exact (x's own mantissa and exponent bits),
        // and the table's result is below 1
        case SFU_OP::RECIP:
            return std::ldexp(recip_error, -e);
        case SFU_OP::RECSQRT:
            return std::ldexp(recsqrt_error, -half_e);
        case SFU_OP::SQRT: // The tables are sqrt / 2
            return std::ldexp(sqrt_error, half_e + 1);

        // Exact range reduction too, but adding the exponent can give a result above 1
        case SFU_OP::LOG2:
            return log2_error + (std::fabs(result) >= 1.0f ? packing : 0.0);

        // Range reduction: x is rounded to 23 fraction bits. The slope of 2^x is at most 2 ln(2) on [0,1)
        case SFU_OP::EXP2:
        {
            double reduction = 0x1p-24 * 2.0 * M_LN2;
            return (exp2_error + reduction) * std::exp2(std::floor((double)x)) + packing;
        }

        // Range reduction: the position is rounded to 24 fraction bits, and Payne-Hanek ignores the
        // bits of 1/pi below 2^-50 (times a 24-bit significand). The slope of cos(pi * p) is at most pi
        case SFU_OP::COS:
        case SFU_OP::SIN:
        {
            if (op == SFU_OP::SIN && !small_scale && std::fabs(x) < 0x1p-8f)
                return std::pow(std::fabs((double)x), 3.0) / 6.0; // Bypass: sin(x) = x - x^3/6 + ...
            double position_rounding = 0x1p-25;
            double ignored_bits = small_scale ? 0.0 : 0x1p24 * 0x1p-50;
            return cos_error + (position_rounding + ignored_bits) * M_PI;
        }
    }
}

static void CheckValue(const char* scale, SFU_OP op, float x, double expected, float result, bool small_scale)
{
    double max_error = MaxError(op, x, result, small_scale);
    max_error += std::fabs(expected) * 0x1p-52; // Rounding of the double reference itself
    bool same_sign = std::signbit(result) == std::signbit(expected);

    bool passed;
    if (std::fabs(expected) >= 0x1p128)      // Too large for a float: must be Inf
        passed = std::isinf(result) && same_sign;
    else if (result == 0.0f && same_sign)    // Flushed to zero: only below the smallest normal, or if within the error
        passed = std::fabs(expected) - max_error < 0x1p-126;
    else
        passed = std::fabs(result - expected) <= max_error;

    if (!passed)
        PrintFailure(scale, op, x, expected, result);
}

static void Check(SFU_OP op, float x)
{
    double expected = 0;
    switch (op)
    {
        case SFU_OP::RECIP:   expected = 1.0 / x;                    break;
        case SFU_OP::EXP2:    expected = std::exp2((double)x);       break;
        case SFU_OP::LOG2:    expected = std::log2((double)x);       break;
        case SFU_OP::COS:     expected = std::cos((double)x);        break;
        case SFU_OP::SIN:     expected = std::sin((double)x);        break;
        case SFU_OP::RECSQRT: expected = 1.0 / std::sqrt((double)x); break;
        case SFU_OP::SQRT:    expected = std::sqrt((double)x);       break;
    }
    CheckValue("", op, x, expected, ExecuteSFU(x, op), false);
}

static void CheckSmallScale(SFU_OP op, float x)
{
    double expected = 0;
    switch (op)
    {
        case SFU_OP::RECIP:   expected = 1.0 / x;                    break;
        case SFU_OP::EXP2:    expected = std::exp2((double)x);       break;
        case SFU_OP::LOG2:    expected = std::log2((double)x);       break;
        case SFU_OP::COS:     expected = std::cos(M_PI * x);         break;
        case SFU_OP::SIN:     expected = std::sin(M_PI * x);         break;
        case SFU_OP::RECSQRT: expected = 1.0 / std::sqrt((double)x); break;
        case SFU_OP::SQRT:    expected = std::sqrt((double)x);       break;
    }
    CheckValue("small scale ", op, x, expected, ExecuteSFU_SmallScale(x, op), true);
}

static void CheckExact(SFU_OP op, float x)
{
    // Reference with flush to zero: denormal input -> signed zero, denormal result -> signed zero
    float x_ftz = std::fpclassify(x) == FP_SUBNORMAL ? std::copysign(0.0f, x) : x;
    float expected = SFU_SW::ExecuteSFU_SW(x_ftz, op);
    if (std::fpclassify(expected) == FP_SUBNORMAL)
        expected = std::copysign(0.0f, expected);
    float result = ExecuteSFU(x, op);

    bool passed = std::isnan(expected) ? std::isnan(result)
                : std::bit_cast<uint32_t>(expected) == std::bit_cast<uint32_t>(result);
    if (!passed)
        PrintFailure("", op, x, expected, result);
}

// Prints the PASS/FAIL line for the test that just ran
static bool Report(const char* name)
{
    bool passed = failures == 0;
    if (passed)
        std::cout << "[PASS] SFU " << name << std::endl;
    else
        std::cout << "[FAIL] SFU " << name << " (" << failures << " failures)" << std::endl;
    failures = 0;
    return passed;
}

bool SFU_HW::TestSFUHW_Recp()
{
    // ---- Small scale: x in [1,2) ----
    for (int i = 0; i < 1000000; ++i) CheckSmallScale(SFU_OP::RECIP, RandomIn(1.0f, 2.0f));

    // ---- Values ----
    // Every mantissa in [1,2) with both signs: covers every LUT entry, other exponents only shift the result
    for (uint32_t m = 0; m < (1u << 23); ++m) Check(SFU_OP::RECIP, std::bit_cast<float>((127u << 23) | m));
    for (uint32_t m = 0; m < (1u << 23); ++m) Check(SFU_OP::RECIP, std::bit_cast<float>(0x80000000u | (127u << 23) | m));
    for (int i = 0; i < 1000000; ++i) Check(SFU_OP::RECIP, RandomNormal());   // Any exponent

    Check(SFU_OP::RECIP, 1.0f);                  // = 1
    Check(SFU_OP::RECIP, -1.0f);                 // = -1
    Check(SFU_OP::RECIP, 2.0f);                  // = 0.5
    Check(SFU_OP::RECIP, 3.0f);                  // = 0.333...
    Check(SFU_OP::RECIP, 0x1.fffffep0f);         // Last LUT entry, largest mantissa = just above 0.5
    Check(SFU_OP::RECIP, 0x1p-126f);             // Smallest normal = 2^126
    Check(SFU_OP::RECIP, 0x1p125f);              // = 2^-125 (normal)
    Check(SFU_OP::RECIP, 0x1p126f);              // = 2^-126, smallest normal (may be flushed to 0)
    CheckExact(SFU_OP::RECIP, 0x1.fffffep127f);  // Largest finite: result is denormal = +0
    CheckExact(SFU_OP::RECIP, -0x1.fffffep127f); // = -0

    // ---- Special values ----
    CheckExact(SFU_OP::RECIP, 0.0f);             // = +Inf
    CheckExact(SFU_OP::RECIP, -0.0f);            // = -Inf
    CheckExact(SFU_OP::RECIP, INFINITY);         // = +0
    CheckExact(SFU_OP::RECIP, -INFINITY);        // = -0
    CheckExact(SFU_OP::RECIP, NAN);              // = NaN
    CheckExact(SFU_OP::RECIP, 0x1p-149f);        // Denormal (as +0) = +Inf
    CheckExact(SFU_OP::RECIP, -0x1p-149f);       // Denormal (as -0) = -Inf
    CheckExact(SFU_OP::RECIP, 0x1.fffffcp-127f); // Largest denormal (as +0) = +Inf

    return Report("RECIP");
}

bool SFU_HW::TestSFUHW_Sqrt()
{
    // ---- Small scale: x in [1,4) ----
    for (int i = 0; i < 1000000; ++i) CheckSmallScale(SFU_OP::SQRT, RandomIn(1.0f, 4.0f));

    // ---- Values ----
    // Every mantissa with an even (x in [1,2)) and an odd (x in [2,4)) exponent: covers every LUT entry
    for (uint32_t m = 0; m < (1u << 23); ++m) Check(SFU_OP::SQRT, std::bit_cast<float>((127u << 23) | m));
    for (uint32_t m = 0; m < (1u << 23); ++m) Check(SFU_OP::SQRT, std::bit_cast<float>((128u << 23) | m));
    for (int i = 0; i < 1000000; ++i) Check(SFU_OP::SQRT, std::fabs(RandomNormal()));   // Any exponent

    CheckExact(SFU_OP::SQRT, 1.0f);              // = 1 exactly
    CheckExact(SFU_OP::SQRT, 4.0f);              // = 2 exactly
    CheckExact(SFU_OP::SQRT, 0.25f);             // = 0.5 exactly
    Check(SFU_OP::SQRT, 2.0f);                   // = 1.414...
    Check(SFU_OP::SQRT, 0x1.fffffep1f);          // Last entry of the odd table = just below 2
    Check(SFU_OP::SQRT, 0x1p-126f);              // Smallest normal = 2^-63
    Check(SFU_OP::SQRT, 0x1p-125f);              // Odd exponent near the bottom
    Check(SFU_OP::SQRT, 0x1.fffffep127f);        // Largest finite = just below 2^64

    // ---- Special values ----
    CheckExact(SFU_OP::SQRT, 0.0f);              // = +0
    CheckExact(SFU_OP::SQRT, -0.0f);             // = -0
    CheckExact(SFU_OP::SQRT, INFINITY);          // = +Inf
    CheckExact(SFU_OP::SQRT, -INFINITY);         // = NaN
    CheckExact(SFU_OP::SQRT, NAN);               // = NaN
    CheckExact(SFU_OP::SQRT, -1.0f);             // Negative = NaN
    CheckExact(SFU_OP::SQRT, -0x1p-126f);        // Smallest negative normal = NaN
    CheckExact(SFU_OP::SQRT, 0x1p-149f);         // Denormal (as +0) = +0
    CheckExact(SFU_OP::SQRT, -0x1p-149f);        // Negative denormal (as -0) = -0

    return Report("SQRT");
}

bool SFU_HW::TestSFUHW_RecSqrt()
{
    // ---- Small scale: x in [1,4) ----
    for (int i = 0; i < 1000000; ++i) CheckSmallScale(SFU_OP::RECSQRT, RandomIn(1.0f, 4.0f));

    // ---- Values ----
    // Every mantissa with an even (x in [1,2)) and an odd (x in [2,4)) exponent: covers every LUT entry
    for (uint32_t m = 0; m < (1u << 23); ++m) Check(SFU_OP::RECSQRT, std::bit_cast<float>((127u << 23) | m));
    for (uint32_t m = 0; m < (1u << 23); ++m) Check(SFU_OP::RECSQRT, std::bit_cast<float>((128u << 23) | m));
    for (int i = 0; i < 1000000; ++i) Check(SFU_OP::RECSQRT, std::fabs(RandomNormal()));   // Any exponent

    Check(SFU_OP::RECSQRT, 1.0f);                // = 1
    Check(SFU_OP::RECSQRT, 4.0f);                // = 0.5
    Check(SFU_OP::RECSQRT, 0.25f);               // = 2
    Check(SFU_OP::RECSQRT, 2.0f);                // = 0.707...
    Check(SFU_OP::RECSQRT, 0x1p-126f);           // Smallest normal = 2^63
    Check(SFU_OP::RECSQRT, 0x1.fffffep127f);     // Largest finite = just above 2^-64

    // ---- Special values ----
    CheckExact(SFU_OP::RECSQRT, 0.0f);           // = +Inf
    CheckExact(SFU_OP::RECSQRT, -0.0f);          // = -Inf
    CheckExact(SFU_OP::RECSQRT, INFINITY);       // = +0
    CheckExact(SFU_OP::RECSQRT, -INFINITY);      // = NaN
    CheckExact(SFU_OP::RECSQRT, NAN);            // = NaN
    CheckExact(SFU_OP::RECSQRT, -1.0f);          // Negative = NaN
    CheckExact(SFU_OP::RECSQRT, 0x1p-149f);      // Denormal (as +0) = +Inf
    CheckExact(SFU_OP::RECSQRT, -0x1p-149f);     // Negative denormal (as -0) = -Inf

    return Report("RECSQRT");
}

bool SFU_HW::TestSFUHW_Exp2()
{
    // ---- Small scale: x in [0,1) ----
    for (int i = 0; i < 1000000; ++i) CheckSmallScale(SFU_OP::EXP2, RandomIn(0.0f, 1.0f));

    // ---- Values ----
    for (int i = 0; i < 10000000; ++i) Check(SFU_OP::EXP2, RandomIn(-126.0f, 128.0f));   // Every normal result
    for (int i = 0; i < 1000000; ++i) Check(SFU_OP::EXP2, RandomIn(-1.0f, 1.0f));
    for (int i = 0; i < 1000000; ++i) Check(SFU_OP::EXP2, RandomNormal());               // Any exponent
    for (int i = -126; i < 128; ++i) Check(SFU_OP::EXP2, (float)i);                      // Powers of two

    Check(SFU_OP::EXP2, 0.5f);                   // = 1.414...
    Check(SFU_OP::EXP2, -0.5f);                  // = 0.707...: floor(x) = -1, fraction = 0.5
    Check(SFU_OP::EXP2, 0x1p-126f);              // Smallest normal = 1
    Check(SFU_OP::EXP2, -0x1p-126f);             // = 1
    Check(SFU_OP::EXP2, 0x1.fffffep6f);          // Just below 128 = just below the overflow
    CheckExact(SFU_OP::EXP2, 128.0f);            // Overflow = +Inf
    CheckExact(SFU_OP::EXP2, 256.0f);            // Out of the fixed-point range = +Inf
    CheckExact(SFU_OP::EXP2, 0x1.fffffep127f);   // Largest finite = +Inf
    CheckExact(SFU_OP::EXP2, -126.5f);           // Denormal result = +0
    CheckExact(SFU_OP::EXP2, -256.0f);           // = +0
    CheckExact(SFU_OP::EXP2, -0x1.fffffep127f);  // = +0

    // ---- Special values ----
    CheckExact(SFU_OP::EXP2, 0.0f);              // = 1
    CheckExact(SFU_OP::EXP2, -0.0f);             // = 1
    CheckExact(SFU_OP::EXP2, INFINITY);          // = +Inf
    CheckExact(SFU_OP::EXP2, -INFINITY);         // = +0
    CheckExact(SFU_OP::EXP2, NAN);               // = NaN
    CheckExact(SFU_OP::EXP2, 0x1p-149f);         // Denormal (as +0) = 1
    CheckExact(SFU_OP::EXP2, -0x1p-149f);        // Negative denormal (as -0) = 1

    return Report("EXP2");
}

bool SFU_HW::TestSFUHW_Log2()
{
    // ---- Small scale: x in [1,2) ----
    for (int i = 0; i < 1000000; ++i) CheckSmallScale(SFU_OP::LOG2, RandomIn(1.0f, 2.0f));

    // ---- Values near 1 (result in [-1,1]) ----
    for (uint32_t m = 0; m < (1u << 23); ++m) Check(SFU_OP::LOG2, std::bit_cast<float>((126u << 23) | m));
    for (uint32_t m = 0; m < (1u << 23); ++m) Check(SFU_OP::LOG2, std::bit_cast<float>((127u << 23) | m));

    // ---- Other values ----
    for (int i = 0; i < 1000000; ++i) Check(SFU_OP::LOG2, std::ldexp(RandomIn(1.0f, 2.0f), 1 + rng() % 126));    // x >= 2
    for (int i = 0; i < 1000000; ++i) Check(SFU_OP::LOG2, std::ldexp(RandomIn(1.0f, 2.0f), -2 - (int)(rng() % 125)));  // x < 0.5
    for (int i = 1; i < 128; ++i) Check(SFU_OP::LOG2, std::ldexp(1.0f, i));     // Powers of two = i
    for (int i = -126; i < 0; ++i) Check(SFU_OP::LOG2, std::ldexp(1.0f, i));    // = i

    Check(SFU_OP::LOG2, 1.0f);                   // = 0
    Check(SFU_OP::LOG2, 0x1p-126f);              // Smallest normal = -126
    Check(SFU_OP::LOG2, 0x1.fffffep127f);        // Largest finite = 128

    // ---- Special values ----
    CheckExact(SFU_OP::LOG2, 0.0f);              // = -Inf
    CheckExact(SFU_OP::LOG2, -0.0f);             // = -Inf
    CheckExact(SFU_OP::LOG2, INFINITY);          // = +Inf
    CheckExact(SFU_OP::LOG2, -INFINITY);         // = NaN
    CheckExact(SFU_OP::LOG2, NAN);               // = NaN
    CheckExact(SFU_OP::LOG2, -1.0f);             // Negative = NaN
    CheckExact(SFU_OP::LOG2, 0x1p-149f);         // Denormal (as +0) = -Inf
    CheckExact(SFU_OP::LOG2, -0x1p-149f);        // Negative denormal (as -0) = -Inf

    return Report("LOG2");
}

bool SFU_HW::TestSFUHW_Cos()
{
    // ---- Small scale: cos(pi * x), x in [0,0.5) ----
    for (int i = 0; i < 1000000; ++i) CheckSmallScale(SFU_OP::COS, RandomIn(0.0f, 0.5f));

    // ---- Values in radians ----
    for (int i = 0; i < 1000000; ++i) Check(SFU_OP::COS, RandomIn(-10.0f, 10.0f));
    for (int i = 0; i < 1000000; ++i) Check(SFU_OP::COS, RandomIn(-100000.0f, 100000.0f));
    for (int i = 0; i < 1000000; ++i) Check(SFU_OP::COS, RandomNormal());   // Any exponent (Payne-Hanek)

    Check(SFU_OP::COS, 0x1.921fb6p1f);           // pi = -1
    Check(SFU_OP::COS, -0x1.921fb6p1f);          // -pi = -1
    Check(SFU_OP::COS, 0x1.921fb6p0f);           // pi/2 = 0
    Check(SFU_OP::COS, -0x1.921fb6p0f);          // -pi/2 = 0
    Check(SFU_OP::COS, 0x1.921fb6p2f);           // 2 pi = 1
    Check(SFU_OP::COS, 0x1p-126f);               // Smallest normal = 1
    Check(SFU_OP::COS, 0x1.fffffep127f);         // Largest finite
    Check(SFU_OP::COS, -0x1.fffffep127f);

    // ---- Special values ----
    CheckExact(SFU_OP::COS, 0.0f);               // = 1
    CheckExact(SFU_OP::COS, -0.0f);              // = 1
    CheckExact(SFU_OP::COS, INFINITY);           // = NaN
    CheckExact(SFU_OP::COS, -INFINITY);          // = NaN
    CheckExact(SFU_OP::COS, NAN);                // = NaN
    CheckExact(SFU_OP::COS, 0x1p-149f);          // Denormal (as +0) = 1
    CheckExact(SFU_OP::COS, -0x1p-149f);         // Negative denormal (as -0) = 1

    return Report("COS");
}

bool SFU_HW::TestSFUHW_Sin()
{
    // ---- Small scale: sin(pi * x), x in [0,0.5) ----
    for (int i = 0; i < 1000000; ++i) CheckSmallScale(SFU_OP::SIN, RandomIn(0.0f, 0.5f));

    // ---- Values in radians ----
    for (int i = 0; i < 1000000; ++i) Check(SFU_OP::SIN, RandomIn(-10.0f, 10.0f));
    for (int i = 0; i < 1000000; ++i) Check(SFU_OP::SIN, RandomIn(-100000.0f, 100000.0f));
    for (int i = 0; i < 1000000; ++i) Check(SFU_OP::SIN, RandomNormal());   // Any exponent (Payne-Hanek)

    Check(SFU_OP::SIN, 0x1.921fb6p1f);           // pi = 0
    Check(SFU_OP::SIN, -0x1.921fb6p1f);          // -pi = 0
    Check(SFU_OP::SIN, 0x1.921fb6p0f);           // pi/2 = 1
    Check(SFU_OP::SIN, -0x1.921fb6p0f);          // -pi/2 = -1
    Check(SFU_OP::SIN, 0x1.921fb6p2f);           // 2 pi = 0
    for (int i = 0; i < 1000000; ++i) Check(SFU_OP::SIN, RandomIn(-0.01f, 0.01f));   // Small angles

    // ---- Small-angle bypass, |x| < 2^-8: sin(x) = x ----
    for (int i = 0; i < 1000000; ++i) Check(SFU_OP::SIN, RandomIn(-0x1p-8f, 0x1p-8f));
    for (int i = 0; i < 1000000; ++i) Check(SFU_OP::SIN, RandomIn(-0x1p-12f, 0x1p-12f));
    Check(SFU_OP::SIN, 0x1.fffffep-9f);          // Largest bypassed value
    Check(SFU_OP::SIN, 0x1p-8f);                 // First value using the table
    Check(SFU_OP::SIN, 1e-6f);                   // = 1e-6
    Check(SFU_OP::SIN, -1e-6f);                  // = -1e-6
    Check(SFU_OP::SIN, 0x1p-126f);               // Smallest normal = itself

    Check(SFU_OP::SIN, 0x1.fffffep127f);         // Largest finite
    Check(SFU_OP::SIN, -0x1.fffffep127f);

    // ---- Special values ----
    CheckExact(SFU_OP::SIN, 0.0f);               // = +0
    CheckExact(SFU_OP::SIN, -0.0f);              // = -0
    CheckExact(SFU_OP::SIN, INFINITY);           // = NaN
    CheckExact(SFU_OP::SIN, -INFINITY);          // = NaN
    CheckExact(SFU_OP::SIN, NAN);                // = NaN
    CheckExact(SFU_OP::SIN, 0x1p-149f);          // Denormal (as +0) = +0
    CheckExact(SFU_OP::SIN, -0x1p-149f);         // Negative denormal (as -0) = -0

    return Report("SIN");
}

bool SFU_HW::TestSFUHW()
{
    std::cout << "Running SFU tests..." << std::endl;
    int passed = 0;
    passed += TestSFUHW_Recp();
    passed += TestSFUHW_Sqrt();
    passed += TestSFUHW_RecSqrt();
    passed += TestSFUHW_Exp2();
    passed += TestSFUHW_Log2();
    passed += TestSFUHW_Cos();
    passed += TestSFUHW_Sin();
    std::cout << "SFU tests: " << passed << "/7 passed" << std::endl;
    return passed == 7;
}
