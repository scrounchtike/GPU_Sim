#include "test_sfu_hw.hpp"

#include <bit>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <random>

// Every test line runs one SFU operation and compares it with the C library (SFU_SW),
// allowing at most max_ulp units in the last place of error (0 = bit exact, for special values).
// Denormals are not supported: denormal inputs are treated as zeros of the same sign, and
// denormal results are flushed to zero.
//
// Hex float literals are used for exact edge values:
//   0x1p-149f         smallest denormal
//   0x1.fffffcp-127f  largest denormal
//   0x1p-126f         smallest normal
//   0x1.fffffep127f   largest finite value
//
// Only RECIP and SQRT have their value datapath in ExecuteSFU so far. The other operations
// are only tested on their special values (zeros, Inf, NaN, denormals, invalid inputs).

using SFU_HW::ExecuteSFU;

static std::mt19937 rng(1);
static int failures = 0;

// Random normal float with any exponent and a random sign
static float RandomNormal()
{
    uint32_t bits = (rng() & 0x80000000) | (1 + rng() % 254) << 23 | (rng() & 0x7FFFFF);
    return std::bit_cast<float>(bits);
}

// Runs one operation on the SFU and compares it with the C library, within max_ulp
static void Check(SFU_OP op, float x, int max_ulp)
{
    // Reference with flush to zero: denormal input -> signed zero, denormal result -> signed zero
    float x_ftz = std::fpclassify(x) == FP_SUBNORMAL ? std::copysign(0.0f, x) : x;
    float expected = SFU_SW::ExecuteSFU_SW(x_ftz, op);
    if (std::fpclassify(expected) == FP_SUBNORMAL)
        expected = std::copysign(0.0f, expected);
    float result = ExecuteSFU(x, op);

    uint32_t expected_bits = std::bit_cast<uint32_t>(expected);
    uint32_t result_bits = std::bit_cast<uint32_t>(result);
    bool same_sign = (expected_bits >> 31) == (result_bits >> 31);
    int64_t ulp_error = std::abs((int64_t)expected_bits - (int64_t)result_bits);

    bool passed = std::isnan(expected) ? std::isnan(result)
                : same_sign && ulp_error <= max_ulp;

    // A result within max_ulp of the smallest normal may be flushed to zero
    bool flushed_at_boundary = result == 0.0f && same_sign && std::fabs(expected) <= 0x1p-126f * (1.0f + max_ulp * 0x1p-23f);
    if (passed || flushed_at_boundary)
        return;

    if (failures++ < 3)
    {
        const char* names[] = { "RECIP", "EXP2", "LOG2", "COS", "SIN", "RECSQRT", "SQRT" };
        std::cout << std::setprecision(9) << "    failed: " << names[(int)op] << "(" << x << ") = "
                  << expected << ", got " << result << std::endl;
    }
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
    // ---- Values (max 2 ulp, from the fixed-point evaluation) ----
    // Every mantissa in [1,2) with both signs: covers every LUT entry, other exponents only shift the result
    for (uint32_t m = 0; m < (1u << 23); ++m) Check(SFU_OP::RECIP, std::bit_cast<float>((127u << 23) | m), 2);
    for (uint32_t m = 0; m < (1u << 23); ++m) Check(SFU_OP::RECIP, std::bit_cast<float>(0x80000000u | (127u << 23) | m), 2);
    for (int i = 0; i < 1000000; ++i) Check(SFU_OP::RECIP, RandomNormal(), 2);   // Any exponent

    Check(SFU_OP::RECIP, 1.0f, 2);                 // = 1
    Check(SFU_OP::RECIP, -1.0f, 2);                // = -1
    Check(SFU_OP::RECIP, 2.0f, 2);                 // = 0.5
    Check(SFU_OP::RECIP, 3.0f, 2);                 // = 0.333...
    Check(SFU_OP::RECIP, 0x1.fffffep0f, 2);        // Last LUT entry, largest mantissa = just above 0.5
    Check(SFU_OP::RECIP, 0x1p-126f, 2);            // Smallest normal = 2^126
    Check(SFU_OP::RECIP, 0x1p125f, 2);             // = 2^-125 (normal)
    Check(SFU_OP::RECIP, 0x1p126f, 2);             // = 2^-126, smallest normal (may be flushed to 0)
    Check(SFU_OP::RECIP, 0x1.fffffep127f, 0);      // Largest finite: result is denormal = +0
    Check(SFU_OP::RECIP, -0x1.fffffep127f, 0);     // = -0

    // ---- Special values ----
    Check(SFU_OP::RECIP, 0.0f, 0);                 // = +Inf
    Check(SFU_OP::RECIP, -0.0f, 0);                // = -Inf
    Check(SFU_OP::RECIP, INFINITY, 0);             // = +0
    Check(SFU_OP::RECIP, -INFINITY, 0);            // = -0
    Check(SFU_OP::RECIP, NAN, 0);                  // = NaN
    Check(SFU_OP::RECIP, 0x1p-149f, 0);            // Denormal (as +0) = +Inf
    Check(SFU_OP::RECIP, -0x1p-149f, 0);           // Denormal (as -0) = -Inf
    Check(SFU_OP::RECIP, 0x1.fffffcp-127f, 0);     // Largest denormal (as +0) = +Inf

    return Report("RECIP");
}

