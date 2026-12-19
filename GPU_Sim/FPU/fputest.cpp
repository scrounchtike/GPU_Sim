#include "fputest.hpp"
#include "fpu.hpp"

#include <bit>
#include <cfenv>
#include <cmath>
#include <cstdint>
#include <climits>
#include <iomanip>
#include <iostream>
#include <random>

// Every test line runs one FPU operation and compares the result bit for bit with the
// host's IEEE-754 result (std::fmaf for FMA, in the FPU's current rounding mode; the C
// rounding functions for CVTFI; an int-to-float cast for CVTIF). Each test prints one
// PASS/FAIL line and its first few failing cases.
//
// Hex float literals are used for exact edge values:
//   0x1p-149f         smallest denormal
//   0x1.fffffcp-127f  largest denormal
//   0x1p-126f         smallest normal
//   0x1.fffffep127f   largest finite value

// The host's rounding mode is changed to compute reference results
#pragma STDC FENV_ACCESS ON

typedef FPU::FPU_OP Op;
typedef FPU::FPU_ROUNDING Rounding;
typedef FPU::FPU_CONVERT Convert;

static FPU fpu; // The FPU under test; tests can change its rounding_mode register
static std::mt19937 rng(1);
static int failures = 0;

enum class Kind
{
    Normal,      // Any exponent
    NearOne,     // In [0.5, 4)
    TinyNormal,  // Normal just above the denormal range (below 2^-102)
    Denormal,
    AnyBits,     // Any 32-bit pattern: normal, denormal, zero, Inf or NaN
};

// Random float of the given kind, with a random sign
static float Random(Kind kind)
{
    uint32_t sign = (rng() & 1) << 31;
    uint32_t fraction = rng() & 0x7FFFFF;
    uint32_t bits = 0;
    switch (kind)
    {
        case Kind::Normal:     bits = sign | (1 + rng() % 254) << 23 | fraction; break;
        case Kind::NearOne:    bits = sign | (126 + rng() % 3) << 23 | fraction; break;
        case Kind::TinyNormal: bits = sign | (1 + rng() % 24) << 23 | fraction;  break;
        case Kind::Denormal:   bits = sign | fraction | 1;                       break;
        case Kind::AnyBits:    bits = rng();                                     break;
    }
    return std::bit_cast<float>(bits);
}

// Host FMA with the host's rounding mode set to fe_mode (FE_TONEAREST, FE_TOWARDZERO, FE_UPWARD, FE_DOWNWARD)
static float HostFma(int fe_mode, float a, float b, float c)
{
    std::fesetround(fe_mode);
    float result = std::fmaf(a, b, c);
    std::fesetround(FE_TONEAREST);
    return result;
}

// Host int-to-float conversion with the host's rounding mode set to fe_mode
static float HostIntToFloat(int fe_mode, int32_t i)
{
    std::fesetround(fe_mode);
    float result = (float)i;
    std::fesetround(FE_TONEAREST);
    return result;
}

// Host FMA rounded to nearest, ties away from zero. The host has no such mode, but it only
// differs from ties-to-even when the exact result is exactly halfway between two floats:
// then the result is the one away from zero.
static float HostFmaNearestAway(float a, float b, float c)
{
    float nearest_even = std::fmaf(a, b, c);

    // Exact a * b + c as s + e: the product is exact in a double, and TwoSum gives the exact
    // rounding error e of the double sum s
    double product = (double)a * (double)b;
    double s = product + c;
    double product_part = s - c;
    double e = (product - product_part) + (c - (s - product_part));
    if (!std::isfinite(s))
        return nearest_even;

    // Neighbours of the exact result: toward zero and away from zero, and the midpoint between them
    float toward_zero = HostFma(FE_TOWARDZERO, a, b, c);
    float away = std::nextafter(toward_zero, s > 0 ? INFINITY : -INFINITY);
    double midpoint = std::isinf(away) ? std::copysign(0x1.ffffffp127, s)  // Overflow threshold
                                       : ((double)toward_zero + away) / 2;

    bool tie = s == midpoint && e == 0;
    return tie ? away : nearest_even;
}

// Runs one operation on the FPU and compares it bit for bit with the host
static void Check(Op op, float a, float b = 0.0f, float c = 0.0f)
{
    float expected = 0.0f;
    switch (op)
    {
        case Op::ADD: expected = a + b;              break;
        case Op::SUB: expected = a - b;              break;
        case Op::MUL: expected = a * b;              break;
        case Op::FMA:
            switch (fpu.rounding_mode)
            {
                case Rounding::ROUND_NEAREST_EVEN: expected = HostFma(FE_TONEAREST, a, b, c);   break;
                case Rounding::ROUND_NEAREST_AWAY: expected = HostFmaNearestAway(a, b, c);      break;
                case Rounding::ROUND_TOWARD_ZERO:  expected = HostFma(FE_TOWARDZERO, a, b, c);  break;
                case Rounding::ROUND_UP:           expected = HostFma(FE_UPWARD, a, b, c);      break;
                case Rounding::ROUND_DOWN:         expected = HostFma(FE_DOWNWARD, a, b, c);    break;
            }
            break;
        case Op::NEG: expected = -a;                 break;
        case Op::ABS: expected = std::fabs(a);       break;
        default:      return;  // Conversions use the Check() overloads below
    }
    float result = fpu.Execute(a, b, op, c);

    // Arithmetic may return any NaN, but NEG and ABS must keep the exact NaN bits apart from the sign
    bool any_nan_ok = op != Op::NEG && op != Op::ABS;
    if (any_nan_ok && std::isnan(expected) && std::isnan(result))
        return;
    if (std::bit_cast<uint32_t>(expected) == std::bit_cast<uint32_t>(result))
        return;

    if (failures++ < 3)
    {
        const char* names[] = { "ADD", "SUB", "MUL", "FMA", "NEG", "ABS", "CVTFI", "CVTIF" };
        std::cout << std::setprecision(9) << "    failed: " << names[(int)op] << "(" << a << ", " << b;
        if (op == Op::FMA)
            std::cout << ", " << c;
        std::cout << ") = " << expected << ", got " << result << std::endl;
    }
}

// The CURRENT conversion mode follows the rounding_mode register
static Convert EffectiveConvert(Convert mode)
{
    if (mode != Convert::CURRENT)
        return mode;
    switch (fpu.rounding_mode)
    {
        case Rounding::ROUND_NEAREST_EVEN: return Convert::RINT;
        case Rounding::ROUND_NEAREST_AWAY: return Convert::ROUND;
        case Rounding::ROUND_TOWARD_ZERO:  return Convert::TRUNC;
        case Rounding::ROUND_UP:           return Convert::CEIL;
        case Rounding::ROUND_DOWN:         return Convert::FLOOR;
    }
    return Convert::RINT;
}

static const char* convert_names[] = { "CURRENT", "RINT", "ROUND", "TRUNC", "FLOOR", "CEIL" };

// Runs CVTFI (float to int32) on the FPU and compares it with the host's rounding function,
// saturated to the int32 range (NaN gives 0)
static void Check(Op op, Convert mode, float a)
{
    double rounded = 0.0;
    switch (EffectiveConvert(mode))
    {
        case Convert::RINT:    rounded = std::nearbyint((double)a); break;
        case Convert::ROUND:   rounded = std::round((double)a);     break;
        case Convert::TRUNC:   rounded = std::trunc((double)a);     break;
        case Convert::FLOOR:   rounded = std::floor((double)a);     break;
        case Convert::CEIL:    rounded = std::ceil((double)a);      break;
        case Convert::CURRENT: break;
    }
    int32_t expected = std::isnan(a)                ? 0
                     : rounded >= 2147483648.0      ? INT32_MAX
                     : rounded < -2147483648.0      ? INT32_MIN
                     :                                (int32_t)rounded;

    float result_bits = fpu.Execute(a, 0.0f, op, 0.0f, mode);
    int32_t result = std::bit_cast<int32_t>(result_bits);

    if (op == Op::CVTFI && result == expected)
        return;
    if (failures++ < 3)
        std::cout << std::setprecision(9) << "    failed: CVTFI." << convert_names[(int)mode] << "(" << a << ") = "
                  << expected << ", got " << result << std::endl;
}

