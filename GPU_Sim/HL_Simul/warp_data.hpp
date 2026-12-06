
#ifndef WARP_DATA_HPP
#define WARP_DATA_HPP

#include <cstdint>
#include <vector>

#include "core.hpp"

#include "../math.hpp"

struct WarpData
{
    Vec2i pos;
    float z;
    float w;
};

struct Warp
{
    uint32_t warp_id;
    WarpData warp_data[NUM_THREADS];
    uint8_t thread_data_size = 4;
    uint8_t reg_warp_write = 0;
    uint16_t exec_mask = 0xFFFF;
};

struct WarpMemory
{
    std::vector<Warp> warps;
};


#endif // !WARP_DATA_HPP
