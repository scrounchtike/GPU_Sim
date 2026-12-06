
#include "recip.hpp"

namespace RECIP
{

float fxp24_to_float(int32_t vi)
{
    int32_t n = ((int32_t)(vi & 0xFF000000) >> 24); // (int) is necessary to force an arithmetic right shift
    int32_t f = (vi & 0x00FFFFFF) >> 0;
    float vf = (float)n + (float)f / (float)(1 << 24);
    return vf;
}
float fxp24_to_float2(int64_t vi)
{
    int64_t n = ((int64_t)(vi & 0xFFFFFFFFFF000000) >> 24); // (int) is necessary to force an arithmetic right shift
    int64_t f = (vi & 0x0000000000FFFFFF) >> 0;
    float vf = (float)n + (float)f / (float)(1 << 24);
    return vf;
}

template <int radix>
int32_t FXPMUL_64PREC(int32_t fxp_a, int32_t fxp_b)
{
    int64_t inbetween = 0;
    if (__builtin_mul_overflow(int64_t(fxp_a), int64_t(fxp_b), &inbetween))
    {
        assert(false);
    }
    return (int32_t)(inbetween >> (int64_t)radix);
}

float newton_reciprocal(float x, float y0)
{
    return y0 * (2.0f - x * y0);
}
uint32_t new_reciprocalFXP(uint32_t x, uint32_t y0)
{
    return FXPMUL_64PREC<24>(y0, ((2 << 24) - FXPMUL_64PREC<24>(x, y0)));
}

// Wrapper that normalizes x into [0.5, 1] for better convergence
float reciprocal_approx(float x, float initial_guess)
{
    if (x <= 0.0f || x > 1.0f)
    {
        printf("Input must be in (0, 1]\n");
        return -1.0f;
    }

    int scale = 0;

    // Scale x up into [0.5, 1]
    while (x < 0.5f)
    {
        x *= 2.0f;
        scale++;
    }
    std::cout << " x = " << x << std::endl;
    
    // IMPORTANT: scale the guess to match the new x
    float y = initial_guess;
    for (int i = 0; i < scale; i++)
    {
        y *= 0.5;  // divide by 2
    }
    std::cout << " initial = " << y << std::endl;

    // One Newton-Raphson iteration
    y = newton_reciprocal(x, y);
    std::cout << " iter = " << y << std::endl;

    // Adjust result back
    while (scale--)
    {
        y *= 2.0;
    }
    std::cout << " res = " << y << std::endl;

    return y;
}
uint32_t reciprocal_approxFXP(uint32_t x, uint32_t initial_guess)
{
    uint32_t clz = __builtin_clz(x);
    int32_t log2 = clz - 8;
    
    uint32_t xadj = x;
    if (log2 < 0)
        xadj = xadj >> (-log2);
    else if (log2 > 0)
        xadj = xadj << log2;
    //float xf = fxp24_to_float2(xadj);
    
    uint32_t y = initial_guess;
    if (log2 > 0)
        y = initial_guess >> (log2);
    else if (log2 < 0)
        y = initial_guess << (-log2);
    //float initialf = fxp24_to_float2(y);
    
    y = new_reciprocalFXP(xadj, y);
    y = new_reciprocalFXP(xadj, y);
    //float iterf = fxp24_to_float2(y);
    
    uint32_t res = y;
    if (log2 < 0)
        res = res >> (-log2);
    else if (log2 > 0)
        res = res << log2;
    //float resf = fxp24_to_float2(res);
    
    return res;
}


#define LUT_BIT 8
constexpr int LUT_SIZE = (1 << LUT_BIT);
constexpr float LUT_SCALE = (float)(1 << LUT_BIT);
uint32_t recip_lut[LUT_SIZE];

uint32_t ComputeRecip8_24(uint32_t x)
{
    // uint32_t lut_index = (x & 0b111111110000000000000000) >> 16;
    
    // 0bxxxxxxxx xxxxxxxx xxxxxxxx . yyyyyyyy
    uint32_t clz = __builtin_clz(x);
    int32_t log2 = clz - 24;
    
    uint64_t xadj64 = ((uint64_t)x << 16); // To .24 FXP format
    if (log2 < 0)
        xadj64 = xadj64 >> (-log2);
    else if (log2 > 0)
        xadj64 = xadj64 << log2;
    
    assert(xadj64 < std::numeric_limits<uint32_t>::max());
    uint32_t xadj = (uint32_t)xadj64;
    
    //float xf = fxp24_to_float2(xadj);
    
    uint32_t lut_index = (xadj & 0b111111110000000000000000) >> 16;
    uint32_t initial_guess = recip_lut[lut_index];
    
    uint32_t y = initial_guess;
    y = new_reciprocalFXP(xadj, y);
    y = new_reciprocalFXP(xadj, y);
    //float iterf = fxp24_to_float2(y);
    
    uint32_t res = y;
    if (log2 < 0)
        res = res >> (-log2);
    else if (log2 > 0)
        res = res << log2;
    
    return res;
}


static inline uint32_t mul_shr24_u32(uint32_t a, uint32_t b)
{
    uint64_t prod = static_cast<uint64_t>(a) * static_cast<uint64_t>(b);
    return static_cast<uint32_t>(prod >> 24);
}

// x and y0 are in 8.44 format; returns refined reciprocal in 8.44 format
static inline uint32_t new_reciprocalFXP_8_24(uint32_t x, uint32_t y0)
{
    constexpr uint32_t TWO_IN_8_24 = 2u << 24;
    uint32_t xy = mul_shr24_u32(x, y0);
    uint32_t two_minus_xy = TWO_IN_8_24 - xy;
    return mul_shr24_u32(y0, two_minus_xy);
}

// Input format is 29.8 (37-bits input)
// Output is 8.44 (shift right by 20 to obtain 8.24)
uint64_t ComputeRecip8_44(uint64_t x)
{
    assert(x > 0 && x < (1ULL << 37));
    
    int msb = 63 - __builtin_clzll(x);
    
    // Normalize area2x so its MSB sits at bit 23 ([2^23, 2^24 - 1]), matching the LUT's .24 format
    int norm_to_23 = 23 - msb;
    uint64_t x_norm_u64 = (norm_to_23 >= 0) ? (x << norm_to_23)
                                            : (x >> (-norm_to_23));
    assert(x_norm_u64 >= (1ULL << 23) && x_norm_u64 < (1ULL << 24));
    uint32_t x_0_24 = static_cast<uint32_t>(x_norm_u64);

    // Exact same LUT index as your .24 design: bits [23:16]
    uint32_t lut_index = (x_0_24 >> 16) & 0xFFu;
    uint32_t y = recip_lut[lut_index];

    // Two Newton-Raphson iterations in 8.24 (no 128-bit multiply needed inside NR!)
    y = new_reciprocalFXP_8_24(x_0_24, y);
    y = new_reciprocalFXP_8_24(x_0_24, y);

    // y is 2^(25 + msb) / area2x; factor_8_44 is 2^52 / area2x = y * 2^(27 - msb).
    // Since msb <= 36, (27 - msb) can be negative (down to -9) when area2x > 2^27.
    int out_shift = 27 - msb;
    uint64_t factor_8_44 = (out_shift >= 0) ? (static_cast<uint64_t>(y) << out_shift)
                                            : (static_cast<uint64_t>(y) >> (-out_shift));

    return factor_8_44;
}



uint32_t ComputeRecip(uint32_t x)
{
    // Number needs to be in range 0-1
    assert(__builtin_clz(x) >= 8);
    
    // Big limitation
    // x cannot be smaller than 1/(2^8)
    // Format :
    // 0b00000000.xxxxxxxx yyyyyyyyyyyyyyyy
    assert(__builtin_clz(x) <= 15);
    
    uint32_t lut_index = (x & 0b111111110000000000000000) >> 16;
    uint32_t lut_val = recip_lut[lut_index];
    return reciprocal_approxFXP(x, lut_val);
}

void ComputeLUT(uint32_t radix)
{
    //0.10..14
    
    for (int i = 1; i < LUT_SIZE; ++i)
    {
        float fi = (float)i;
        fi /= LUT_SCALE;
        
        float rec_fi = 1.0f / fi;
        float adj_rec_fi = (rec_fi * 16777216.0f);
        assert(adj_rec_fi <= std::numeric_limits<uint32_t>::max());
        recip_lut[i] = (uint32_t)(adj_rec_fi);
    }
}

}