// Runs CVTIF (int32 to float) on the FPU and compares it bit for bit with the host's cast
static void Check(Op op, Convert mode, int32_t a)
{
    float expected = 0.0f;
    switch (EffectiveConvert(mode))
    {
        case Convert::RINT:  expected = HostIntToFloat(FE_TONEAREST, a);  break;
        case Convert::TRUNC: expected = HostIntToFloat(FE_TOWARDZERO, a); break;
        case Convert::FLOOR: expected = HostIntToFloat(FE_DOWNWARD, a);   break;
        case Convert::CEIL:  expected = HostIntToFloat(FE_UPWARD, a);     break;
        case Convert::ROUND:
        {
            // Ties away from zero: the host has no such mode, so detect an exact tie between the
            // two neighbouring floats (every int32 is exact in a double)
            float toward_zero = HostIntToFloat(FE_TOWARDZERO, a);
            float away = std::nextafter(toward_zero, a > 0 ? INFINITY : -INFINITY);
            bool tie = (double)a == ((double)toward_zero + away) / 2;
            expected = tie ? away : HostIntToFloat(FE_TONEAREST, a);
            break;
        }
        case Convert::CURRENT: break;
    }

    float a_bits = std::bit_cast<float>(a);
    float result = fpu.Execute(a_bits, 0.0f, op, 0.0f, mode);

    if (op == Op::CVTIF && std::bit_cast<uint32_t>(expected) == std::bit_cast<uint32_t>(result))
        return;
    if (failures++ < 3)
        std::cout << std::setprecision(9) << "    failed: CVTIF." << convert_names[(int)mode] << "(" << a << ") = "
                  << expected << ", got " << result << std::endl;
}

// Prints the PASS/FAIL line for the test that just ran
static bool Report(const char* name)
{
    bool passed = failures == 0;
    if (passed)
        std::cout << "[PASS] FPU " << name << std::endl;
    else
        std::cout << "[FAIL] FPU " << name << " (" << failures << " failures)" << std::endl;
    failures = 0;
    return passed;
}

bool FPUTestAdd()
{
    // Random values
    for (int i = 0; i < 100000; ++i) Check(Op::ADD, Random(Kind::Normal), Random(Kind::Normal));          // Normal + normal
    for (int i = 0; i < 100000; ++i) Check(Op::ADD, Random(Kind::NearOne), Random(Kind::NearOne));        // Close exponents
    for (int i = 0; i < 100000; ++i) Check(Op::ADD, Random(Kind::Normal), Random(Kind::Denormal));        // Normal + denormal
    for (int i = 0; i < 100000; ++i) Check(Op::ADD, Random(Kind::Denormal), Random(Kind::Normal));        // Denormal + normal
    for (int i = 0; i < 100000; ++i) Check(Op::ADD, Random(Kind::Denormal), Random(Kind::Denormal));      // Denormal + denormal
    for (int i = 0; i < 100000; ++i) Check(Op::ADD, Random(Kind::TinyNormal), Random(Kind::Denormal));    // Tiny normal + denormal
    for (int i = 0; i < 100000; ++i) Check(Op::ADD, Random(Kind::TinyNormal), Random(Kind::TinyNormal));  // Result can be denormal
    for (int i = 0; i < 100000; ++i) { float a = Random(Kind::TinyNormal); Check(Op::ADD, a, -std::nextafter(a, INFINITY)); } // Cancels into a denormal
    for (int i = 0; i < 1000000; ++i) Check(Op::ADD, Random(Kind::AnyBits), Random(Kind::AnyBits));       // Any values

    // Zeros
    Check(Op::ADD, 0.0f, 0.0f);                       // +0 + +0 = +0
    Check(Op::ADD, -0.0f, -0.0f);                     // -0 + -0 = -0
    Check(Op::ADD, -0.0f, 0.0f);                      // -0 + +0 = +0
    Check(Op::ADD, 1.5f, -1.5f);                      // x + -x = +0
    Check(Op::ADD, 0.0f, 3.0f);                       // 0 + x = x
    Check(Op::ADD, -0.0f, 0x1p-149f);                 // -0 + smallest denormal

    // Denormals
    Check(Op::ADD, 0x1p-149f, 0x1p-149f);             // Smallest denormal + itself
    Check(Op::ADD, 0x1.fffffcp-127f, 0x1p-149f);      // Largest denormal + smallest denormal = smallest normal
    Check(Op::ADD, 0x1p-126f, -0x1p-149f);            // Smallest normal - smallest denormal = largest denormal
    Check(Op::ADD, 1.0f, 0x1p-149f);                  // Denormal too small to change 1.0

    // Rounding
    Check(Op::ADD, 1.0f, 0x1p-24f);                   // Exact tie, rounds to even (1.0)
    Check(Op::ADD, 1.0f + 0x1p-23f, 0x1p-24f);        // Exact tie, rounds to even (up)
    Check(Op::ADD, 1.0f, 0x1.000002p-24f);            // Just above the tie, rounds up

    // Overflow
    Check(Op::ADD, 0x1.fffffep127f, 0x1.fffffep127f);   // Largest finite + itself = Inf
    Check(Op::ADD, -0x1.fffffep127f, -0x1.fffffep127f); // = -Inf

    // Inf and NaN
    Check(Op::ADD, INFINITY, 1.0f);                   // Inf + x = Inf
    Check(Op::ADD, 1.0f, -INFINITY);                  // x + -Inf = -Inf
    Check(Op::ADD, INFINITY, INFINITY);               // Inf + Inf = Inf
    Check(Op::ADD, INFINITY, -INFINITY);              // Inf - Inf = NaN
    Check(Op::ADD, NAN, 1.0f);                        // NaN + x = NaN
    Check(Op::ADD, 1.0f, NAN);                        // x + NaN = NaN
    Check(Op::ADD, NAN, INFINITY);                    // NaN + Inf = NaN

    return Report("ADD");
}

