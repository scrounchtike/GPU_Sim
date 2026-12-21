
#ifndef REGFILE_HPP
#define REGFILE_HPP

#include <cassert>
#include <cstdint>
#include <cstring>

#include "params.hpp"

// SM architecture
// 32 warps of 16 threads
// 32 registers per thread
// total = 32 * 16 * 32 = 16384 registers
// total = 16384 * 4 bytes = 65536 bytes = 64KB

// Drawing of the layout : docs/regfile_bram_layout.pdf
//
// A row is one register of the 16 threads of a warp : 512 bits. Each bank is 8 RAMB36E2 side by
// side, in simple dual port mode (1 read port + 1 write port, 512 x 72, 64 bits used).
// The width sets the number of BRAMs, whatever the number of rows used (up to 512) :
//   2 banks : 16 BRAMs (11% of the KV260's 144), 512 rows used out of 512
//   4 banks : 32 BRAMs (22%),                    256 rows used out of 512
//
// Throughput, in instructions per cycle (16 or 32 warps give the same) :
//             1 register    2 registers    FMA     mix with 5% SFU
//   2 banks      0.99          0.68        0.51        0.72
//   4 banks      0.99          0.74        0.59        0.76
//
// Why not URAM : a bank would also need 8 of them to be 512 bits wide, but their 4096 rows would
// be almost empty. They are better kept for deep memories (caches, framebuffer).
#ifndef REGFILE_NUM_BANKS
#define REGFILE_NUM_BANKS 2 // Power of 2
#endif

#define REGFILE_REGS_PER_BANK (NUM_REGS_PER_THREAD / REGFILE_NUM_BANKS) // Of each warp
#define REGFILE_NUM_ROWS (NUM_WARPS * REGFILE_REGS_PER_BANK)
#define REGFILE_ROW_SIZE 16

static_assert((REGFILE_NUM_BANKS & (REGFILE_NUM_BANKS - 1)) == 0, "The number of banks must be a power of 2");
static_assert(REGFILE_NUM_ROWS <= 512, "A bank must fit in the depth of a 512 x 72 BRAM");
static_assert(REGFILE_ROW_SIZE == NUM_THREADS, "A row holds one register of every thread of a warp");

namespace HLSimul
{

class Regfile
{
public:
    
    struct Input
    {
        // From writeback
        bool write_enable[REGFILE_NUM_BANKS][REGFILE_ROW_SIZE]; // Per thread (BRAM byte enables)
        uint16_t bank_write_row[REGFILE_NUM_BANKS];
        uint32_t write_data[REGFILE_NUM_BANKS][REGFILE_ROW_SIZE];
        
        // From OC Controller
        bool bank_read_enable[REGFILE_NUM_BANKS];
        uint16_t bank_read_row[REGFILE_NUM_BANKS];
    }
    __input = {};
    
    struct Output
    {
        // Last row read, available from the cycle after its request
        uint32_t readdata[REGFILE_NUM_BANKS][REGFILE_ROW_SIZE];
    }
    __output = {};
    
    struct Internal
    {
        uint32_t banks[REGFILE_NUM_BANKS][REGFILE_NUM_ROWS][REGFILE_ROW_SIZE];
        uint32_t readdata[REGFILE_NUM_BANKS][REGFILE_ROW_SIZE]; // BRAM output register
    }
    __internal = {};
    
    // Consecutive registers of a warp are in different banks
    static void ComputeBankAddr(uint8_t reg, uint8_t warp, uint8_t& bank, uint16_t& row)
    {
        assert(reg < NUM_REGS_PER_THREAD); // Would alias a register of the next warp
        
        // Only bit selections, all these constants are powers of 2
        bank = (reg + warp) % REGFILE_NUM_BANKS;
        row = warp * REGFILE_REGS_PER_BANK + reg / REGFILE_NUM_BANKS;
    }
    
    // Power up state. The reset signal of a real BRAM does not clear its rows.
    void Reset()
    {
        std::memset(&__internal, 0, sizeof(__internal));
    }
    
    void Comb()
    {
        std::memcpy(__output.readdata, __internal.readdata, sizeof(__output.readdata));
    }
    
    void Simulate()
    {
        for (int bi = 0; bi < REGFILE_NUM_BANKS; ++bi)
        {
            // Read first (READ_FIRST mode): reading the row being written returns its old data.
            // Without a read, the output register holds its value.
            if (__input.bank_read_enable[bi])
                std::memcpy(__internal.readdata[bi], __internal.banks[bi][__input.bank_read_row[bi]], sizeof(__internal.readdata[bi]));
            
            uint32_t* write_row = __internal.banks[bi][__input.bank_write_row[bi]];
            for (int i = 0; i < REGFILE_ROW_SIZE; ++i)
            {
                if (__input.write_enable[bi][i])
                    write_row[i] = __input.write_data[bi][i];
            }
        }
    }
};

}

#endif // !REGFILE_HPP
