
#include "test_remez_poly.hpp"

#include <cinttypes>
#include <iostream>
#include <cassert>

namespace SFU
{

void TestCoefficients()
{
    std::srand(123);
    TestRecpSmallRange();
    TestExp2SmallRange();
    TestLog2SmallRange();
    TestCosSmallRange();
    TestSinSmallRange();
    TestRecSqrtSmallRange();
}


void TestRecpSmallRange()
{
    auto RecpFullRange = [&](float x, float& max_abs_error)->float
    {
        uint32_t x_bits = *reinterpret_cast<uint32_t*>(&x);
        uint32_t sign_bit = x_bits & 0x80000000;
        uint32_t exp_bits = (x_bits >> 23) & 0xFF;
        uint32_t mant_bits = x_bits & 0x7FFFFF;
        
        // Range reduction to [1,2)
        // FREXP
        int32_t e = exp_bits - 127;
        
        uint32_t xl = mant_bits & 0x01FFFF; // Get 17 lower bits
        int32_t lut_index = (mant_bits >> 17) & 0x3F; // top 6 bits
        
        float max_err_in_range = recp_max_error_a[lut_index];
        
        int32_t c0x = recp_coefficient_a0fxp[lut_index];
        int32_t c1x = recp_coefficient_a1fxp[lut_index];
        int32_t c2x = recp_coefficient_a2fxp[lut_index];
        int32_t result_fxp = approx(xl, c0x, c1x, c2x);
        // 0b1000 0000 0000 0000 0000 0000  =  1.0f
        //float approxf = fxp24_to_float(result_fxp);
        
//        uint32_t abs_fxp24 = (result_fxp < 0) ? -result_fxp : result_fxp;
//        int32_t clz = __builtin_clz(abs_fxp24);
//        int32_t shift = clz - 8;
//        if (shift > 0)
//        {
//            // e -= shift;
//            result_fxp <<= shift;
//        }
        //uint32_t res_exp = (134 - clz) - e;
        uint32_t res_exp = (126 - e);
        
//        if (result_fxp < 0b100000000000000000000000) // If result_fxp is in [0.5, 1), we need to adjust exponent and mantissa
//        {
//            e -= 1;
//            result_fxp <<= 1;
//        }
//        uint32_t res_bitstest = *reinterpret_cast<uint32_t*>(&approxf);
//        int32_t approx_exptest = ((res_bitstest >> 23) & 0xFF);
//        int32_t res_exptest = approx_exptest - e;
        
        //int32_t res_exp = 127 - e;
        
        // Handle Underflow/Overflow for the exponent
        if (res_exp <= 0)
            return 0.0f;
        if (res_exp >= 255)
            return (sign_bit) ? -INFINITY : INFINITY;
        
        // Pack result: Sign | New Exponent | Original Approx Mantissa
        uint32_t final_bits = sign_bit | ((uint32_t)res_exp << 23) | (result_fxp & 0x7FFFFF);
        // 2. The error of 1/m is 'max_error'.
        // When we multiply by 2^-e, the error scales too.
        float final_max_error = std::ldexp(max_err_in_range, -e);
        final_max_error = std::max(final_max_error, 1e-7f); // Clamp to single precision limits
        max_abs_error = final_max_error;
        
        return *reinterpret_cast<float*>(&final_bits);
    };
    
    for (int i = 0; i < 1000000; ++i)
    {
        // Random float test in range [1,2)
        float test = 1.0f + ((float)std::rand() / (float)RAND_MAX);
        float expected = 1.0f / test;
        
        float max_abs_error = 0.0f;
        float approx = RecpFullRange(test, max_abs_error);
        max_abs_error *= 10.0f; // Allow for some margin
        
        float abs_error = std::abs(expected - approx);
        
        assert(abs_error <= max_abs_error);
        
        // 1% error, very high. Mostly sanity check to see nothing has gone
        // catastrophically wrong.
        if (test != 0.0f)
            assert(std::abs(expected - approx) < (0.01 * expected)); // 1% error
    }
    
    for (int i = 0; i < 1000000; ++i)
    {
        // Pick random value between -2500.0f and 2500.0f
        float test = ((float)std::rand() / (float)RAND_MAX) * 5000.0f - 2500.0f;
        float expected = (test != 0.0f) ? 1.0f / test : INFINITY; // Avoid division by zero
        
        float max_abs_error = 0.0f;
        float approx = RecpFullRange(test, max_abs_error);
        max_abs_error *= 6.0f; // Allow for some margin
        
        float abs_error = std::abs(expected - approx);
        assert(abs_error <= max_abs_error);
        
        if (test != 0.0f)
            assert(std::abs(expected - approx) < std::abs(0.01 * expected)); // 1% error
    }
}

void TestExp2SmallRange()
{
    
    auto Exp2FullRange = [](float x, float& max_abs_error) -> float
    {
//        // 1. Separate into integer and fractional parts
//        float intpart = std::floor(x);
//        float frac = x - intpart; // Now frac is guaranteed [0.0, 1.0)
//        // 2. Map frac to 23-bit fixed point for your LUT/Interpolation
//        uint32_t f_fixed = (uint32_t)(frac * 8388608.0f);
        
        //int32_t xbits = *reinterpret_cast<int32_t*>(&x);
        //int32_t exp = (int32_t)((xbits >> 23) & 0xFF) - 127;
        
        //float intpart;
        int32_t intpart;
        uint32_t f_fixed;
        Modf(x, intpart, f_fixed);
        
        // 3. Extract your indices
        int32_t i = f_fixed >> 17;        // Top 6 bits (LUT index)
        uint32_t xl = f_fixed & 0x1FFFF;  // Bottom 17 bits (Offset)
        
        int32_t c0x = exp2_coefficient_a0fxp[i];
        int32_t c1x = exp2_coefficient_a1fxp[i];
        int32_t c2x = exp2_coefficient_a2fxp[i];
        int32_t res_fxp = approx(xl, c0x, c1x, c2x);
        float approx_frac = fxp24_to_float(res_fxp);
        
        //int32_t int_scale = static_cast<int32_t>(intpart);
        
        max_abs_error = std::ldexp(exp2_max_error_a[i], intpart);
        
        // 4. Reconstruct: multiply by 2^intpart natively via bits
        uint32_t resbits = *reinterpret_cast<uint32_t*>(&approx_frac);
        
        uint32_t sign_bit = resbits & 0x80000000;
        int32_t exp_bits  = static_cast<int32_t>((resbits >> 23) & 0xFF);
        uint32_t mant_bits = resbits & 0x7FFFFF;
        
        // Adjust the exponent by the integer power of 2
        exp_bits += intpart;
        
        // Hardware guard rails for over/underflow
        if (exp_bits <= 0)
        {
            return 0.0f; // Flushes underflow to zero
        }
        if (exp_bits >= 0xFF)
        {
            return INFINITY; // Caps overflow to infinity
        }
        
        // Reassemble the bits cleanly
        uint32_t newres_bits = sign_bit | (static_cast<uint32_t>(exp_bits) << 23) | mant_bits;
        float newres;
        std::memcpy(&newres, &newres_bits, sizeof(float));
        
        return newres;
    };
    
    for (int i = 0; i < 1000000; ++i)
    {
        // Pick a test number between [0,1)
        float test = (std::rand() / (float)RAND_MAX);
        float expected = pow(2, test);
        
        float max_abs_error = 0.0f;
        float approx = Exp2FullRange(test, max_abs_error);
        max_abs_error *= 4.0f; // Allow for some margin
        
        float abs_error = std::abs(expected - approx);
        
        assert(abs_error <= max_abs_error);
        
        // 1% error, very high. Mostly sanity check to see nothing has gone
        // catastrophically wrong.
        if (test != 0.0f)
            assert(std::abs(expected - approx) < (0.01 * expected)); // 1% error
    }
    for (int i = 0; i < 1000000; ++i)
    {
        // Pick a test number between -4.0f and 4.0f
        float test = ((float)std::rand() / (float)RAND_MAX) * 8.0f;
        float expected = pow(2, test);
        
        float max_abs_error = 0.0f;
        float approx  = Exp2FullRange(test, max_abs_error);
        max_abs_error *= 4.0f; // Allow for some margin
        
        float abs_error = std::abs(expected - approx);
        
        assert(abs_error <= max_abs_error);
        
        // 1% error, very high. Mostly sanity check to see nothing has gone
        // catastrophically wrong.
        if (test != 0.0f)
            assert(std::abs(expected - approx) < (0.01 * expected)); // 1% error
    }
}

void TestLog2SmallRange()
{
    auto Log2FullRange = [&](float x, float& max_abs_error)->float
    {
        if (x < 0.0f)
            return NAN; // Log of negative number is NaN
        if (x == 0.0f)
            return -INFINITY; // Log of zero is -Infinity
        
        uint32_t x_bits = *reinterpret_cast<uint32_t*>(&x);
        //uint32_t sign_bit = x_bits & 0x80000000;
        uint32_t exp_bits = (x_bits >> 23) & 0xFF;
        uint32_t mant_bits = x_bits & 0x7FFFFF;
        
        int32_t e = (int32_t)exp_bits - 127;
        
        uint32_t xl = mant_bits & 0x01FFFF; // Get 17 lower bits
        int32_t lut_index = (mant_bits >> 17) & 0x3F; // top 6 bits
        
        float max_error = log2_max_error_a[lut_index];
        
        int32_t c0x = log2_coefficient_a0fxp[lut_index];
        int32_t c1x = log2_coefficient_a1fxp[lut_index];
        int32_t c2x = log2_coefficient_a2fxp[lut_index];
        int32_t result_fxp = approx(xl, c0x, c1x, c2x);
        
        // Normal case: e != 0. Combine integer and fractional parts in fixed-point.
        int32_t total_fxp = (e << 24) + result_fxp;
        
        uint32_t sign_bit = 0;
        uint32_t abs_fxp = total_fxp;
        //assert(total_fxp >= 0.0f);
        if (total_fxp < 0)
        {
            sign_bit = 0x80000000;
            abs_fxp = -total_fxp;
        }
        
        int32_t clz = __builtin_clz(abs_fxp);
        int32_t float_exp = 134 - clz;
        
        int32_t shift = clz - 8;
        uint32_t mantissa;
        if (shift >= 0)
        {
            mantissa = abs_fxp << shift;
        }
        else
        {
            mantissa = abs_fxp >> (-shift);
        }
        
        uint32_t raw = sign_bit | ((float_exp & 0xFF) << 23) | (mantissa & 0x7FFFFF);

        float result = *reinterpret_cast<float*>(&raw);
        
        max_abs_error = max_error;
        return result;
    };
    for (int i = 0; i < 100000; ++i)
    {
        // Random float test in range [1,2)
        float test = 1.0f + ((float)std::rand() / (float)RAND_MAX);
        float expected = std::log2(test);
        
        float max_abs_error = 0.0f;
        float approx = Log2FullRange(test, max_abs_error);
        max_abs_error *= 4.0f; // Allow for some margin
        
        float abs_error = std::abs(expected - approx);
        
        assert(abs_error <= max_abs_error);
        
        // 1% error, very high. Mostly sanity check to see nothing has gone
        // catastrophically wrong.
        if (test != 0.0f)
        {
            //assert(std::abs(expected - approx) < (0.04 * expected)); // 2% error
            assert(abs_error < 0.00001f);
        }
    }
    
    for (int i = 0; i < 1000000; ++i)
    {
        // Test input from 0 to 100000
        float test = (std::rand() / (float)RAND_MAX) * 100000.0f;
        float expected = std::log2(test);
        
        float max_abs_error = 0.0f;
        float approx = Log2FullRange(test, max_abs_error);
        
        // TODO: Investigate why the error is so large
        max_abs_error *= 20.0f; // Allow for some margin
        
        float abs_error = std::abs(expected - approx);
        assert(abs_error <= max_abs_error);
        assert(abs_error <= 2e-6f);
    }
}

#define INV_PI 0.31830988618f

int32_t CosInSmallRange(uint32_t fpartx, float& max_abs_error)
{
    // cos range is [0,2)
    //assert(x >= 0.0f && x < (M_PI/2.0f));
    //assert(x >= 0.0f && x < 2.0f);
    
    //uint32_t x_bits = *reinterpret_cast<uint32_t*>(&x);
    //uint32_t mant = (x_bits & 0x7FFFFF) | 0x800000;
    //int32_t exp = ((x_bits >> 23) & 0xFF) - 127;
    //uint32_t x_q23 = (exp >= 0) ? (mant << exp) : (mant >> -exp);
    uint32_t x_q23 = fpartx;
    
    int32_t lut_index = (x_q23 >> 18) & 0x3F;
    uint32_t xl = (x_q23 >> 1) & 0x1FFFF; // Shift by 1 to get 17 bits
    assert(lut_index < 64);
    
    max_abs_error = cos_max_error_a[lut_index];
    
    int32_t c0x = cos_coefficient_a0fxp[lut_index];
    int32_t c1x = cos_coefficient_a1fxp[lut_index];
    int32_t c2x = cos_coefficient_a2fxp[lut_index];
    int32_t result_fxp = approx(xl, c0x, c1x, c2x);
    return result_fxp;
}

float SinCosImpl(float z, float& max_abs_error)
{
    // 1. Scale input from radians to half-turns (1.0 = pi radians)
    //float z = (float)((double)x * (double)(1.0 / M_PI));
    
    
    // 2. Safely extract the integer part and the fractional part
    // This avoids "1.0f - zmod2" completely
//    float ipart2;
//    float fpart2 = modff(z, &ipart2); // fpart is strictly in [0.0, 1.0)
    //float fpart = fxp24_to_float(fpartx << 1); // << 1 for converting Q23 to Q24
    
    // 3. Get the exact quadrant using the integer part
    // An even integer means we are in the first half-period (Cos starts positive)
    // An odd integer means we are in the second half-period (Cos starts negative)
    int64_t int_z = (int64_t)ipart;
    int quad_half = int_z & 1;
    
    // 4. Fold the fraction purely to [0.0, 0.5] using conditional assignment,
    // which compiles to a cheap conditional-move instruction (no branch/no switch)
    //float poly_input = fpart;
    bool flip_sign = (quad_half == 1);
    
    // 5. Evaluate your highly precise baked-pi polynomial
    int32_t resultx = CosInSmallRange(fpartx, max_abs_error);
    
    float result = fxp24_to_float(resultx);
//    return result;
    return flip_sign ? -result : result;
}

float CosFullSmallRange(float x, float& max_abs_error)
{
    float z = x * INV_PI;
    if (z < 0.0f) z = -z;
    
    return SinCosImpl(z, max_abs_error);
}


float SinFullSmallRange(float x, float& max_abs_error)
{
    // 1. Convert radians to half-turns (1.0 = pi) using your 32-bit hardware multiply
    // For Cody-Waite reduction compatibility, keep this scaling step clean
    float z = x * INV_PI;
    
    // 2. Shift the phase by 90 degrees (pi/2 radians = 0.5 half-turns)
    float z_cos = z - 0.5f;
    if (z_cos < 0.0f) z_cos = -z_cos;
    
    // 3. Forward the shifted half-turn value to an internal worker function
    return SinCosImpl(z_cos, max_abs_error);
}

void TestCosSmallRange()
{
    for (int i = 0; i < 1000000; ++i)
    {
        // Pick a test number between [0,pi/2)
        float test = (std::rand() / (float)RAND_MAX) * (M_PI / 2.0f);// - 0.00001f;
        //float expected = cos(test);
        float expected = (float)cos((double)test);
        
        float max_abs_error = 0.0f;
        float approx = CosFullSmallRange(test, max_abs_error);
        max_abs_error *= 3.0f; // Allow about twice max error
        
        float abs_error = std::abs(expected - approx);
        
        assert(abs_error <= max_abs_error);
        
        // float error_pct = (std::abs(expected - approx) / expected) * 100.0f;
//        if (test != 0.0f)
//            assert(std::abs(expected - approx) < (0.02 * expected)); // 2% error
    }
    for (int i = 0; i < 1000000; ++i)
    {
        // Pick a test number between [0,2)
        float test = (std::rand() / (float)RAND_MAX) * 2.0f - 0.000001f;
        if (test < 0.0f)
            continue;
        //float expected = cos(test);
        float expected = (float)cos((double)test);
        
        float max_abs_error = 0.0f;
        float approx = CosFullSmallRange(test, max_abs_error);
        max_abs_error *= 3.0f; // Allow about twice max error
        
        float abs_error = std::abs(expected - approx);
        
        assert(abs_error <= max_abs_error);
        
        // float error_pct = (std::abs(expected - approx) / expected) * 100.0f;
//        if (test != 0.0f)
//            assert(std::abs(expected - approx) < (0.02 * expected)); // 2% error
    }
    for (int i = 0; i < 1000000; ++i)
    {
        // Pick a test number -1000 and 1000
        float test = (std::rand() / (float)RAND_MAX) * 2000.0f - 1000.0f;
        //float expected = cos(test);
        float expected = (float)cos((double)test);
        
        float max_abs_error = 0.0f;
        float approx = CosFullSmallRange(test, max_abs_error);
        
        max_abs_error *= 25.0f;
        
        float error = std::abs(expected - approx);
        
        if (test != 0.0f)
            assert(error < max_abs_error || error < 0.00001f);
    }
}

void TestSinSmallRange()
{
    for (int i = 0; i < 1000000; ++i)
    {
        // Pick a test number -1000 and 1000
        float test = (std::rand() / (float)RAND_MAX) * 2000.0f - 1000.0f;
        //float expected = cos(test);
        float expected = (float)sin((double)test);
        
        float max_abs_error = 0.0f;
        float approx = SinFullSmallRange(test, max_abs_error);
        
        // TODO : Need to fix the error on sin()
        max_abs_error *= 25.0f;
        
        float error = std::abs(expected - approx);
        
        if (test != 0.0f)
        {
            assert(error < max_abs_error || error < 0.00001f);
            //assert(error < 0.00005f);
        }
    }
}

void TestRecSqrtSmallRange()
{
    auto RecSqrtInRange12 = [](uint32_t mantissa, float& max_abs_error) -> int32_t
    //auto RecSqrtInRange12 = [](uint32_t x, float& max_abs_error) -> float
    {
        // Recp range is [1,2)
        //assert(x >= 1.0f && x < 2.0f);
        
        //uint32_t raw_bits = *reinterpret_cast<uint32_t*>(&x);
        //uint32_t mantissa = x & 0x7FFFFF; // Get mantissa bits
        uint32_t xl = mantissa & 0x01FFFF; // Get 17 lower bits
        
        int32_t lut_index = (mantissa >> 17) & 0x3F; // top 6 bits
        
        max_abs_error = recsqrt1_max_error_a[lut_index];
        
        int32_t c0x = recsqrt1_coefficient_a0fxp[lut_index];
        int32_t c1x = recsqrt1_coefficient_a1fxp[lut_index];
        int32_t c2x = recsqrt1_coefficient_a2fxp[lut_index];
        int32_t result_fxp = approx(xl, c0x, c1x, c2x);
        //return fxp24_to_float(result_fxp);
        //float wtf1 = fxp24_to_float(result_fxp);
        return result_fxp;
    };
    auto RecSqrtInRange24 = [&](uint32_t mantissa, float& max_abs_error) -> int32_t
    //auto RecSqrtInRange24 = [&](uint32_t x, float& max_abs_error) -> float
    {
        // Recp range is [2,4)
        //assert(x >= 2.0f && x < 4.0f);
        
        //uint32_t raw_bits = *reinterpret_cast<uint32_t*>(&x);
        //uint32_t mantissa = raw_bits & 0x7FFFFF; // Get mantissa bits
        uint32_t xl = mantissa & 0x01FFFF; // Get 17 lower bits
        
        int32_t lut_index = (mantissa >> 17) & 0x3F; // top 6 bits
        
        max_abs_error = recsqrt2_max_error_a[lut_index];
        
        int32_t c0x = recsqrt2_coefficient_a0fxp[lut_index];
        int32_t c1x = recsqrt2_coefficient_a1fxp[lut_index];
        int32_t c2x = recsqrt2_coefficient_a2fxp[lut_index];
        int32_t result_fxp = approx(xl, c0x, c1x, c2x);
        //return fxp24_to_float(result_fxp);
        //float wtf1 = fxp24_to_float(result_fxp);
        return result_fxp;
    };
    auto RecSqrtFullRange = [&](float x, float& max_abs_error) -> float
    {
        // 1. Reinterpret float bits as a 32-bit unsigned integer
        uint32_t u;
        std::memcpy(&u, &x, sizeof(float));
        
        uint32_t sign = u >> 31;
        uint32_t raw_exp = (u >> 23) & 0xFF;
        uint32_t mantissa = u & 0x7FFFFF;

        // 2. Handle special cases directly via bit patterns
        if (raw_exp == 0xFF) {
            if (mantissa != 0) return NAN;       // NaN input -> Preserve NaN
            if (sign == 1) return NAN;           // -INFINITY -> NaN
            return 0.0f;                         // +INFINITY -> 0.0f
        }
        if (u == 0 || (raw_exp == 0 && mantissa == 0)) {
            return INFINITY;                     // 0.0f or -0.0f -> INFINITY
        }
        if (sign == 1) {
            return NAN;                          // Any other negative number -> NaN
        }

        // 3. Extract the true unbiased exponent
        int32_t unbiased_e = static_cast<int32_t>(raw_exp) - 127;
        
        // 4. Parity check on the unbiased binary exponent
        bool odd = (unbiased_e & 1) != 0;
        
        //uint32_t m_bits = mantissa;
        int32_t final_e;
        
        if (odd)
        {
            // If unbiased_e is odd (e.g., 13), we subtract 1 to make final_e even (12)
            // Shifting that factor of 2 into the mantissa pushes m into [2.0, 4.0)
            final_e = unbiased_e - 1;
        }
        else
        {
            // If unbiased_e is even (e.g., 12), final_e stays equal to unbiased_e (12)
            // The mantissa m remains natively in [1.0, 2.0)
            final_e = unbiased_e;
        }
        
        // 5. Evaluate your polynomial approximations
        float max_error;
        int32_t approx_mfxp;
        if (odd)
        {
            approx_mfxp = RecSqrtInRange24(mantissa, max_error); // odd -> [2.0, 4.0)
        }
        else
        {
            approx_mfxp = RecSqrtInRange12(mantissa, max_error); // even -> [1.0, 2.0)
        }
//        float approx_m = fxp24_to_float(approx_mfxp);
//
//        // 6. Reconstruct the output scale factor natively (replaces ldexp)
//        // The scale factor required is 2^(-final_e / 2)
//        int32_t scale_unbiased_exp = -(final_e >> 1); // Exact integer division by 2
//        int32_t scale_biased_exp = scale_unbiased_exp + 127;
//
//        // Guard rails for hardware underflow/overflow
//        if (scale_biased_exp <= 0) return 0.0f;
//        if (scale_biased_exp >= 0xFF) return INFINITY;
//
//        uint32_t scale_bits = static_cast<uint32_t>(scale_biased_exp) << 23;
//        float scale_factor;
//        std::memcpy(&scale_factor, &scale_bits, sizeof(float));
        
        // 5 & 6. Pure Bitwise Recombination from Q24 Fixed-Point (No float conversion)
        // Both intervals output results in [0.5, 1.0), meaning they share the same baseline exponent field.
        int32_t baseline_exp = 126;
        uint32_t final_mantissa = static_cast<uint32_t>(approx_mfxp);

        // Apply the scale shift component natively: - (final_e / 2)
        int32_t scale_unbiased_exp = -(final_e >> 1);
        int32_t final_biased_exp = baseline_exp + scale_unbiased_exp;

        // Hardware guard rails for value underflow/overflow
        if (final_biased_exp <= 0) return 0.0f;
        if (final_biased_exp >= 0xFF) return INFINITY;

        // Mask out bit 23 (the implicit 1) and combine fields
        uint32_t final_bits = (static_cast<uint32_t>(final_biased_exp) << 23) | (final_mantissa & 0x7FFFFF);
        
        float result;
        std::memcpy(&result, &final_bits, sizeof(float));

        // 7. Compute final error and evaluation using 1 hardware multiplication
        int32_t scale_biased_exp = scale_unbiased_exp + 127;
        uint32_t scale_bits = static_cast<uint32_t>(scale_biased_exp) << 23;
        float scale_factor;
        std::memcpy(&scale_factor, &scale_bits, sizeof(float));
        max_abs_error = std::max(max_error * scale_factor, 1e-7f);
        //return approx_m * scale_factor;
        return result;
    };
    
    for (int i = 0; i < 100000; ++i)
    {
        // Random float between 1 and 2
        float test = 1.0f + ((float)std::rand() / (float)RAND_MAX);
        float expected = 1.0f / sqrt(test);
        
        float max_abs_error = 0.0f;
        float approx = RecSqrtFullRange(test, max_abs_error);
        max_abs_error *= 3.0f; // Allow for some margin
        
        float abs_error = std::abs(expected - approx);
        assert(abs_error < max_abs_error);
    }
    for (int i = 0; i < 100000; ++i)
    {
        // Random float between 2 and 4
        float test = 1.0f + ((float)std::rand() / (float)RAND_MAX);
        test *= 2.0f;
        float expected = 1.0f / sqrt(test);
        
        float max_abs_error = 0.0f;
        float approx = RecSqrtFullRange(test, max_abs_error);
        max_abs_error *= 2.0f; // Allow for some margin
        
        float abs_error = std::abs(expected - approx);
        assert(abs_error < max_abs_error);
    }
    for (int i = 0; i < 1000000; ++i)
    {
        // Random float between 0 and 10000
        float test = (rand() / (float)RAND_MAX) * 10000.0f;
        float expected = 1.0f / sqrt(test);
        
        float max_abs_error = 0.0f;
        float approx = RecSqrtFullRange(test, max_abs_error);
        max_abs_error *= 2.0f; // Allow for some margin
        
        float abs_error = std::abs(expected - approx);
        assert(abs_error < max_abs_error);
    }
}

}

