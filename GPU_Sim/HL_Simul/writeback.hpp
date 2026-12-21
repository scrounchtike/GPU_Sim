
#ifndef WRITEBACK_HPP
#define WRITEBACK_HPP

#include <cassert>
#include <cstdint>
#include <cstring>

#include "params.hpp"
#include "Regfile.hpp"
#include "warp_data.hpp"

namespace HLSimul
{

// Shares the register file write ports (one write per bank per cycle).
// Priority: core (it cannot stall), then SFU, then the initial registers of new warps.
// An SFU result that loses its bank to the core waits in a one entry buffer.
class Writeback
{
public:
    
    struct Input
    {
        // From Core
        bool res_core_valid;
        uint32_t res_core[NUM_THREADS];
        uint8_t res_core_regd;
        uint8_t res_core_warp_idx;
        bool res_core_wb[NUM_THREADS];
        
        // From SFU
        bool res_sfu_valid;
        uint32_t res_sfu[NUM_THREADS];
        uint8_t res_sfu_regd;
        uint8_t res_sfu_warp_idx;
        bool res_sfu_wb[NUM_THREADS];
        
        // Warp launch: load_count registers from load_regd. Held until load_ready.
        bool load_valid;
        uint8_t load_warp_idx;
        uint8_t load_regd;
        uint8_t load_count;
        uint32_t load_data[WARP_MAX_DATA_SIZE][NUM_THREADS];
        
        // From main memory
        
    }
    __input = {};
    
    struct Output
    {
        // To register
        bool write_enable[REGFILE_NUM_BANKS][REGFILE_ROW_SIZE];
        uint16_t bank_write_row[REGFILE_NUM_BANKS];
        uint32_t write_data[REGFILE_NUM_BANKS][REGFILE_ROW_SIZE];
        
        // To SFU
        bool halt_sfu;
        
        // To scheduler: these warps can issue their next instruction
        bool core_retire_valid;
        uint8_t core_retire_warp_idx;
        bool sfu_retire_valid;
        uint8_t sfu_retire_warp_idx;
        
        // Last registers of the warp launch written in this cycle
        bool load_ready;
    }
    __output = {};
    
    struct Internal
    {
        bool has_saved_data;
        uint32_t sfu_saved_data[NUM_THREADS];
        bool sfu_saved_wb[NUM_THREADS];
        uint8_t sfu_saved_regd;
        uint8_t sfu_saved_warp_idx;
        
        uint8_t load_count_done; // Registers of the warp launch already written
    }
    __internal = {};
    
    void Reset()
    {
        __internal = {};
    }
    
    void Comb()
    {
        __output = {};
        save_sfu = false;
        drain_saved = false;
        load_count_next = __internal.load_count_done;
        
        bool bank_used[REGFILE_NUM_BANKS] = {};
        
        // Returns false if the bank is already taken in this cycle
        auto TryWrite = [&](uint8_t reg, uint8_t warp_idx, const bool* wb, const uint32_t* data)->bool
        {
            bool any_wb = false;
            for (int i = 0; i < NUM_THREADS; ++i)
                any_wb |= wb[i];
            if (!any_wb)
                return true; // Nothing to write
            
            uint8_t bank;
            uint16_t row;
            Regfile::ComputeBankAddr(reg, warp_idx, bank, row);
            if (bank_used[bank])
                return false;
            
            bank_used[bank] = true;
            __output.bank_write_row[bank] = row;
            std::memcpy(__output.write_enable[bank], wb, sizeof(__output.write_enable[bank]));
            std::memcpy(__output.write_data[bank], data, sizeof(__output.write_data[bank]));
            return true;
        };
        
        // Core
        if (__input.res_core_valid)
        {
            TryWrite(__input.res_core_regd, __input.res_core_warp_idx, __input.res_core_wb, __input.res_core);
            __output.core_retire_valid = true;
            __output.core_retire_warp_idx = __input.res_core_warp_idx;
        }
        
        // SFU
        if (__internal.has_saved_data)
        {
            drain_saved = TryWrite(__internal.sfu_saved_regd, __internal.sfu_saved_warp_idx, __internal.sfu_saved_wb, __internal.sfu_saved_data);
            __output.sfu_retire_valid = drain_saved;
            __output.sfu_retire_warp_idx = __internal.sfu_saved_warp_idx;
            __output.halt_sfu = __input.res_sfu_valid; // The buffer is full
        }
        else if (__input.res_sfu_valid)
        {
            bool written = TryWrite(__input.res_sfu_regd, __input.res_sfu_warp_idx, __input.res_sfu_wb, __input.res_sfu);
            save_sfu = !written;
            __output.sfu_retire_valid = written;
            __output.sfu_retire_warp_idx = __input.res_sfu_warp_idx;
        }
        
        // Warp launch: as many registers as there are free banks, in order
        if (__input.load_valid)
        {
            assert(__input.load_count <= WARP_MAX_DATA_SIZE);
            
            bool wb[NUM_THREADS];
            std::memset(wb, true, sizeof(wb));
            while (load_count_next < __input.load_count &&
                   TryWrite(__input.load_regd + load_count_next, __input.load_warp_idx, wb, __input.load_data[load_count_next]))
                ++load_count_next;
            __output.load_ready = load_count_next == __input.load_count;
        }
    }
    
    void Simulate()
    {
        __internal.load_count_done = __output.load_ready ? 0 : load_count_next;
        
        if (drain_saved)
            __internal.has_saved_data = false;
        
        if (save_sfu)
        {
            __internal.has_saved_data = true;
            __internal.sfu_saved_regd = __input.res_sfu_regd;
            __internal.sfu_saved_warp_idx = __input.res_sfu_warp_idx;
            std::memcpy(__internal.sfu_saved_wb, __input.res_sfu_wb, sizeof(__internal.sfu_saved_wb));
            std::memcpy(__internal.sfu_saved_data, __input.res_sfu, sizeof(__internal.sfu_saved_data));
        }
    }
    
private:
    
    // Wires: from Comb() to the registers
    bool save_sfu = false;
    bool drain_saved = false;
    uint8_t load_count_next = 0;
};

}


#endif // !WRITEBACK_HPP
