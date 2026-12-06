#include "fpu.hpp"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cassert>
#include <iostream>
#include <limits>

// Helper function to negate the sign bit of a float
static float NegateF(float b)
{
    uint32_t fb_rep = *reinterpret_cast<uint32_t*>(&b);
    fb_rep ^= 0x80000000; // Flip the sign bit
    return *reinterpret_cast<float*>(&fb_rep);
}

bool _isnan(float x)
{
    uint32_t bits = *reinterpret_cast<uint32_t*>(&x);
    // Exponent all 1s, mantissa not all 0s
    return ((bits & 0x7F800000) == 0x7F800000) && (bits & 0x007FFFFF);
}
bool _isinf(float x)
{
    uint32_t bits = *reinterpret_cast<uint32_t*>(&x);
    // Exponent all 1s, mantissa all 0s
    return ((bits & 0x7F800000) == 0x7F800000) && ((bits & 0x007FFFFF) == 0);
}

float MulF(float a, float b)
{
    // Handle special values: NaN and Inf
    if (_isnan(a) || _isnan(b))
    {
        uint32_t nan_bits = 0x7FC00000;
        return *reinterpret_cast<float*>(&nan_bits);
    }
    bool isinfa = _isinf(a);
    bool isinfb = _isinf(b);
    // Handle Inf * 0 = NaN
    if ((isinfa && b == 0.0f) || (isinfb && a == 0.0f))
    {
        uint32_t nan_bits = 0x7FC00000;
        return *reinterpret_cast<float*>(&nan_bits);
    }
    uint32_t fa_rep = *reinterpret_cast<uint32_t*>(&a);
    bool sign_a = (fa_rep >> 31) & 0x1;
    uint32_t fb_rep = *reinterpret_cast<uint32_t*>(&b);
    bool sign_b = (fb_rep >> 31) & 0x1;
    bool final_sign = sign_a ^ sign_b;
    // Handle Inf cases
    if (isinfa || isinfb)
    {
        uint32_t inf_bits = (final_sign << 31) | 0x7F800000;
        return *reinterpret_cast<float*>(&inf_bits);
    }
    
    int8_t exp_a = (fa_rep >> 23) & 0xFF;
    uint32_t mantissa_a = (fa_rep & 0x7FFFFF);
    bool normal_a = (exp_a != 0);
    int8_t exp_a_unbiased = normal_a ? (exp_a - 127) : -126;
    if (normal_a)
        mantissa_a |= 0x800000;

    int8_t exp_b = (fb_rep >> 23) & 0xFF;
    uint32_t mantissa_b = (fb_rep & 0x7FFFFF);
    bool normal_b = (exp_b != 0);
    int8_t exp_b_unbiased = normal_b ? (exp_b - 127) : -126;
    if (normal_b)
        mantissa_b |= 0x800000;

    // Perform the multiplication of mantissas and addition of exponents
    uint64_t mantissa_result = static_cast<uint64_t>(mantissa_a) * static_cast<uint64_t>(mantissa_b);
    int16_t exp_result = exp_a_unbiased + exp_b_unbiased;

    // Normalize the result
    if (mantissa_result == 0)
    {
        uint32_t zero_bits = (final_sign << 31);
        return *reinterpret_cast<float*>(&zero_bits);
    }
    // Find the position of the highest set bit (should be 47 for normal*normal, less for denormals)
    int8_t leading_zeros = __builtin_clzll(mantissa_result);
    int8_t shift = 48 - leading_zeros - 8; // (32-24=8) Position of the highest set bit
    if (shift < 0)
        shift = 0;
    
    mantissa_result >>= shift;
    exp_result += (shift - 23);

    // Handle overflow and underflow
    if (exp_result >= 128)
    {
        uint32_t inf_bits = (final_sign << 31) | 0x7F800000;
        return *reinterpret_cast<float*>(&inf_bits);
    }
    else if (exp_result < -126)
    {
        // Denormalized result
        int32_t denorm_shift = (-126 - exp_result); // 9 bits needed
        if (denorm_shift < 64)
            mantissa_result >>= denorm_shift;
        else
            mantissa_result = 0;
        exp_result = -126;
        if (mantissa_result == 0)
        {
            uint32_t zero_bits = (final_sign << 31);
            return *reinterpret_cast<float*>(&zero_bits);
        }
    }

    uint32_t result_bits = (final_sign << 31) | ((exp_result + 127) << 23) | (mantissa_result & 0x7FFFFF);
    return *reinterpret_cast<float*>(&result_bits);
}

