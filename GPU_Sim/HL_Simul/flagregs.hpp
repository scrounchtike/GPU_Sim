
#ifndef FLAGREGS_HPP
#define FLAGREGS_HPP

#include <cstdint>
#include <cstring>

#include "params.hpp"

// One read port per execution unit
#define FLAG_PORT_CORE 0
#define FLAG_PORT_SFU 1
#define NUM_FLAG_PORTS 2

namespace HLSimul
{

// VCC flags and exec masks. Tells which threads of a dispatched instruction are enabled.
class FlagRegs
{
public:
    
    struct Input
    {
        // From the dispatched OCs
        uint8_t read_warp_idx[NUM_FLAG_PORTS];
        bool read_predicated[NUM_FLAG_PORTS];
        bool read_pred_polarity[NUM_FLAG_PORTS];
        
        // From Core
        bool write_enable[NUM_THREADS];
        uint8_t write_warp_idx;
        bool write_vcc[NUM_THREADS];
        
        // Warp launch
        bool launch_valid;
        uint8_t launch_warp_idx;
        uint16_t launch_exec_mask;
    }
    __input = {};
    
    struct Output
    {
        // To Core and SFU
        bool thread_enable[NUM_FLAG_PORTS][NUM_THREADS];
    }
    __output = {};
    
    struct Internal
    {
        bool vcc[NUM_WARPS][NUM_THREADS];
        uint16_t exec_mask[NUM_WARPS];
    }
    __internal = {};
    
    void Reset()
    {
        __internal = {};
    }
    
    void Comb()
    {
        for (int p = 0; p < NUM_FLAG_PORTS; ++p)
        {
            uint8_t warp_idx = __input.read_warp_idx[p];
            for (int i = 0; i < NUM_THREADS; ++i)
            {
                bool active = (__internal.exec_mask[warp_idx] >> i) & 1;
                bool pred_pass = !__input.read_predicated[p] ||
                                 __internal.vcc[warp_idx][i] == __input.read_pred_polarity[p];
                __output.thread_enable[p][i] = active && pred_pass;
            }
        }
    }
    
    void Simulate()
    {
        for (int i = 0; i < NUM_THREADS; ++i)
        {
            if (__input.write_enable[i])
                __internal.vcc[__input.write_warp_idx][i] = __input.write_vcc[i];
        }
        
        if (__input.launch_valid)
        {
            std::memset(__internal.vcc[__input.launch_warp_idx], 0, sizeof(__internal.vcc[0]));
            __internal.exec_mask[__input.launch_warp_idx] = __input.launch_exec_mask;
        }
    }
};

}

#endif // !FLAGREGS_HPP