bool SFU_HW::TestSFUHW_Sqrt()
{
    // ---- Values (max 1 ulp, from the fixed-point evaluation) ----
    // Every mantissa with an even (x in [1,2)) and an odd (x in [2,4)) exponent: covers every LUT entry
    for (uint32_t m = 0; m < (1u << 23); ++m) Check(SFU_OP::SQRT, std::bit_cast<float>((127u << 23) | m), 1);
    for (uint32_t m = 0; m < (1u << 23); ++m) Check(SFU_OP::SQRT, std::bit_cast<float>((128u << 23) | m), 1);
    for (int i = 0; i < 1000000; ++i) Check(SFU_OP::SQRT, std::fabs(RandomNormal()), 1);   // Any exponent

    Check(SFU_OP::SQRT, 1.0f, 0);                  // = 1 exactly
    Check(SFU_OP::SQRT, 4.0f, 0);                  // = 2 exactly
    Check(SFU_OP::SQRT, 0.25f, 0);                 // = 0.5 exactly
    Check(SFU_OP::SQRT, 2.0f, 1);                  // = 1.414...
    Check(SFU_OP::SQRT, 0x1.fffffep1f, 1);         // Last entry of the odd table = just below 2
    Check(SFU_OP::SQRT, 0x1p-126f, 1);             // Smallest normal = 2^-63
    Check(SFU_OP::SQRT, 0x1p-125f, 1);             // Odd exponent near the bottom
    Check(SFU_OP::SQRT, 0x1.fffffep127f, 1);       // Largest finite = just below 2^64

    // ---- Special values ----
    Check(SFU_OP::SQRT, 0.0f, 0);                  // = +0
    Check(SFU_OP::SQRT, -0.0f, 0);                 // = -0
    Check(SFU_OP::SQRT, INFINITY, 0);              // = +Inf
    Check(SFU_OP::SQRT, -INFINITY, 0);             // = NaN
    Check(SFU_OP::SQRT, NAN, 0);                   // = NaN
    Check(SFU_OP::SQRT, -1.0f, 0);                 // Negative = NaN
    Check(SFU_OP::SQRT, -0x1p-126f, 0);            // Smallest negative normal = NaN
    Check(SFU_OP::SQRT, 0x1p-149f, 0);             // Denormal (as +0) = +0
    Check(SFU_OP::SQRT, -0x1p-149f, 0);            // Negative denormal (as -0) = -0

    return Report("SQRT");
}

