
#ifndef WARP_DATA_HPP
#define WARP_DATA_HPP

#include <cstdint>
#include <vector>

#include "params.hpp"

#define WARP_MAX_DATA_SIZE 4 // pos.x, pos.y, z, w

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
    // At launch, the first thread_data_size values of { pos.x, pos.y, z, w } are written to
    // registers reg_warp_write and up. pos is written as integers (see V_CVTIF_F32).
    uint8_t thread_data_size = WARP_MAX_DATA_SIZE;
    uint8_t reg_warp_write = 0;
    uint16_t exec_mask = 0xFFFF;
};

struct WarpMemory
{
    std::vector<Warp> warps;
};

// Output of the ROP
struct Fragment
{
    Vec2i pos;
    float z;
    Vec4 color;
};


#endif // !WARP_DATA_HPP
