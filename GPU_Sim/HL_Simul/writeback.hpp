

#ifndef WRITEBACK_HPP
#define WRITEBACK_HPP

#include "Regfile.hpp"

#include <cassert>

class Writeback
{
public:
    
    struct Input
    {
        // From Core
        uint32_t res_core[NUM_THREADS];
        uint8_t res_core_regd;
        uint8_t res_core_warp_idx;
        bool res_core_wb;
        
        // From SFU
        uint32_t res_sfu[NUM_THREADS];
        uint8_t res_sfu_regd;
        uint8_t res_sfu_warp_idx;
        bool res_sfu_wb;
        
        // From main memory
        
    }
    __input;
    
    struct Output
    {
        // To register
        uint8_t write_enable[REGFILE_NUM_BANKS];
        uint8_t bank_write_row[REGFILE_NUM_BANKS];
        uint32_t write_data[REGFILE_NUM_BANKS][REGFILE_ROW_SIZE];
        
        // To SFU
        bool halt_sfu;
    }
    __output;
    
    struct Internal
    {
        bool has_saved_data = false;
        uint32_t sfu_saved_data[NUM_THREADS];
        uint8_t sfu_bank, sfu_row;
        uint8_t res_sfu_warp_idx;
    }
    __internal;
    
    void Comb()
    {
        auto ComputeBankAddr = [](uint8_t reg, uint8_t warp, uint8_t& bank, uint8_t& row)
        {
            bank = (reg + warp) & 3;
            row = (warp << 4) | (reg >> 2);
        };
        
        uint8_t core_bank, core_row;
        ComputeBankAddr(__input.res_core_regd, __input.res_core_warp_idx, core_bank, core_row);
        if (__input.res_core_wb)
        {
            __output.write_enable[core_bank] = 1;
            __output.bank_write_row[core_bank] = core_row;
            std::memcpy(__output.write_data[core_bank], __input.res_core, sizeof(uint32_t) * NUM_THREADS);
        }
        
        uint8_t sfu_bank, sfu_row;
        ComputeBankAddr(__input.res_sfu_regd, __input.res_sfu_warp_idx, sfu_bank, sfu_row);
        
        bool bank_conflict = (core_bank == sfu_bank) && __input.res_sfu_wb && __input.res_core_wb;
        if (bank_conflict)
        {
            if (__internal.has_saved_data)
            {
                assert(false);
            }
            // Conflict on writing to bank for both results
            __internal.has_saved_data = true;
            //__internal.res_sfu_regd = __input.res_sfu_regd;
            __internal.sfu_bank = sfu_bank;
            __internal.sfu_row = sfu_row;
            __internal.res_sfu_warp_idx = __input.res_sfu_warp_idx;
            std::memcpy(__internal.sfu_saved_data, __input.res_sfu, sizeof(uint32_t) * NUM_THREADS);
            
            __output.halt_sfu = true;
        }
        
        if (__internal.has_saved_data)
        {
            assert(__input.res_sfu_wb == false);
            
            __output.write_enable[__internal.sfu_bank] = 1;
            __output.bank_write_row[__internal.sfu_bank] = __internal.sfu_row;
            std::memcpy(__output.write_data[__internal.sfu_bank], __internal.sfu_saved_data, sizeof(uint32_t) * NUM_THREADS);
            __internal.has_saved_data = false;
            __output.halt_sfu = false;
        }
        else if (__input.res_sfu_wb && !bank_conflict)
        {
            __output.write_enable[sfu_bank] = 1;
            __output.bank_write_row[sfu_bank] = sfu_row;
            std::memcpy(__output.write_data[sfu_bank], __input.res_sfu, sizeof(uint32_t) * NUM_THREADS);
        }
    }
    
    void Simulate()
    {
        
    }
    
};


#endif // !WRITEBACK_HPP