bool SFU_HW::TestSFUHW_RecSqrt()
{
    // ---- Special values (value datapath not implemented yet) ----
    Check(SFU_OP::RECSQRT, 0.0f, 0);               // = +Inf
    Check(SFU_OP::RECSQRT, -0.0f, 0);              // = -Inf
    Check(SFU_OP::RECSQRT, INFINITY, 0);           // = +0
    Check(SFU_OP::RECSQRT, -INFINITY, 0);          // = NaN
    Check(SFU_OP::RECSQRT, NAN, 0);                // = NaN
    Check(SFU_OP::RECSQRT, -1.0f, 0);              // Negative = NaN
    Check(SFU_OP::RECSQRT, 0x1p-149f, 0);          // Denormal (as +0) = +Inf
    Check(SFU_OP::RECSQRT, -0x1p-149f, 0);         // Negative denormal (as -0) = -Inf

    return Report("RECSQRT");
}

bool SFU_HW::TestSFUHW_Exp2()
{
    // ---- Special values (value datapath not implemented yet) ----
    Check(SFU_OP::EXP2, 0.0f, 0);                  // = 1
    Check(SFU_OP::EXP2, -0.0f, 0);                 // = 1
    Check(SFU_OP::EXP2, INFINITY, 0);              // = +Inf
    Check(SFU_OP::EXP2, -INFINITY, 0);             // = +0
    Check(SFU_OP::EXP2, NAN, 0);                   // = NaN
    Check(SFU_OP::EXP2, 0x1p-149f, 0);             // Denormal (as +0) = 1
    Check(SFU_OP::EXP2, -0x1p-149f, 0);            // Negative denormal (as -0) = 1

    return Report("EXP2");
}

bool SFU_HW::TestSFUHW_Log2()
{
    // ---- Special values (value datapath not implemented yet) ----
    Check(SFU_OP::LOG2, 0.0f, 0);                  // = -Inf
    Check(SFU_OP::LOG2, -0.0f, 0);                 // = -Inf
    Check(SFU_OP::LOG2, INFINITY, 0);              // = +Inf
    Check(SFU_OP::LOG2, -INFINITY, 0);             // = NaN
    Check(SFU_OP::LOG2, NAN, 0);                   // = NaN
    Check(SFU_OP::LOG2, -1.0f, 0);                 // Negative = NaN
    Check(SFU_OP::LOG2, 0x1p-149f, 0);             // Denormal (as +0) = -Inf
    Check(SFU_OP::LOG2, -0x1p-149f, 0);            // Negative denormal (as -0) = -Inf

    return Report("LOG2");
}

bool SFU_HW::TestSFUHW_Cos()
{
    // ---- Special values (value datapath not implemented yet) ----
    Check(SFU_OP::COS, 0.0f, 0);                   // = 1
    Check(SFU_OP::COS, -0.0f, 0);                  // = 1
    Check(SFU_OP::COS, INFINITY, 0);               // = NaN
    Check(SFU_OP::COS, -INFINITY, 0);              // = NaN
    Check(SFU_OP::COS, NAN, 0);                    // = NaN
    Check(SFU_OP::COS, 0x1p-149f, 0);              // Denormal (as +0) = 1
    Check(SFU_OP::COS, -0x1p-149f, 0);             // Negative denormal (as -0) = 1

    return Report("COS");
}

bool SFU_HW::TestSFUHW_Sin()
{
    // ---- Special values (value datapath not implemented yet) ----
    Check(SFU_OP::SIN, 0.0f, 0);                   // = +0
    Check(SFU_OP::SIN, -0.0f, 0);                  // = -0
    Check(SFU_OP::SIN, INFINITY, 0);               // = NaN
    Check(SFU_OP::SIN, -INFINITY, 0);              // = NaN
    Check(SFU_OP::SIN, NAN, 0);                    // = NaN
    Check(SFU_OP::SIN, 0x1p-149f, 0);              // Denormal (as +0) = +0
    Check(SFU_OP::SIN, -0x1p-149f, 0);             // Negative denormal (as -0) = -0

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
