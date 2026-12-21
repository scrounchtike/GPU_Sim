
#ifndef CONSTANT_BUFFER_HPP
#define CONSTANT_BUFFER_HPP

#include <cassert>
#include <cstdint>
#include <cstring>

#include "params.hpp"

namespace HLSimul
{

// C0 to C31: 32-bit values shared by every warp, written before the program runs.
// 1 read port + 1 write port. A constant is the same for all the threads, so the memory is only
// 32 x 32 bits: it fits in a few LUTs (distributed RAM), no BRAM needed.
// Same timing as the register file: the data is available in the cycle after the request.
class ConstantBuffer
{
public:
    
    struct Input
    {
        // From the host, while the core is idle
        bool write_enable;
        uint8_t write_index;
        uint32_t write_data;
        
        // From OC Controller
        bool read_enable;
        uint8_t read_index;
    }
    __input = {};
    
    struct Output
    {
        // Last constant read. To every OC, which copies it to all its threads
        uint32_t readdata;
    }
    __output = {};
    
    struct Internal
    {
        uint32_t constants[CONSTANT_BUFFER_SIZE];
        uint32_t readdata; // Output register
    }
    __internal = {};
    
    void Reset()
    {
        __internal = {};
    }
    
    void Comb()
    {
        __output.readdata = __internal.readdata;
    }
    
    void Simulate()
    {
        if (__input.read_enable)
        {
            assert(__input.read_index < CONSTANT_BUFFER_SIZE);
            __internal.readdata = __internal.constants[__input.read_index];
        }
        if (__input.write_enable)
        {
            assert(__input.write_index < CONSTANT_BUFFER_SIZE);
            __internal.constants[__input.write_index] = __input.write_data;
        }
    }
};

}

#endif // !CONSTANT_BUFFER_HPP
