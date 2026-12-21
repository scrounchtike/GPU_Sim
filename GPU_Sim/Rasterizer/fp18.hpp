#ifndef FP18_HPP
#define FP18_HPP

#include <cstdint>

// FP18: format of the depth buffer and of the hierarchical Z
// Unsigned floating-point, 3 bits of exponent and 15 bits of mantissa : [17:15] exponent, [14:0] mantissa
// 4 depths (a quad) fit exactly in one 72-bit URAM row
//
//   exponent != 0 : 1.mantissa * 2^(exponent - 8)      [2^-7, 1.0)
//   exponent == 0 : 0.mantissa * 2^-7 (denormals)      [0.0, 2^-7)
//
// Depth is reversed (1.0 = z-near, 0.0 = z-far), so the small steps close to 0.0 go to the far
// surfaces, which need them the most.
//
// With the exponent in the top bits, a larger depth is always a larger integer. The depth test and
// the hierarchical Z compare the 18 bits directly, they are never converted back.
namespace FP18
{

constexpr uint32_t NUM_BITS = 18;
constexpr uint32_t MANTISSA_BITS = 15;
constexpr uint32_t MAX = (1u << NUM_BITS) - 1; // Closest depth

// From 0.24 fixed-point (what the rasterizer interpolates)
// Hardware: leading one detection on the 7 top bits, then a right shift of 2 to 8
// Always rounds down, so a <= b means FromFXP24(a) <= FromFXP24(b)
constexpr uint32_t FromFXP24(uint32_t depthx)
{
    if (depthx >= (1u << 24))
        return MAX;
    
    uint32_t top_bits = depthx >> 17;
    uint32_t exponent = (top_bits == 0) ? 0 : 32 - __builtin_clz(top_bits); // 0 to 7
    uint32_t shift = (exponent == 0) ? 2 : exponent + 1;
    uint32_t mantissa = (depthx >> shift) & ((1u << MANTISSA_BITS) - 1); // Removes the implicit 1
    return (exponent << MANTISSA_BITS) | mantissa;
}

// Only for display and tests
constexpr float ToFloat(uint32_t depth)
{
    uint32_t exponent = depth >> MANTISSA_BITS;
    uint32_t mantissa = depth & ((1u << MANTISSA_BITS) - 1);
    if (exponent == 0)
        return (float)mantissa / (float)(1 << 22);
    return (float)((1u << MANTISSA_BITS) | mantissa) / (float)(1 << (23 - exponent));
}

static_assert(FromFXP24(0) == 0);
static_assert(FromFXP24((1u << 24) - 1) == MAX);
static_assert(FromFXP24(1u << 17) == FromFXP24((1u << 17) - 1) + 1); // Denormals to normals
static_assert(ToFloat(FromFXP24(1u << 23)) == 0.5f);

}

#endif // FP18_HPP
