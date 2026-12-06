
#ifndef SIMUL_RAM_HPP
#define SIMUL_RAM_HPP

#include <cstdint>
#include <algorithm>

//#define RAM_SIZE 1048576
#define RAM_SIZE 8388608
// RAM size
// 1048576 * 4B = 4194304B

class SimulRAM
{
public:
    uint32_t ram[RAM_SIZE];
    
    void ReadBlock(uint32_t block_addr, uint32_t* mem_block, uint32_t block_size)
    {
        block_addr &= ~(block_size - 1); // Align block address to block size
        std::memcpy(mem_block, &ram[block_addr], block_size*4);
    }
};


#endif // !SIMUL_RAM_HPP