bool FPUTestSub()
{
    // Random values
    for (int i = 0; i < 100000; ++i) Check(Op::SUB, Random(Kind::Normal), Random(Kind::Normal));          // Normal - normal
    for (int i = 0; i < 100000; ++i) Check(Op::SUB, Random(Kind::NearOne), Random(Kind::NearOne));        // Close exponents
    for (int i = 0; i < 100000; ++i) Check(Op::SUB, Random(Kind::Normal), Random(Kind::Denormal));        // Normal - denormal
    for (int i = 0; i < 100000; ++i) Check(Op::SUB, Random(Kind::Denormal), Random(Kind::Normal));        // Denormal - normal
    for (int i = 0; i < 100000; ++i) Check(Op::SUB, Random(Kind::Denormal), Random(Kind::Denormal));      // Denormal - denormal
    for (int i = 0; i < 100000; ++i) Check(Op::SUB, Random(Kind::TinyNormal), Random(Kind::Denormal));    // Tiny normal - denormal
    for (int i = 0; i < 100000; ++i) Check(Op::SUB, Random(Kind::TinyNormal), Random(Kind::TinyNormal));  // Result can be denormal
    for (int i = 0; i < 100000; ++i) { float a = Random(Kind::TinyNormal); Check(Op::SUB, a, std::nextafter(a, INFINITY)); } // Cancels into a denormal
    for (int i = 0; i < 1000000; ++i) Check(Op::SUB, Random(Kind::AnyBits), Random(Kind::AnyBits));       // Any values

    // Zeros
    Check(Op::SUB, 0.0f, 0.0f);                       // +0 - +0 = +0
    Check(Op::SUB, -0.0f, 0.0f);                      // -0 - +0 = -0
    Check(Op::SUB, 0.0f, -0.0f);                      // +0 - -0 = +0
    Check(Op::SUB, -0.0f, -0.0f);                     // -0 - -0 = +0
    Check(Op::SUB, 2.5f, 2.5f);                       // x - x = +0
    Check(Op::SUB, 0.0f, 3.0f);                       // 0 - x = -x

    // Denormals
    Check(Op::SUB, 0x1p-149f, 0x1p-149f);             // Smallest denormal - itself = +0
    Check(Op::SUB, 0x1p-126f, 0x1p-149f);             // Smallest normal - smallest denormal = largest denormal
    Check(Op::SUB, 0x1.000002p-126f, 0x1p-126f);      // Difference of two normals is a denormal
    Check(Op::SUB, 0x1p-149f, 0x1.fffffcp-127f);      // Smallest denormal - largest denormal

    // Rounding
    Check(Op::SUB, 1.0f, 0x1p-25f);                   // Below half an ULP, rounds back to 1.0
    Check(Op::SUB, 1.0f, 0x1.000002p-25f);            // Just above half an ULP (below 1.0 the ULP is 2^-24), rounds down

    // Overflow
    Check(Op::SUB, 0x1.fffffep127f, -0x1.fffffep127f);  // Largest finite - (-largest finite) = Inf
    Check(Op::SUB, -0x1.fffffep127f, 0x1.fffffep127f);  // = -Inf

    // Inf and NaN
    Check(Op::SUB, INFINITY, 1.0f);                   // Inf - x = Inf
    Check(Op::SUB, 1.0f, INFINITY);                   // x - Inf = -Inf
    Check(Op::SUB, INFINITY, -INFINITY);              // Inf - -Inf = Inf
    Check(Op::SUB, INFINITY, INFINITY);               // Inf - Inf = NaN
    Check(Op::SUB, -INFINITY, -INFINITY);             // -Inf - -Inf = NaN
    Check(Op::SUB, NAN, 1.0f);                        // NaN - x = NaN
    Check(Op::SUB, 1.0f, NAN);                        // x - NaN = NaN

    return Report("SUB");
}

bool FPUTestMul()
{
    // Random values
    for (int i = 0; i < 100000; ++i) Check(Op::MUL, Random(Kind::Normal), Random(Kind::Normal));          // Normal * normal (incl. overflow and underflow)
    for (int i = 0; i < 100000; ++i) Check(Op::MUL, Random(Kind::NearOne), Random(Kind::NearOne));        // Normal result
    for (int i = 0; i < 100000; ++i) Check(Op::MUL, Random(Kind::Denormal), Random(Kind::NearOne));       // Denormal * ~1 = denormal or smallest normals
    for (int i = 0; i < 100000; ++i) Check(Op::MUL, Random(Kind::NearOne), Random(Kind::Denormal));       // ~1 * denormal
    for (int i = 0; i < 100000; ++i) Check(Op::MUL, Random(Kind::Denormal), Random(Kind::Normal));        // Denormal * normal
    for (int i = 0; i < 100000; ++i) Check(Op::MUL, Random(Kind::Denormal), Random(Kind::Denormal));      // Denormal * denormal = 0
    for (int i = 0; i < 100000; ++i) Check(Op::MUL, Random(Kind::TinyNormal), Random(Kind::NearOne));     // Result near the denormal boundary
    for (int i = 0; i < 1000000; ++i) Check(Op::MUL, Random(Kind::AnyBits), Random(Kind::AnyBits));       // Any values

    // Zeros
    Check(Op::MUL, 0.0f, 5.0f);                       // +0 * x = +0
    Check(Op::MUL, -0.0f, 5.0f);                      // -0 * x = -0
    Check(Op::MUL, 0.0f, -5.0f);                      // +0 * -x = -0
    Check(Op::MUL, -0.0f, -0.0f);                     // -0 * -0 = +0
    Check(Op::MUL, 0.0f, 0x1p-149f);                  // 0 * denormal = 0

    // Denormals
    Check(Op::MUL, 0x1p-149f, 1.0f);                  // Smallest denormal * 1
    Check(Op::MUL, 0x1p-149f, 0.5f);                  // Smallest denormal / 2: tie, rounds to even (0)
    Check(Op::MUL, 0x1p-149f, 0.75f);                 // Above the tie, rounds up to smallest denormal
    Check(Op::MUL, 0x1.fffffcp-127f, 2.0f);           // Largest denormal * 2 = normal
    Check(Op::MUL, 0x1p-126f, 0.5f);                  // Smallest normal / 2 = denormal
    Check(Op::MUL, 0x1p-149f, 0x1p-149f);             // Denormal * denormal underflows to +0
    Check(Op::MUL, -0x1p-149f, 0x1p-149f);            // Underflow keeps the sign: -0
    Check(Op::MUL, 0x1p-149f, 0x1p127f);              // Denormal * huge = normal

    // Rounding
    Check(Op::MUL, 1.0f + 0x1p-23f, 1.0f + 0x1p-23f); // Exact product needs more than 24 bits
    Check(Op::MUL, 3.0f, 1.0f / 3.0f);                // Rounds to 1.0

    // Overflow
    Check(Op::MUL, 0x1.fffffep127f, 2.0f);            // Largest finite * 2 = Inf
    Check(Op::MUL, 1e30f, -1e30f);                    // = -Inf

    // Inf and NaN
    Check(Op::MUL, INFINITY, 2.0f);                   // Inf * x = Inf
    Check(Op::MUL, -INFINITY, 2.0f);                  // -Inf * x = -Inf
    Check(Op::MUL, INFINITY, -INFINITY);              // Inf * -Inf = -Inf
    Check(Op::MUL, INFINITY, 0x1p-149f);              // Inf * denormal = Inf
    Check(Op::MUL, INFINITY, 0.0f);                   // Inf * 0 = NaN
    Check(Op::MUL, -0.0f, INFINITY);                  // 0 * Inf = NaN
    Check(Op::MUL, NAN, 1.0f);                        // NaN * x = NaN
    Check(Op::MUL, 0.0f, NAN);                        // 0 * NaN = NaN

    return Report("MUL");
}

