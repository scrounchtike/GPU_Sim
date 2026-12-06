
#ifndef REGFILE_HPP
#define REGFILE_HPP

#include <cstdint>
#include <memory>
#include <cassert>

// SM architecture
// 32 warps of 16 threads
// 64 registers per thread
// total = 32 * 16 * 64 = 32768 registers
// total = 32768 * 4 bytes = 131072 bytes = 128KB

// 4 Banks of 8 BRAMs each

// Configuration of the BRAMs :
// 512 × 72 -> 512 x 64
// 512 x 8B
#define REGFILE_NUM_ROWS 512
#define REGFILE_ROW_SIZE 16

#define REGFILE_NUM_BANKS 4

class Regfile
{
public:
    
    struct Input
    {
        uint8_t write_enable[REGFILE_NUM_BANKS];
        //uint8_t write_warp[REGFILE_NUM_BANKS];
        //uint8_t write_reg[REGFILE_NUM_BANKS];
        uint8_t bank_write_row[REGFILE_NUM_BANKS];
        uint32_t write_data[REGFILE_NUM_BANKS][REGFILE_ROW_SIZE];
        
        
        //uint8_t read_warp[REGFILE_NUM_BANKS];
        //uint8_t read_reg[REGFILE_NUM_BANKS];
        uint8_t bank_read_row[REGFILE_NUM_BANKS];
    }
    __input;
    
    struct Output
    {
        uint32_t readdata[REGFILE_NUM_BANKS][REGFILE_ROW_SIZE];
    }
    __output;
    
    void ComputeBankAddr(uint8_t reg, uint8_t warp, uint8_t& bank, uint8_t& row)
    {
        bank = (reg + warp) & 3;
        row = (warp << 4) | (reg >> 2);
    }
    
    void Simulate()
    {
        for (int i = 0; i < REGFILE_NUM_BANKS; ++i)
        {
            if (__input.write_enable[i])
            {
                std::memcpy(banks[i].regs[__input.bank_write_row[i]], __input.write_data[i], sizeof(uint32_t) * REGFILE_ROW_SIZE);
            }
            
            std::memcpy(__output.readdata[i], banks[i].regs[__input.bank_read_row[i]], sizeof(uint32_t) * REGFILE_ROW_SIZE);
        }
    }
    
    
private:
    
    struct Bank
    {
        uint32_t regs[REGFILE_NUM_ROWS][REGFILE_ROW_SIZE];
    };
    Bank banks[REGFILE_NUM_BANKS];
};

#endif // !REGFILE_HPP