float AddF(float a, float b, int rounding_mode)
{
    // Handle special values: NaN and Inf
    if (_isnan(a) || _isnan(b))
    {
        uint32_t nan_bits = 0x7FC00000;
        return *reinterpret_cast<float*>(&nan_bits);
    }
    
    uint32_t fa_rep = *reinterpret_cast<uint32_t*>(&a);
    bool sign_a = (fa_rep >> 31) & 0x1;
    uint32_t fb_rep = *reinterpret_cast<uint32_t*>(&b);
    bool sign_b = (fb_rep >> 31) & 0x1;
    
    // Only return zero if both inputs are zero (bitwise check)
    if (((fa_rep & 0x7FFFFFFF) == 0) && ((fb_rep & 0x7FFFFFFF) == 0))
        return 0.0f;
    
    bool isinfa = _isinf(a);
    bool isinfb = _isinf(b);
    if (isinfa || isinfb)
    {
        if (isinfa && isinfb)
        {
            if (sign_a ^ sign_b)
            {
                uint32_t nan_bits = 0x7FC00000;
                return *reinterpret_cast<float*>(&nan_bits);
            }
            else
            {
                return a;
            }
        }
        else
        {
            return isinfa ? a : b;
        }
    }
    
    int8_t exp_a = (fa_rep >> 23) & 0xFF;
    uint32_t mantissa_a = (fa_rep & 0x7FFFFF);
    int8_t exp_a_unbiased;
    if (exp_a != 0)
    {
        mantissa_a |= 0x800000;
        exp_a_unbiased = exp_a - 127;
    }
    else
    {
        exp_a_unbiased = -126;
    }
    
    int8_t exp_b = (fb_rep >> 23) & 0xFF;
    uint32_t mantissa_b = (fb_rep & 0x7FFFFF);
    int8_t exp_b_unbiased;
    if (exp_b != 0)
    {
        mantissa_b |= 0x800000;
        exp_b_unbiased = exp_b - 127;
    }
    else
    {
        exp_b_unbiased = -126;
    }
    
    int32_t exp_diff = exp_a_unbiased - exp_b_unbiased; // 9 bits needed
    
    int alignment_shift = exp_diff >= 0 ? exp_diff : -exp_diff;
    int8_t exp_result = exp_diff >= 0 ? exp_a_unbiased : exp_b_unbiased;
    
    uint32_t wide_ma = mantissa_a << 3;
    uint32_t wide_mb = mantissa_b << 3;
    uint32_t mant1 = exp_diff >= 0 ? wide_ma : wide_mb;
    uint32_t mant2 = exp_diff >= 0 ? wide_mb : wide_ma;
    bool sign1 = exp_diff >= 0 ? sign_a : sign_b;
    bool sign2 = exp_diff >= 0 ? sign_b : sign_a;
    
    uint8_t sticky = 0;
    if (alignment_shift > 3)
    {
        if ((mant2 & ((1ULL << alignment_shift) - 1)) != 0)
        {
            sticky = 1;
        }
    }
    if (alignment_shift >= 31)
    {
        mant2 = 0;
    }
    else
    {
        mant2 >>= alignment_shift;
    }
    if (sticky)
        mant2 |= 1;
    
    uint32_t mantissa_result;
    uint32_t wide_sum;
    
    bool sign_result;
    if ((sign_a ^ sign_b) == 0)
    {
        wide_sum = mant1 + mant2;
        sign_result = sign1;
    }
    else
    {
        if (mant1 >= mant2)
        {
            wide_sum = mant1 - mant2;
            sign_result = sign1;
        }
        else
        {
            wide_sum = mant2 - mant1;
            sign_result = sign2;
        }
    }
    
    if (wide_sum & (1 << 27)) // Overflow (25th bit + 3 extra bits = 28 bits)
    {
        wide_sum >>= 1;
        exp_result++;
    }
    else
    {
        int leadzeros = __builtin_clz(wide_sum);
        int shift_norm = leadzeros - 5; // 5 because we want the leading bit at bit 24 (+3) (32-24-3=5)
        if (shift_norm > 0 && exp_result > -126)
        {
            wide_sum <<= shift_norm;
            exp_result -= shift_norm;
        }
    }
    
    mantissa_result = (wide_sum >> 3);
    bool G = (wide_sum >> 2) & 1;
    bool R = (wide_sum >> 1) & 1;
    bool S = (wide_sum & 1); // Sticky bit stays sticky!
    
    bool round_up = false;
    switch (rounding_mode)
    {
        default:
        case (int)FPU::FPU_ROUNDING::ROUND_NEAREST_EVEN:
            if (G & (R | S | (mantissa_result & 1)))
                round_up = true;
            break;

        case (int)FPU::FPU_ROUNDING::ROUND_NEAREST_AWAY:
            if (G)
                round_up = true; // Tie (100) always rounds up here
            break;

        case (int)FPU::FPU_ROUNDING::ROUND_TOWARD_ZERO:
            round_up = false; // Always truncate
            break;
    }
    
    if (round_up)
    {
        mantissa_result += 1;

        // Check for overflow: if the 24-bit mantissa overflows into the 25th bit
        // (e.g., 0xFFFFFF + 1 = 0x1000000), we must re-normalize.
        if (mantissa_result & (1 << 24))
        {
            mantissa_result >>= 1;
            exp_result++;
        }
    }
    
    // --- Updated denormal and normal result handling ---
    if (exp_result <= -126)
    {
        // Denormal result: shift mantissa to denormal range and pack
        int shift = (-126 - exp_result);
        if (shift < 32)
        {
            mantissa_result = mantissa_result >> shift;
        }
        else
        {
            mantissa_result = 0; // Ensure mantissa is zero if shift exceeds range
        }
        exp_result = -126; // Ensure exponent is clamped to denormal range

        // If mantissa overflows into normal range after shift, normalize
        if (mantissa_result & (1 << 23))
        {
            mantissa_result >>= 1;
            exp_result++;
        }
        if (exp_result > -126)
        {
            // Now normal
            int leadzeros = __builtin_clz(mantissa_result);
            int shift_norm = leadzeros - 8; // (32-24=8) 24 because includes implicit 1 after 23 bit mantissa (if normal it should be there and is expected)
            if (shift_norm > 0)
            {
                mantissa_result <<= shift_norm;
                exp_result -= shift_norm;
            }
            mantissa_result &= 0x7FFFFF;
        }
        else
        {
            // Still denormal
            exp_result = -127;
        }
    }
    
    mantissa_result &= 0x7FFFFF;
    uint32_t fres_recombined = (sign_result << 31) | (((uint32_t)(exp_result + 127)) << 23) | mantissa_result;
    float result = *reinterpret_cast<float*>(&fres_recombined);
    return result;
}