bool FPUTestFMA()
{
    // Random values
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::Normal), Random(Kind::Normal), Random(Kind::Normal));         // All normal
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::NearOne), Random(Kind::NearOne), Random(Kind::NearOne));      // Product and addend of similar size
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::Denormal), Random(Kind::NearOne), Random(Kind::Denormal));    // Denormal product + denormal
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::Denormal), Random(Kind::Normal), Random(Kind::Normal));       // Denormal a
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::Normal), Random(Kind::Denormal), Random(Kind::Normal));       // Denormal b
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::Normal), Random(Kind::Normal), Random(Kind::Denormal));       // Denormal c
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::Denormal), Random(Kind::Denormal), Random(Kind::Denormal));   // All denormal
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::TinyNormal), Random(Kind::NearOne), Random(Kind::TinyNormal)); // Result can be denormal
    for (int i = 0; i < 100000; ++i) { float a = Random(Kind::NearOne), b = Random(Kind::Normal); Check(Op::FMA, a, b, -(a * b)); } // Cancellation: needs the unrounded product
    for (int i = 0; i < 1000000; ++i) Check(Op::FMA, Random(Kind::AnyBits), Random(Kind::AnyBits), Random(Kind::AnyBits));    // Any values

    // Zeros
    Check(Op::FMA, 0.0f, 5.0f, 0.0f);                 // +0 + +0 = +0
    Check(Op::FMA, 0.0f, 5.0f, -0.0f);                // +0 + -0 = +0
    Check(Op::FMA, -0.0f, 5.0f, -0.0f);               // -0 + -0 = -0
    Check(Op::FMA, 2.0f, 3.0f, -6.0f);                // Exact cancellation = +0
    Check(Op::FMA, 0.0f, 5.0f, 3.0f);                 // 0 * x + c = c
    Check(Op::FMA, 2.0f, 3.0f, 0.0f);                 // a * b + 0 = a * b

    // Denormals
    Check(Op::FMA, 0x1p-149f, 1.0f, 0x1p-149f);       // Smallest denormal * 1 + itself
    Check(Op::FMA, 0x1p-126f, 0.5f, 0.0f);            // Product is a denormal
    Check(Op::FMA, 0x1p-149f, 0x1p-149f, 0x1p-149f);  // Product far below the denormal range: only adds a sticky bit
    Check(Op::FMA, 0x1p-149f, 0x1p-149f, -0.0f);      // Product underflows to +0
    Check(Op::FMA, 0x1p-75f, 0x1p-75f, 0x1p-149f);    // Product is half the smallest denormal: tie, rounds to even
    Check(Op::FMA, 0x1p-126f, 1.0f, -0x1p-149f);      // Smallest normal - smallest denormal = largest denormal

    // Rounding (results that differ from a separate multiply and add)
    Check(Op::FMA, 1.0f + 0x1p-23f, 1.0f - 0x1p-23f, -1.0f); // = -2^-46, the rounded product would give 0
    Check(Op::FMA, 3.0f, 1.0f / 3.0f, -1.0f);         // Error of the rounded 1/3

    // Overflow
    Check(Op::FMA, 0x1.fffffep127f, 2.0f, 0.0f);      // Product overflows = Inf
    Check(Op::FMA, 0x1.fffffep127f, 2.0f, -0x1.fffffep127f); // Product overflows but the sum fits
    Check(Op::FMA, 0x1.fffffep127f, 1.0f, 0x1.fffffep127f);  // Sum overflows = Inf

    // Inf and NaN
    Check(Op::FMA, INFINITY, 2.0f, 1.0f);             // Inf * x + c = Inf
    Check(Op::FMA, -INFINITY, 2.0f, 1.0f);            // = -Inf
    Check(Op::FMA, 2.0f, 3.0f, -INFINITY);            // a * b - Inf = -Inf
    Check(Op::FMA, INFINITY, 2.0f, INFINITY);         // Inf + Inf = Inf
    Check(Op::FMA, INFINITY, 2.0f, -INFINITY);        // Inf - Inf = NaN
    Check(Op::FMA, INFINITY, 0.0f, 1.0f);             // Inf * 0 = NaN
    Check(Op::FMA, 0.0f, -INFINITY, 1.0f);            // 0 * Inf = NaN
    Check(Op::FMA, NAN, 1.0f, 1.0f);                  // NaN in a
    Check(Op::FMA, 1.0f, NAN, 1.0f);                  // NaN in b
    Check(Op::FMA, 1.0f, 1.0f, NAN);                  // NaN in c

    return Report("FMA");
}

