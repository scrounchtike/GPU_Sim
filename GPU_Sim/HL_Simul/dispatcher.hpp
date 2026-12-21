
#ifndef DISPATCHER_HPP
#define DISPATCHER_HPP

#include <cstdint>

#include "params.hpp"

namespace HLSimul
{

// Sends at most one instruction to the core and one to the SFU per cycle.
// Purely combinational: no __internal.
class Dispatcher
{
public:
    
    struct Input
    {
        // From OCs
        bool oc_ready_to_dispatch[NUM_OCS];
        // From SFU
        bool sfu_ready;
    }
    __input = {};
    
    struct Output
    {
        // To OCs
        bool oc_dispatched[NUM_OCS];
        // To Core and its input muxes
        bool core_start;
        uint8_t oc_select;
        // To SFU to accept new instruction
        bool sfu_start;
    }
    __output = {};
    
    void Comb()
    {
        __output = {};
        
        if (__input.sfu_ready && __input.oc_ready_to_dispatch[SFU_OC])
        {
            // Dispatch SFU instruction
            __output.oc_dispatched[SFU_OC] = true;
            __output.sfu_start = true;
        }
        
        for (int i = 0; i < NUM_CORE_OCS; ++i)
        {
            if (__input.oc_ready_to_dispatch[i])
            {
                __output.oc_dispatched[i] = true;
                __output.core_start = true;
                __output.oc_select = i;
                break;
            }
        }
    }
};

}


#endif // !DISPATCHER_HPP
