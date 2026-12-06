
#ifndef TEX_MORTON_HPP
#define TEX_MORTON_HPP

#include <cstdint>
#include <cstdlib>
#include <algorithm>

namespace TexMorton
{

// Finds the next power of two (e.g., 500 -> 512)
inline uint32_t NextPowerOfTwo(uint32_t v) {
    v--;
    v |= v >> 1;
    v |= v >> 2;
    v |= v >> 4;
    v |= v >> 8;
    v |= v >> 16;
    v++;
    return v;
}

inline uint32_t Part1By1(uint32_t x) {
    x &= 0x0000ffff;
    x = (x ^ (x <<  8)) & 0x00ff00ff;
    x = (x ^ (x <<  4)) & 0x0f0f0f0f;
    x = (x ^ (x <<  2)) & 0x33333333;
    x = (x ^ (x <<  1)) & 0x55555555;
    return x;
}

inline uint32_t GetMortonIndex(uint32_t x, uint32_t y) {
    return (Part1By1(y) << 1) | Part1By1(x);
}

}


#endif // !TEX_MORTON_HPP