bool FPUTestRounding()
{
    // ---- Round to nearest, ties to even ----
    fpu.rounding_mode = Rounding::ROUND_NEAREST_EVEN;

    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::Normal), Random(Kind::Normal), Random(Kind::Normal));        // All normal
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::NearOne), Random(Kind::NearOne), Random(Kind::NearOne));     // Product and addend of similar size
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::Denormal), Random(Kind::NearOne), Random(Kind::Denormal));   // Denormal result
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, 1.0f + (rng() % 4096) * 0x1p-12f, 1.0f + (rng() % 4096) * 0x1p-12f, 0.0f); // Short significands: many exact ties
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::AnyBits), Random(Kind::AnyBits), Random(Kind::AnyBits));     // Any values

    Check(Op::FMA, 1.0f, 1.0f, 0x1p-24f);             // 1 + half an ULP: tie, rounds to even (1)
    Check(Op::FMA, 1.0f + 0x1p-23f, 1.0f, 0x1p-24f);  // Tie from an odd value: rounds up to even
    Check(Op::FMA, -1.0f, 1.0f, -0x1p-24f);           // Negative tie: rounds to even (-1)
    Check(Op::FMA, 1.0f, 1.0f, 0x1.000002p-24f);      // Just above the tie: rounds up
    Check(Op::FMA, 0x1.001p0f, 0x1.001p0f, 0.0f);     // Exact product 1 + 2^-11 + 2^-24 is a tie: rounds to even
    Check(Op::FMA, 0x1p-149f, 0.5f, 0.0f);            // Half the smallest denormal: tie, rounds to even (0)
    Check(Op::FMA, 0x1p-149f, 1.5f, 0.0f);            // 1.5 smallest denormals: tie, rounds to even (2)
    Check(Op::FMA, 0x1.fffffep127f, 2.0f, 0.0f);      // Overflow = Inf
    Check(Op::FMA, 2.0f, 3.0f, -6.0f);                // Exact cancellation = +0

    // ---- Round to nearest, ties away from zero ----
    fpu.rounding_mode = Rounding::ROUND_NEAREST_AWAY;

    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::Normal), Random(Kind::Normal), Random(Kind::Normal));        // All normal
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::NearOne), Random(Kind::NearOne), Random(Kind::NearOne));     // Product and addend of similar size
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::Denormal), Random(Kind::NearOne), Random(Kind::Denormal));   // Denormal result
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, 1.0f + (rng() % 4096) * 0x1p-12f, 1.0f + (rng() % 4096) * 0x1p-12f, 0.0f); // Short significands: many exact ties
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::AnyBits), Random(Kind::AnyBits), Random(Kind::AnyBits));     // Any values

    Check(Op::FMA, 1.0f, 1.0f, 0x1p-24f);             // 1 + half an ULP: tie, rounds away (1 + 2^-23)
    Check(Op::FMA, 1.0f + 0x1p-23f, 1.0f, 0x1p-24f);  // Tie from an odd value: rounds away
    Check(Op::FMA, -1.0f, 1.0f, -0x1p-24f);           // Negative tie: rounds away (-1 - 2^-23)
    Check(Op::FMA, 1.0f, 1.0f, 0x1.fffffep-25f);      // Just below the tie: rounds down (1)
    Check(Op::FMA, 0x1.001p0f, 0x1.001p0f, 0.0f);     // Exact product 1 + 2^-11 + 2^-24 is a tie: rounds away
    Check(Op::FMA, 0x1p-149f, 0.5f, 0.0f);            // Half the smallest denormal: tie, rounds away (smallest denormal)
    Check(Op::FMA, -0x1p-149f, 0.5f, 0.0f);           // Negative: rounds away (-smallest denormal)
    Check(Op::FMA, 0x1p-149f, 1.5f, 0.0f);            // 1.5 smallest denormals: tie, rounds away (2)
    Check(Op::FMA, 0x1.fffffep127f, 2.0f, 0.0f);      // Overflow = Inf
    Check(Op::FMA, 2.0f, 3.0f, -6.0f);                // Exact cancellation = +0

    // ---- Round toward zero ----
    fpu.rounding_mode = Rounding::ROUND_TOWARD_ZERO;

    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::Normal), Random(Kind::Normal), Random(Kind::Normal));        // All normal
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::NearOne), Random(Kind::NearOne), Random(Kind::NearOne));     // Product and addend of similar size
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::Denormal), Random(Kind::NearOne), Random(Kind::Denormal));   // Denormal result
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, 1.0f + (rng() % 4096) * 0x1p-12f, 1.0f + (rng() % 4096) * 0x1p-12f, 0.0f); // Short significands: many exact ties
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::AnyBits), Random(Kind::AnyBits), Random(Kind::AnyBits));     // Any values

    Check(Op::FMA, 1.0f, 1.0f, 0x1p-24f);             // Tie: truncates (1)
    Check(Op::FMA, 1.0f, 1.0f, 0x1.fffffep-24f);      // Almost a full ULP: still truncates (1)
    Check(Op::FMA, -1.0f, 1.0f, -0x1.fffffep-24f);    // Negative: truncates toward zero (-1)
    Check(Op::FMA, 1.0f, 1.0f, -0x1p-30f);            // Just below 1: truncates to the float below 1
    Check(Op::FMA, 0x1p-149f, 0.75f, 0.0f);           // Below the smallest denormal: truncates to +0
    Check(Op::FMA, -0x1p-149f, 0.75f, 0.0f);          // Negative: truncates to -0
    Check(Op::FMA, 0x1.fffffep127f, 2.0f, 0.0f);      // Overflow: largest finite instead of Inf
    Check(Op::FMA, -0x1.fffffep127f, 2.0f, 0.0f);     // Negative overflow: -largest finite
    Check(Op::FMA, INFINITY, 2.0f, 0.0f);             // An infinite operand still gives Inf
    Check(Op::FMA, 2.0f, 3.0f, -6.0f);                // Exact cancellation = +0

    // ---- Round up (toward +Inf) ----
    fpu.rounding_mode = Rounding::ROUND_UP;

    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::Normal), Random(Kind::Normal), Random(Kind::Normal));        // All normal
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::NearOne), Random(Kind::NearOne), Random(Kind::NearOne));     // Product and addend of similar size
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::Denormal), Random(Kind::NearOne), Random(Kind::Denormal));   // Denormal result
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, 1.0f + (rng() % 4096) * 0x1p-12f, 1.0f + (rng() % 4096) * 0x1p-12f, 0.0f); // Short significands: many exact ties
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::AnyBits), Random(Kind::AnyBits), Random(Kind::AnyBits));     // Any values

    Check(Op::FMA, 1.0f, 1.0f, 0x1p-30f);             // Just above 1: rounds up (1 + 2^-23)
    Check(Op::FMA, -1.0f, 1.0f, -0x1p-30f);           // Just below -1: rounds up toward zero (-1)
    Check(Op::FMA, 1.0f, 1.0f, 0x1p-24f);             // Tie: rounds up
    Check(Op::FMA, 0x1p-149f, 0x1p-149f, 0.0f);       // Tiny positive product: smallest denormal instead of 0
    Check(Op::FMA, -0x1p-149f, 0x1p-149f, 0.0f);      // Tiny negative product: -0
    Check(Op::FMA, 0x1.fffffep127f, 2.0f, 0.0f);      // Positive overflow = Inf
    Check(Op::FMA, -0x1.fffffep127f, 2.0f, 0.0f);     // Negative overflow: -largest finite
    Check(Op::FMA, 2.0f, 3.0f, -6.0f);                // Exact cancellation = +0
    Check(Op::FMA, 0.0f, 1.0f, -0.0f);                // +0 + -0 = +0

    // ---- Round down (toward -Inf) ----
    fpu.rounding_mode = Rounding::ROUND_DOWN;

    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::Normal), Random(Kind::Normal), Random(Kind::Normal));        // All normal
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::NearOne), Random(Kind::NearOne), Random(Kind::NearOne));     // Product and addend of similar size
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::Denormal), Random(Kind::NearOne), Random(Kind::Denormal));   // Denormal result
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, 1.0f + (rng() % 4096) * 0x1p-12f, 1.0f + (rng() % 4096) * 0x1p-12f, 0.0f); // Short significands: many exact ties
    for (int i = 0; i < 100000; ++i) Check(Op::FMA, Random(Kind::AnyBits), Random(Kind::AnyBits), Random(Kind::AnyBits));     // Any values

    Check(Op::FMA, 1.0f, 1.0f, -0x1p-30f);            // Just below 1: rounds down (1 - 2^-24)
    Check(Op::FMA, -1.0f, 1.0f, 0x1p-30f);            // Just above -1: rounds down (-1)
    Check(Op::FMA, -1.0f, 1.0f, -0x1p-24f);           // Negative tie: rounds down (-1 - 2^-23)
    Check(Op::FMA, 0x1p-149f, 0x1p-149f, 0.0f);       // Tiny positive product: +0
    Check(Op::FMA, -0x1p-149f, 0x1p-149f, 0.0f);      // Tiny negative product: -smallest denormal instead of -0
    Check(Op::FMA, 0x1.fffffep127f, 2.0f, 0.0f);      // Positive overflow: largest finite
    Check(Op::FMA, -0x1.fffffep127f, 2.0f, 0.0f);     // Negative overflow = -Inf
    Check(Op::FMA, 2.0f, 3.0f, -6.0f);                // Exact cancellation = -0 when rounding down
    Check(Op::FMA, 0.0f, 1.0f, -0.0f);                // +0 + -0 = -0 when rounding down
    Check(Op::MUL, 0.0f, 5.0f);                       // MUL keeps +0 * x = +0 (its addend is a zero of the product's sign)
    Check(Op::MUL, -0.0f, 5.0f);                      // and -0 * x = -0

    fpu.rounding_mode = Rounding::ROUND_NEAREST_EVEN; // Restore the default for the other tests
    return Report("rounding modes (FMA)");
}

bool FPUTestNeg()
{
    // Random values
    for (int i = 0; i < 100000; ++i) Check(Op::NEG, Random(Kind::Normal));    // Normal
    for (int i = 0; i < 100000; ++i) Check(Op::NEG, Random(Kind::Denormal));  // Denormal
    for (int i = 0; i < 100000; ++i) Check(Op::NEG, Random(Kind::AnyBits));   // Any values

    // Special values
    Check(Op::NEG, 0.0f);                             // +0 = -0
    Check(Op::NEG, -0.0f);                            // -0 = +0
    Check(Op::NEG, 0x1p-149f);                        // Smallest denormal
    Check(Op::NEG, -0x1.fffffcp-127f);                // Largest denormal
    Check(Op::NEG, 0x1.fffffep127f);                  // Largest finite
    Check(Op::NEG, INFINITY);                         // Inf = -Inf
    Check(Op::NEG, -INFINITY);                        // -Inf = Inf
    Check(Op::NEG, NAN);                              // NaN: only the sign flips
    Check(Op::NEG, -NAN);

    return Report("NEG");
}

bool FPUTestAbs()
{
    // Random values
    for (int i = 0; i < 100000; ++i) Check(Op::ABS, Random(Kind::Normal));    // Normal
    for (int i = 0; i < 100000; ++i) Check(Op::ABS, Random(Kind::Denormal));  // Denormal
    for (int i = 0; i < 100000; ++i) Check(Op::ABS, Random(Kind::AnyBits));   // Any values

    // Special values
    Check(Op::ABS, 0.0f);                             // +0 = +0
    Check(Op::ABS, -0.0f);                            // -0 = +0
    Check(Op::ABS, -0x1p-149f);                       // Smallest denormal
    Check(Op::ABS, -0x1.fffffcp-127f);                // Largest denormal
    Check(Op::ABS, -0x1.fffffep127f);                 // Largest finite
    Check(Op::ABS, INFINITY);                         // Inf = Inf
    Check(Op::ABS, -INFINITY);                        // -Inf = Inf
    Check(Op::ABS, NAN);                              // NaN: only the sign is cleared
    Check(Op::ABS, -NAN);

    return Report("ABS");
}