float FMA(float a, float b, float c)
{
    uint32_t fa_rep = *reinterpret_cast<uint32_t*>(&a);
    bool sign_a = (fa_rep >> 31) & 0x1;
    uint32_t fb_rep = *reinterpret_cast<uint32_t*>(&b);
    bool sign_b = (fb_rep >> 31) & 0x1;
    uint32_t fc_rep = *reinterpret_cast<uint32_t*>(&c);
    bool sign_c = (fc_rep >> 31) & 0x1;
    
    bool mult_sign = sign_a ^ sign_b;
    // Handle Inf cases
//    if (isinfa || isinfb)
//    {
//        uint32_t inf_bits = (final_sign << 31) | 0x7F800000;
//        return *reinterpret_cast<float*>(&inf_bits);
//    }
    
    int8_t exp_a = (fa_rep >> 23) & 0xFF;
    uint32_t mantissa_a = (fa_rep & 0x7FFFFF);
    bool normal_a = (exp_a != 0);
    int8_t exp_a_unbiased = normal_a ? (exp_a - 127) : -126;
    if (normal_a)
        mantissa_a |= 0x800000;

    int8_t exp_b = (fb_rep >> 23) & 0xFF;
    uint32_t mantissa_b = (fb_rep & 0x7FFFFF);
    bool normal_b = (exp_b != 0);
    int8_t exp_b_unbiased = normal_b ? (exp_b - 127) : -126;
    if (normal_b)
        mantissa_b |= 0x800000;
    
    int8_t exp_c = (fc_rep >> 23) & 0xFF;
    uint32_t mantissa_c = (fc_rep & 0x7FFFFF);
    bool normal_c = (exp_c != 0);
    int8_t exp_c_unbiased = normal_c ? (exp_c - 127) : -126;
    if (normal_c)
        mantissa_c |= 0x800000;

    // Perform the multiplication of mantissas and addition of exponents
    uint64_t mantissa_result = static_cast<uint64_t>(mantissa_a) * static_cast<uint64_t>(mantissa_b);
    int16_t exp_result = exp_a_unbiased + exp_b_unbiased;
    
    if (mantissa_result == 0)
    {
        //uint32_t zero_bits = (mult_sign << 31);
        //return *reinterpret_cast<float*>(&zero_bits);
        return c;
    }
    
    if (exp_result >= 128)
    {
        uint32_t inf_bits = (mult_sign << 31) | 0x7F800000;
        return *reinterpret_cast<float*>(&inf_bits);
    }
    else if (exp_result < -126)
    {
        // Denormalized result
        int32_t denorm_shift = (-126 - exp_result); // 9 bits needed
        if (denorm_shift < 64)
            mantissa_result >>= denorm_shift;
        else
            mantissa_result = 0;
        exp_result = -126;
        if (mantissa_result == 0)
        {
            uint32_t zero_bits = (mult_sign << 31);
            return *reinterpret_cast<float*>(&zero_bits);
        }
    }
    
    uint64_t radix24_mult = (uint64_t)(mantissa_result >> 21); // Wide format for adding
    int32_t exp_result2 = exp_result;// + 21;
    //mantissa_result = radix24_mult;
    
    uint64_t mant_c_ext = (uint64_t)mantissa_c << 2; // Extend to wide
    
    int exp_diff = exp_result2 - exp_c_unbiased;
    

    if (exp_diff > 0)
    {
        if (exp_diff < 48)
            mant_c_ext >>= exp_diff;
        else
            mant_c_ext = 0;
    }
    else if (exp_diff < 0)
    {
        if (-exp_diff < 48)
            radix24_mult >>= (-exp_diff);
        else
            radix24_mult = 0;
        exp_result2 += exp_diff;
    }
    
    uint64_t wide_sum;
    bool sign_result;
    if ((mult_sign ^ sign_c) == 0)
    {
        wide_sum = radix24_mult + mant_c_ext;
        sign_result = mult_sign;
    }
    else
    {
        if (radix24_mult >= mant_c_ext)
        {
            wide_sum = radix24_mult - mant_c_ext;
            sign_result = mult_sign;
        }
        else
        {
            wide_sum = mant_c_ext - radix24_mult;
            sign_result = sign_c;
        }
    }
    
    exp_result2 += 21;
    
    if (wide_sum & (1 << 27))
    { // Overflow (25th bit + 3 extra bits = 28 bits)
        wide_sum >>= 1;
        exp_result2++;
    }
    else
    {
//        int leadzeros = __builtin_clz((uint32_t)wide_sum);
//        int shift_norm = leadzeros - 5; // 5 because we want the leading bit at bit 24 (+3) (32-24-3=5)
//        if (shift_norm > 0 && exp_result2 > -126)
//        {
//            wide_sum <<= shift_norm;
//            exp_result2 -= shift_norm;
//        }
    }
    
    //wide_sum >>= 3;
    
    
    
    radix24_mult = wide_sum;
    
    // Find the position of the highest set bit (should be 47 for normal*normal, less for denormals)
    int32_t leading_zeros2 = __builtin_clzll((uint64_t)radix24_mult);
    int32_t shift2 = 48 - leading_zeros2 - 8;
    
    int32_t leading_zeros = __builtin_clzll(mantissa_result);
    int32_t shift = 48 - leading_zeros - 8; // (32-24=8) Position of the highest set bit
    if (shift < 0)
        shift = 0;
    if (shift2 < 0)
        shift2 = 0;
    
    mantissa_result >>= shift;
    exp_result += (shift - 23);
    
    radix24_mult >>= shift2;
    exp_result2 += (shift2 - 23);
    
    
    mantissa_result = radix24_mult;
    exp_result = exp_result2;
    

    // Handle overflow and underflow
    if (exp_result >= 128)
    {
        uint32_t inf_bits = (mult_sign << 31) | 0x7F800000;
        return *reinterpret_cast<float*>(&inf_bits);
    }
    else if (exp_result < -126)
    {
        // Denormalized result
        int32_t denorm_shift = (-126 - exp_result); // 9 bits needed
        if (denorm_shift < 64)
            mantissa_result >>= denorm_shift;
        else
            mantissa_result = 0;
        exp_result = -126;
        if (mantissa_result == 0)
        {
            uint32_t zero_bits = (mult_sign << 31);
            return *reinterpret_cast<float*>(&zero_bits);
        }
    }

    uint32_t result_bits = (mult_sign << 31) | ((exp_result + 127) << 23) | (mantissa_result & 0x7FFFFF);
    return *reinterpret_cast<float*>(&result_bits);
}

