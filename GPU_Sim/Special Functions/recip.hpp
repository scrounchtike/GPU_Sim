
#ifndef RECIP_HPP
#define RECIP_HPP

#include "../math.hpp"

namespace RECIP
{

uint32_t ComputeRecip8_24(uint32_t x);
uint64_t ComputeRecip8_44(uint64_t x);
uint32_t ComputeRecip(uint32_t x);

void ComputeLUT(uint32_t radix);

}

#endif // !RECIP_HPP