bool FPUTestCVTFI()
{
    // ---- RINT: nearest, ties to even ----
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::RINT, std::ldexp(Random(Kind::NearOne), rng() % 33));               // Up to 2^34: in range and saturating
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::RINT, (float)((int)(rng() % 2001) - 1000) + 0.5f);                   // Exactly halfway between integers
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::RINT, Random(Kind::Normal));                                         // Any magnitude
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::RINT, Random(Kind::Denormal));                                       // Denormals
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::RINT, Random(Kind::AnyBits));                                        // Any values
    Check(Op::CVTFI, Convert::RINT, 2.5f);              // Halfway = 2
    Check(Op::CVTFI, Convert::RINT, -2.5f);             // Negative halfway = -2
    Check(Op::CVTFI, Convert::RINT, 3.5f);              // Halfway, odd integer below = 4
    Check(Op::CVTFI, Convert::RINT, 2.4f);              // Below halfway = 2
    Check(Op::CVTFI, Convert::RINT, -2.6f);             // Negative, past halfway = -3
    Check(Op::CVTFI, Convert::RINT, 0.5f);              // Halfway to 1 = 0
    Check(Op::CVTFI, Convert::RINT, -0.5f);             // Halfway to -1 = 0
    Check(Op::CVTFI, Convert::RINT, 0x1p-149f);         // Smallest denormal = 0
    Check(Op::CVTFI, Convert::RINT, -0x1p-149f);        // Negative smallest denormal = 0
    Check(Op::CVTFI, Convert::RINT, -0.0f);             // = 0 (an int has no -0)
    Check(Op::CVTFI, Convert::RINT, 0.99999994f);       // Largest float below 1 = 1
    Check(Op::CVTFI, Convert::RINT, 2147483520.0f);     // Largest float below 2^31 = 2147483520 (exact)
    Check(Op::CVTFI, Convert::RINT, 2147483648.0f);     // 2^31 = INT32_MAX (saturates)
    Check(Op::CVTFI, Convert::RINT, -2147483648.0f);    // -2^31 = INT32_MIN (exact)
    Check(Op::CVTFI, Convert::RINT, -2147483904.0f);    // Below -2^31 = INT32_MIN (saturates)
    Check(Op::CVTFI, Convert::RINT, INFINITY);          // = INT32_MAX (saturates)
    Check(Op::CVTFI, Convert::RINT, -INFINITY);         // = INT32_MIN (saturates)
    Check(Op::CVTFI, Convert::RINT, NAN);               // = 0

    // ---- ROUND: nearest, ties away from zero ----
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::ROUND, std::ldexp(Random(Kind::NearOne), rng() % 33));               // Up to 2^34: in range and saturating
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::ROUND, (float)((int)(rng() % 2001) - 1000) + 0.5f);                   // Exactly halfway between integers
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::ROUND, Random(Kind::Normal));                                         // Any magnitude
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::ROUND, Random(Kind::Denormal));                                       // Denormals
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::ROUND, Random(Kind::AnyBits));                                        // Any values
    Check(Op::CVTFI, Convert::ROUND, 2.5f);             // Halfway = 3
    Check(Op::CVTFI, Convert::ROUND, -2.5f);            // Negative halfway = -3
    Check(Op::CVTFI, Convert::ROUND, 3.5f);             // Halfway, odd integer below = 4
    Check(Op::CVTFI, Convert::ROUND, 2.4f);             // Below halfway = 2
    Check(Op::CVTFI, Convert::ROUND, -2.6f);            // Negative, past halfway = -3
    Check(Op::CVTFI, Convert::ROUND, 0.5f);             // Halfway to 1 = 1
    Check(Op::CVTFI, Convert::ROUND, -0.5f);            // Halfway to -1 = -1
    Check(Op::CVTFI, Convert::ROUND, 0x1p-149f);        // Smallest denormal = 0
    Check(Op::CVTFI, Convert::ROUND, -0x1p-149f);       // Negative smallest denormal = 0
    Check(Op::CVTFI, Convert::ROUND, -0.0f);            // = 0 (an int has no -0)
    Check(Op::CVTFI, Convert::ROUND, 0.99999994f);      // Largest float below 1 = 1
    Check(Op::CVTFI, Convert::ROUND, 2147483520.0f);    // Largest float below 2^31 = 2147483520 (exact)
    Check(Op::CVTFI, Convert::ROUND, 2147483648.0f);    // 2^31 = INT32_MAX (saturates)
    Check(Op::CVTFI, Convert::ROUND, -2147483648.0f);   // -2^31 = INT32_MIN (exact)
    Check(Op::CVTFI, Convert::ROUND, -2147483904.0f);   // Below -2^31 = INT32_MIN (saturates)
    Check(Op::CVTFI, Convert::ROUND, INFINITY);         // = INT32_MAX (saturates)
    Check(Op::CVTFI, Convert::ROUND, -INFINITY);        // = INT32_MIN (saturates)
    Check(Op::CVTFI, Convert::ROUND, NAN);              // = 0

    // ---- TRUNC: toward zero ----
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::TRUNC, std::ldexp(Random(Kind::NearOne), rng() % 33));               // Up to 2^34: in range and saturating
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::TRUNC, (float)((int)(rng() % 2001) - 1000) + 0.5f);                   // Exactly halfway between integers
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::TRUNC, Random(Kind::Normal));                                         // Any magnitude
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::TRUNC, Random(Kind::Denormal));                                       // Denormals
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::TRUNC, Random(Kind::AnyBits));                                        // Any values
    Check(Op::CVTFI, Convert::TRUNC, 2.5f);             // Halfway = 2
    Check(Op::CVTFI, Convert::TRUNC, -2.5f);            // Negative halfway = -2
    Check(Op::CVTFI, Convert::TRUNC, 3.5f);             // Halfway, odd integer below = 3
    Check(Op::CVTFI, Convert::TRUNC, 2.4f);             // Below halfway = 2
    Check(Op::CVTFI, Convert::TRUNC, -2.6f);            // Negative, past halfway = -2
    Check(Op::CVTFI, Convert::TRUNC, 0.5f);             // Halfway to 1 = 0
    Check(Op::CVTFI, Convert::TRUNC, -0.5f);            // Halfway to -1 = 0
    Check(Op::CVTFI, Convert::TRUNC, 0x1p-149f);        // Smallest denormal = 0
    Check(Op::CVTFI, Convert::TRUNC, -0x1p-149f);       // Negative smallest denormal = 0
    Check(Op::CVTFI, Convert::TRUNC, -0.0f);            // = 0 (an int has no -0)
    Check(Op::CVTFI, Convert::TRUNC, 0.99999994f);      // Largest float below 1 = 0
    Check(Op::CVTFI, Convert::TRUNC, 2147483520.0f);    // Largest float below 2^31 = 2147483520 (exact)
    Check(Op::CVTFI, Convert::TRUNC, 2147483648.0f);    // 2^31 = INT32_MAX (saturates)
    Check(Op::CVTFI, Convert::TRUNC, -2147483648.0f);   // -2^31 = INT32_MIN (exact)
    Check(Op::CVTFI, Convert::TRUNC, -2147483904.0f);   // Below -2^31 = INT32_MIN (saturates)
    Check(Op::CVTFI, Convert::TRUNC, INFINITY);         // = INT32_MAX (saturates)
    Check(Op::CVTFI, Convert::TRUNC, -INFINITY);        // = INT32_MIN (saturates)
    Check(Op::CVTFI, Convert::TRUNC, NAN);              // = 0

    // ---- FLOOR: toward -Inf ----
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::FLOOR, std::ldexp(Random(Kind::NearOne), rng() % 33));               // Up to 2^34: in range and saturating
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::FLOOR, (float)((int)(rng() % 2001) - 1000) + 0.5f);                   // Exactly halfway between integers
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::FLOOR, Random(Kind::Normal));                                         // Any magnitude
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::FLOOR, Random(Kind::Denormal));                                       // Denormals
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::FLOOR, Random(Kind::AnyBits));                                        // Any values
    Check(Op::CVTFI, Convert::FLOOR, 2.5f);             // Halfway = 2
    Check(Op::CVTFI, Convert::FLOOR, -2.5f);            // Negative halfway = -3
    Check(Op::CVTFI, Convert::FLOOR, 3.5f);             // Halfway, odd integer below = 3
    Check(Op::CVTFI, Convert::FLOOR, 2.4f);             // Below halfway = 2
    Check(Op::CVTFI, Convert::FLOOR, -2.6f);            // Negative, past halfway = -3
    Check(Op::CVTFI, Convert::FLOOR, 0.5f);             // Halfway to 1 = 0
    Check(Op::CVTFI, Convert::FLOOR, -0.5f);            // Halfway to -1 = -1
    Check(Op::CVTFI, Convert::FLOOR, 0x1p-149f);        // Smallest denormal = 0
    Check(Op::CVTFI, Convert::FLOOR, -0x1p-149f);       // Negative smallest denormal = -1
    Check(Op::CVTFI, Convert::FLOOR, -0.0f);            // = 0 (an int has no -0)
    Check(Op::CVTFI, Convert::FLOOR, 0.99999994f);      // Largest float below 1 = 0
    Check(Op::CVTFI, Convert::FLOOR, 2147483520.0f);    // Largest float below 2^31 = 2147483520 (exact)
    Check(Op::CVTFI, Convert::FLOOR, 2147483648.0f);    // 2^31 = INT32_MAX (saturates)
    Check(Op::CVTFI, Convert::FLOOR, -2147483648.0f);   // -2^31 = INT32_MIN (exact)
    Check(Op::CVTFI, Convert::FLOOR, -2147483904.0f);   // Below -2^31 = INT32_MIN (saturates)
    Check(Op::CVTFI, Convert::FLOOR, INFINITY);         // = INT32_MAX (saturates)
    Check(Op::CVTFI, Convert::FLOOR, -INFINITY);        // = INT32_MIN (saturates)
    Check(Op::CVTFI, Convert::FLOOR, NAN);              // = 0

    // ---- CEIL: toward +Inf ----
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::CEIL, std::ldexp(Random(Kind::NearOne), rng() % 33));               // Up to 2^34: in range and saturating
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::CEIL, (float)((int)(rng() % 2001) - 1000) + 0.5f);                   // Exactly halfway between integers
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::CEIL, Random(Kind::Normal));                                         // Any magnitude
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::CEIL, Random(Kind::Denormal));                                       // Denormals
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::CEIL, Random(Kind::AnyBits));                                        // Any values
    Check(Op::CVTFI, Convert::CEIL, 2.5f);              // Halfway = 3
    Check(Op::CVTFI, Convert::CEIL, -2.5f);             // Negative halfway = -2
    Check(Op::CVTFI, Convert::CEIL, 3.5f);              // Halfway, odd integer below = 4
    Check(Op::CVTFI, Convert::CEIL, 2.4f);              // Below halfway = 3
    Check(Op::CVTFI, Convert::CEIL, -2.6f);             // Negative, past halfway = -2
    Check(Op::CVTFI, Convert::CEIL, 0.5f);              // Halfway to 1 = 1
    Check(Op::CVTFI, Convert::CEIL, -0.5f);             // Halfway to -1 = 0
    Check(Op::CVTFI, Convert::CEIL, 0x1p-149f);         // Smallest denormal = 1
    Check(Op::CVTFI, Convert::CEIL, -0x1p-149f);        // Negative smallest denormal = 0
    Check(Op::CVTFI, Convert::CEIL, -0.0f);             // = 0 (an int has no -0)
    Check(Op::CVTFI, Convert::CEIL, 0.99999994f);       // Largest float below 1 = 1
    Check(Op::CVTFI, Convert::CEIL, 2147483520.0f);     // Largest float below 2^31 = 2147483520 (exact)
    Check(Op::CVTFI, Convert::CEIL, 2147483648.0f);     // 2^31 = INT32_MAX (saturates)
    Check(Op::CVTFI, Convert::CEIL, -2147483648.0f);    // -2^31 = INT32_MIN (exact)
    Check(Op::CVTFI, Convert::CEIL, -2147483904.0f);    // Below -2^31 = INT32_MIN (saturates)
    Check(Op::CVTFI, Convert::CEIL, INFINITY);          // = INT32_MAX (saturates)
    Check(Op::CVTFI, Convert::CEIL, -INFINITY);         // = INT32_MIN (saturates)
    Check(Op::CVTFI, Convert::CEIL, NAN);               // = 0

    // ---- CURRENT: follows the rounding_mode register ----
    fpu.rounding_mode = Rounding::ROUND_DOWN;
    for (int i = 0; i < 100000; ++i) Check(Op::CVTFI, Convert::CURRENT, std::ldexp(Random(Kind::NearOne), rng() % 33));               // Up to 2^34: in range and saturating
    Check(Op::CVTFI, Convert::CURRENT, -2.5f);                 // Register rounds down = -3
    fpu.rounding_mode = Rounding::ROUND_UP;
    Check(Op::CVTFI, Convert::CURRENT, 2.1f);                  // Register rounds up = 3
    fpu.rounding_mode = Rounding::ROUND_TOWARD_ZERO;
    Check(Op::CVTFI, Convert::CURRENT, -2.9f);                 // Register rounds toward zero = -2
    fpu.rounding_mode = Rounding::ROUND_NEAREST_AWAY;
    Check(Op::CVTFI, Convert::CURRENT, 2.5f);                  // Register rounds ties away = 3
    fpu.rounding_mode = Rounding::ROUND_NEAREST_EVEN;
    Check(Op::CVTFI, Convert::CURRENT, 2.5f);                  // Register rounds ties to even = 2

    return Report("CVTFI");
}