float FPU::Execute(float a, float b, FPU_OP operation, float c)
{
    switch (operation)
    {
        case FPU_OP::ADD:
            return AddF(a, b, 0);
        case FPU_OP::SUB:
            return AddF(a, NegateF(b), 0);
        case FPU_OP::MUL:
            return MulF(a, b);
        case FPU_OP::FMA:
            return FMA(a, b, c); // FMA with c = 0.0f for simplicity
    }
    assert(false && "Invalid FPU operation");
    return 0.0f;
}

void FPUTest()
{
    FPU fpu;
    // Test suite to test our FPU Add implementation
    // Random floats to add
    for (int i = 0; i < 100000; ++i)
    {
        float testa = (std::rand() / (float)RAND_MAX) * 5e9f;
        float testb = (std::rand() / (float)RAND_MAX) * 5e9f;
        
        float expected = testa + testb;
        float result = fpu.Execute(testa, testb, FPU::FPU_OP::ADD);
        
        // Check the relative error of result
        if (std::abs(expected - result) > 1e-5f * std::abs(expected))
        {
            std::cerr << "Test failed: " << testa << " + " << testb << " = " << expected << ", got " << result << std::endl;
            assert(false);
        }
    }
    for (int i = 0; i < 10000; ++i)
    {
        // Generate true denormal values: exponent = 0, random nonzero mantissa
        uint32_t mantissa_a = (std::rand() & 0x7FFFFF) + 1; // 1 to 0x7FFFFF
        uint32_t mantissa_b = (std::rand() & 0x7FFFFF) + 1;
        uint32_t bits_a = mantissa_a; // sign=0, exp=0, mantissa
        uint32_t bits_b = mantissa_b;
        float testa = *reinterpret_cast<float*>(&bits_a);
        float testb = *reinterpret_cast<float*>(&bits_b);
        float expected = testa + testb;
        float result = fpu.Execute(testa, testb, FPU::FPU_OP::ADD);
        if (std::abs(expected - result) > 1e-5f * std::abs(expected))
        {
            std::cerr << "Test failed: " << testa << " + " << testb << " = " << expected << ", got " << result << std::endl;
            assert(false);
        }
    }
    // Test ADD normal + denormal
    for (int i = 0; i < 10000; ++i)
    {
        // Generate 1 denormal values: exponent = 0, random nonzero mantissa
        uint32_t mantissa_a = (std::rand() & 0x7FFFFF) + 1; // 1 to 0x7FFFFF
        uint32_t bits_a = mantissa_a; // sign=0, exp=0, mantissa
        float testa = *reinterpret_cast<float*>(&bits_a);
        float testb = (std::rand() / (float)RAND_MAX) * 5e9f;
        float expected = testa + testb;
        float result = fpu.Execute(testa, testb, FPU::FPU_OP::ADD);
        if (std::abs(expected - result) > 1e-4f * std::abs(expected))
        {
            std::cerr << "Test failed: " << testa << " + " << testb << " = " << expected << ", got " << result << std::endl;
            assert(false);
        }
    }
    // Special value tests for ADD
    assert(std::isnan(fpu.Execute(NAN, NAN, FPU::FPU_OP::ADD)));
    assert(std::isnan(fpu.Execute(INFINITY, -INFINITY, FPU::FPU_OP::ADD)));
    assert(std::isnan(fpu.Execute(-INFINITY, INFINITY, FPU::FPU_OP::ADD)));
    assert(fpu.Execute(INFINITY, INFINITY, FPU::FPU_OP::ADD) == INFINITY);
    assert(fpu.Execute(-INFINITY, -INFINITY, FPU::FPU_OP::ADD) == -INFINITY);
    assert(fpu.Execute(INFINITY, 1.0f, FPU::FPU_OP::ADD) == INFINITY);
    assert(fpu.Execute(-INFINITY, 1.0f, FPU::FPU_OP::ADD) == -INFINITY);
    assert(fpu.Execute(1.0f, INFINITY, FPU::FPU_OP::ADD) == INFINITY);
    assert(fpu.Execute(1.0f, -INFINITY, FPU::FPU_OP::ADD) == -INFINITY);
    assert(std::isnan(fpu.Execute(NAN, 1.0f, FPU::FPU_OP::ADD)));
    assert(std::isnan(fpu.Execute(1.0f, NAN, FPU::FPU_OP::ADD)));
    
    for (int i = 0; i < 100000; ++i)
    {
        float testa = (std::rand() / (float)RAND_MAX) * 5e9f;
        float testb = (std::rand() / (float)RAND_MAX) * 5e9f;
        
        float expected = testa - testb;
        float result = fpu.Execute(testa, testb, FPU::FPU_OP::SUB);
        
        if (std::abs(expected - result) > 1e-4f * std::abs(expected)) // Allow for some floating point error
        {
            std::cerr << "Test failed: " << testa << " - " << testb << " = " << expected << ", got " << result << std::endl;
            assert(false);
        }
    }
    for (int i = 0; i < 10000; ++i)
    {
        // Generate true denormal values: exponent = 0, random nonzero mantissa
        uint32_t mantissa_a = (std::rand() & 0x7FFFFF) + 1; // 1 to 0x7FFFFF
        uint32_t mantissa_b = (std::rand() & 0x7FFFFF) + 1;
        uint32_t bits_a = mantissa_a; // sign=0, exp=0, mantissa
        uint32_t bits_b = mantissa_b; // sign=0, exp=0, mantissa
        float testa = *reinterpret_cast<float*>(&bits_a);
        float testb = *reinterpret_cast<float*>(&bits_b);
        float expected = testa - testb;
        float result = fpu.Execute(testa, testb, FPU::FPU_OP::SUB);
        if (std::abs(expected - result) > 1e-5f * std::abs(expected))
        {
            std::cerr << "Test failed: " << testa << " - (" << testb << ") = " << expected << ", got " << result << std::endl;
            assert(false);
        }
    }
    // Test SUB 1 denormal - 1 normal
    for (int i = 0; i < 10000; ++i)
    {
        // Generate 1 denormal values: exponent = 0, random nonzero mantissa
        uint32_t mantissa_a = (std::rand() & 0x7FFFFF) + 1; // 1 to 0x7FFFFF
        uint32_t bits_a = mantissa_a; // sign=0, exp=0, mantissa
        float testa = *reinterpret_cast<float*>(&bits_a);
        float testb = (std::rand() / (float)RAND_MAX) * 5e9f;
        float expected = testa - testb;
        float result = fpu.Execute(testa, testb, FPU::FPU_OP::SUB);
        if (std::abs(expected - result) > 1e-4f * std::abs(expected))
        {
            std::cerr << "Test failed: " << testa << " - (" << testb << ") = " << expected << ", got " << result << std::endl;
            assert(false);
        }
    }
    // Special value tests for SUB
    assert(std::isnan(fpu.Execute(NAN, NAN, FPU::FPU_OP::SUB)));
    assert(std::isnan(fpu.Execute(INFINITY, INFINITY, FPU::FPU_OP::SUB)));
    assert(std::isnan(fpu.Execute(-INFINITY, -INFINITY, FPU::FPU_OP::SUB)));
    assert(fpu.Execute(INFINITY, -INFINITY, FPU::FPU_OP::SUB) == INFINITY);
    assert(fpu.Execute(-INFINITY, INFINITY, FPU::FPU_OP::SUB) == -INFINITY);
    assert(fpu.Execute(INFINITY, 1.0f, FPU::FPU_OP::SUB) == INFINITY);
    assert(fpu.Execute(-INFINITY, 1.0f, FPU::FPU_OP::SUB) == -INFINITY);
    assert(fpu.Execute(1.0f, INFINITY, FPU::FPU_OP::SUB) == -INFINITY);
    assert(fpu.Execute(1.0f, -INFINITY, FPU::FPU_OP::SUB) == INFINITY);
    assert(std::isnan(fpu.Execute(NAN, 1.0f, FPU::FPU_OP::SUB)));
    assert(std::isnan(fpu.Execute(1.0f, NAN, FPU::FPU_OP::SUB)));
    
    
    
    
    // Testing multiplication
    for (int i = 0; i < 100000; ++i)
    {
        float testa = (std::rand() / (float)RAND_MAX) * 5e9f;
        float testb = (std::rand() / (float)RAND_MAX) * 5e9f;
        
        float expected = testa * testb;
        float result = fpu.Execute(testa, testb, FPU::FPU_OP::MUL);
        
        if (std::abs(expected - result) > 1e-4f * std::abs(expected)) // Allow for some floating point error
        {
            std::cerr << "Test failed: " << testa << " * " << testb << " = " << expected << ", got " << result << std::endl;
            assert(false);
        }
    }
    // Test 1 denormal multiplication
    {
        uint32_t mantissa_a = (std::rand() & 0x7FFFFF) + 1; // 1 to 0x7FFFFF
        uint32_t mantissa_b = (std::rand() & 0x7FFFFF) + 1;
        uint32_t bits_a = mantissa_a; // sign=0, exp=0, mantissa
        uint32_t bits_b = mantissa_b; // sign=0, exp=0, mantissa
        float testa = *reinterpret_cast<float*>(&bits_a);
        float testb = *reinterpret_cast<float*>(&bits_b);
        float expected = testa * testb;
        float result = fpu.Execute(testa, testb, FPU::FPU_OP::MUL);
        assert(result == expected && result == 0.0f); // Multiplying two denormals should underflow to zero
    }
    for (int i = 0; i < 10000; ++i)
    {
        // Generate 1 denormal values: exponent = 0, random nonzero mantissa
        uint32_t mantissa_a = (std::rand() & 0x7FFFFF) + 1; // 1 to 0x7FFFFF
        uint32_t bits_a = mantissa_a; // sign=0, exp=0, mantissa
        float testa = *reinterpret_cast<float*>(&bits_a);
        float testb = (std::rand() / (float)RAND_MAX) * 5e9f;
        float expected = testa * testb;
        float result = fpu.Execute(testa, testb, FPU::FPU_OP::MUL);
        if (std::abs(expected - result) > 1e-4f * std::abs(expected))
        {
            std::cerr << "Test failed: " << testa << " * (" << testb << ") = " << expected << ", got " << result << std::endl;
            assert(false);
        }
    }
    // Special value tests for MUL
    assert(std::isnan(fpu.Execute(INFINITY, 0.0f, FPU::FPU_OP::MUL)));
    assert(std::isnan(fpu.Execute(0.0f, INFINITY, FPU::FPU_OP::MUL)));
    assert(std::isnan(fpu.Execute(-INFINITY, 0.0f, FPU::FPU_OP::MUL)));
    assert(std::isnan(fpu.Execute(0.0f, -INFINITY, FPU::FPU_OP::MUL)));
    assert(fpu.Execute(INFINITY, 1.0f, FPU::FPU_OP::MUL) == INFINITY);
    assert(fpu.Execute(1.0f, INFINITY, FPU::FPU_OP::MUL) == INFINITY);
    assert(fpu.Execute(-INFINITY, 1.0f, FPU::FPU_OP::MUL) == -INFINITY);
    assert(fpu.Execute(1.0f, -INFINITY, FPU::FPU_OP::MUL) == -INFINITY);
    assert(std::isnan(fpu.Execute(NAN, 1.0f, FPU::FPU_OP::MUL)));
    assert(std::isnan(fpu.Execute(1.0f, NAN, FPU::FPU_OP::MUL)));
    
    
    // Random floats to FMA
    for (int i = 0; i < 100000; ++i)
    {
        float testa = (std::rand() / (float)RAND_MAX) * 5e4f;
        float testb = (std::rand() / (float)RAND_MAX) * 5e4f;
        // float testc = (std::rand() / (float)RAND_MAX) * 5e9f;
        float testc = 10000.0f;
        float expected = testa * testb + testc;
        float result = fpu.Execute(testa, testb, FPU::FPU_OP::FMA, testc);
        
        // Check the relative error of result
        if (std::abs(expected - result) > 1e-5f * std::abs(expected))
        {
            std::cerr << "Test failed: " << testa << " * " << testb << " + " << testc << " = " << expected << ", got " << result << std::endl;
            assert(false);
        }
    }
    for (int i = 0; i < 100000; ++i)
    {
        // Generate 1 denormal values: exponent = 0, random nonzero mantissa
        uint32_t mantissa_a = (std::rand() & 0x7FFFFF) + 1; // 1 to 0x7FFFFF
        uint32_t bits_a = mantissa_a; // sign=0, exp=0, mantissa
        float testa = *reinterpret_cast<float*>(&bits_a);
        float testb = (std::rand() / (float)RAND_MAX) * 5e4f;
        float expected = testa * testb;
        float result = fpu.Execute(testa, testb, FPU::FPU_OP::FMA, 0.0f);
        if (std::abs(expected - result) > 1e-4f * std::abs(expected))
        {
            std::cerr << "Test failed: " << testa << " * (" << testb << ") = " << expected << ", got " << result << std::endl;
            assert(false);
            //i = i - 1;
        }
    }
}