bool FPUTestCVTIF()
{
    // ---- RINT: nearest, ties to even ----
    for (int i = 0; i < 100000; ++i) Check(Op::CVTIF, Convert::RINT, (int32_t)rng());                                     // Any int32 (most need rounding)
    for (int i = 0; i < 100000; ++i) Check(Op::CVTIF, Convert::RINT, (int32_t)(rng() % 100000) - 50000);                  // Small: exact
    for (int i = 0; i < 100000; ++i) Check(Op::CVTIF, Convert::RINT, (int32_t)(0x1000001 + 2 * (rng() % 0x800000)));      // Odd 25-bit ints: exact ties
    for (int i = 0; i < 100000; ++i) Check(Op::CVTIF, Convert::RINT, -(int32_t)(0x1000001 + 2 * (rng() % 0x800000)));     // Negative ties
    Check(Op::CVTIF, Convert::RINT, 0);                 // = +0
    Check(Op::CVTIF, Convert::RINT, -1);                // = -1.0
    Check(Op::CVTIF, Convert::RINT, 16777216);          // 2^24 (exact)
    Check(Op::CVTIF, Convert::RINT, 16777217);          // 2^24 + 1, halfway = 16777216
    Check(Op::CVTIF, Convert::RINT, 16777219);          // 2^24 + 3, halfway, odd float below = 16777220
    Check(Op::CVTIF, Convert::RINT, -16777217);         // Negative halfway = -16777216
    Check(Op::CVTIF, Convert::RINT, 33554435);          // 2^25 + 3, past halfway = 33554436
    Check(Op::CVTIF, Convert::RINT, INT32_MAX);         // = 2^31
    Check(Op::CVTIF, Convert::RINT, INT32_MIN);         // = -2^31 (exact)

    // ---- ROUND: nearest, ties away from zero ----
    for (int i = 0; i < 100000; ++i) Check(Op::CVTIF, Convert::ROUND, (int32_t)rng());                                     // Any int32 (most need rounding)
    for (int i = 0; i < 100000; ++i) Check(Op::CVTIF, Convert::ROUND, (int32_t)(rng() % 100000) - 50000);                  // Small: exact
    for (int i = 0; i < 100000; ++i) Check(Op::CVTIF, Convert::ROUND, (int32_t)(0x1000001 + 2 * (rng() % 0x800000)));      // Odd 25-bit ints: exact ties
    for (int i = 0; i < 100000; ++i) Check(Op::CVTIF, Convert::ROUND, -(int32_t)(0x1000001 + 2 * (rng() % 0x800000)));     // Negative ties
    Check(Op::CVTIF, Convert::ROUND, 0);                // = +0
    Check(Op::CVTIF, Convert::ROUND, -1);               // = -1.0
    Check(Op::CVTIF, Convert::ROUND, 16777216);         // 2^24 (exact)
    Check(Op::CVTIF, Convert::ROUND, 16777217);         // 2^24 + 1, halfway = 16777218
    Check(Op::CVTIF, Convert::ROUND, 16777219);         // 2^24 + 3, halfway, odd float below = 16777220
    Check(Op::CVTIF, Convert::ROUND, -16777217);        // Negative halfway = -16777218
    Check(Op::CVTIF, Convert::ROUND, 33554435);         // 2^25 + 3, past halfway = 33554436
    Check(Op::CVTIF, Convert::ROUND, INT32_MAX);        // = 2^31
    Check(Op::CVTIF, Convert::ROUND, INT32_MIN);        // = -2^31 (exact)

    // ---- TRUNC: toward zero ----
    for (int i = 0; i < 100000; ++i) Check(Op::CVTIF, Convert::TRUNC, (int32_t)rng());                                     // Any int32 (most need rounding)
    for (int i = 0; i < 100000; ++i) Check(Op::CVTIF, Convert::TRUNC, (int32_t)(rng() % 100000) - 50000);                  // Small: exact
    for (int i = 0; i < 100000; ++i) Check(Op::CVTIF, Convert::TRUNC, (int32_t)(0x1000001 + 2 * (rng() % 0x800000)));      // Odd 25-bit ints: exact ties
    for (int i = 0; i < 100000; ++i) Check(Op::CVTIF, Convert::TRUNC, -(int32_t)(0x1000001 + 2 * (rng() % 0x800000)));     // Negative ties
    Check(Op::CVTIF, Convert::TRUNC, 0);                // = +0
    Check(Op::CVTIF, Convert::TRUNC, -1);               // = -1.0
    Check(Op::CVTIF, Convert::TRUNC, 16777216);         // 2^24 (exact)
    Check(Op::CVTIF, Convert::TRUNC, 16777217);         // 2^24 + 1, halfway = 16777216
    Check(Op::CVTIF, Convert::TRUNC, 16777219);         // 2^24 + 3, halfway, odd float below = 16777218
    Check(Op::CVTIF, Convert::TRUNC, -16777217);        // Negative halfway = -16777216
    Check(Op::CVTIF, Convert::TRUNC, 33554435);         // 2^25 + 3, past halfway = 33554432
    Check(Op::CVTIF, Convert::TRUNC, INT32_MAX);        // = 2147483520
    Check(Op::CVTIF, Convert::TRUNC, INT32_MIN);        // = -2^31 (exact)

    // ---- FLOOR: toward -Inf ----
    for (int i = 0; i < 100000; ++i) Check(Op::CVTIF, Convert::FLOOR, (int32_t)rng());                                     // Any int32 (most need rounding)
    for (int i = 0; i < 100000; ++i) Check(Op::CVTIF, Convert::FLOOR, (int32_t)(rng() % 100000) - 50000);                  // Small: exact
    for (int i = 0; i < 100000; ++i) Check(Op::CVTIF, Convert::FLOOR, (int32_t)(0x1000001 + 2 * (rng() % 0x800000)));      // Odd 25-bit ints: exact ties
    for (int i = 0; i < 100000; ++i) Check(Op::CVTIF, Convert::FLOOR, -(int32_t)(0x1000001 + 2 * (rng() % 0x800000)));     // Negative ties
    Check(Op::CVTIF, Convert::FLOOR, 0);                // = +0
    Check(Op::CVTIF, Convert::FLOOR, -1);               // = -1.0
    Check(Op::CVTIF, Convert::FLOOR, 16777216);         // 2^24 (exact)
    Check(Op::CVTIF, Convert::FLOOR, 16777217);         // 2^24 + 1, halfway = 16777216
    Check(Op::CVTIF, Convert::FLOOR, 16777219);         // 2^24 + 3, halfway, odd float below = 16777218
    Check(Op::CVTIF, Convert::FLOOR, -16777217);        // Negative halfway = -16777218
    Check(Op::CVTIF, Convert::FLOOR, 33554435);         // 2^25 + 3, past halfway = 33554432
    Check(Op::CVTIF, Convert::FLOOR, INT32_MAX);        // = 2147483520
    Check(Op::CVTIF, Convert::FLOOR, INT32_MIN);        // = -2^31 (exact)

    // ---- CEIL: toward +Inf ----
    for (int i = 0; i < 100000; ++i) Check(Op::CVTIF, Convert::CEIL, (int32_t)rng());                                     // Any int32 (most need rounding)
    for (int i = 0; i < 100000; ++i) Check(Op::CVTIF, Convert::CEIL, (int32_t)(rng() % 100000) - 50000);                  // Small: exact
    for (int i = 0; i < 100000; ++i) Check(Op::CVTIF, Convert::CEIL, (int32_t)(0x1000001 + 2 * (rng() % 0x800000)));      // Odd 25-bit ints: exact ties
    for (int i = 0; i < 100000; ++i) Check(Op::CVTIF, Convert::CEIL, -(int32_t)(0x1000001 + 2 * (rng() % 0x800000)));     // Negative ties
    Check(Op::CVTIF, Convert::CEIL, 0);                 // = +0
    Check(Op::CVTIF, Convert::CEIL, -1);                // = -1.0
    Check(Op::CVTIF, Convert::CEIL, 16777216);          // 2^24 (exact)
    Check(Op::CVTIF, Convert::CEIL, 16777217);          // 2^24 + 1, halfway = 16777218
    Check(Op::CVTIF, Convert::CEIL, 16777219);          // 2^24 + 3, halfway, odd float below = 16777220
    Check(Op::CVTIF, Convert::CEIL, -16777217);         // Negative halfway = -16777216
    Check(Op::CVTIF, Convert::CEIL, 33554435);          // 2^25 + 3, past halfway = 33554436
    Check(Op::CVTIF, Convert::CEIL, INT32_MAX);         // = 2^31
    Check(Op::CVTIF, Convert::CEIL, INT32_MIN);         // = -2^31 (exact)

    // ---- CURRENT: follows the rounding_mode register ----
    fpu.rounding_mode = Rounding::ROUND_UP;
    for (int i = 0; i < 100000; ++i) Check(Op::CVTIF, Convert::CURRENT, (int32_t)rng());                                     // Any int32 (most need rounding)
    Check(Op::CVTIF, Convert::CURRENT, 16777217);              // Register rounds up = 16777218
    fpu.rounding_mode = Rounding::ROUND_DOWN;
    Check(Op::CVTIF, Convert::CURRENT, -16777217);             // Register rounds down = -16777218
    fpu.rounding_mode = Rounding::ROUND_NEAREST_AWAY;
    Check(Op::CVTIF, Convert::CURRENT, 16777217);              // Register rounds ties away = 16777218
    fpu.rounding_mode = Rounding::ROUND_NEAREST_EVEN;
    Check(Op::CVTIF, Convert::CURRENT, 16777217);              // Register rounds ties to even = 16777216

    return Report("CVTIF");
}

bool FPUTest()
{
    std::cout << "Running FPU tests..." << std::endl;
    int passed = 0;
    passed += FPUTestAdd();
    passed += FPUTestSub();
    passed += FPUTestMul();
    passed += FPUTestFMA();
    passed += FPUTestRounding();
    passed += FPUTestNeg();
    passed += FPUTestAbs();
    passed += FPUTestCVTFI();
    passed += FPUTestCVTIF();
    std::cout << "FPU tests: " << passed << "/9 passed" << std::endl;
    return passed == 9;
}
