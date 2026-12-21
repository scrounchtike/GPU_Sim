
#ifndef SCHEDULER_HPP
#define SCHEDULER_HPP

#include <cstdint>

#include "params.hpp"

#include "../ISA/isa.hpp"

#define NUM_WARP_SCHED_SEARCH 8

#define MAX_NUM_INSTRUCTIONS 256

namespace HLSimul
{

struct InstructionBuffer
{
    uint32_t instructions[MAX_NUM_INSTRUCTIONS];
    uint32_t num_instructions;
};

// Issues at most one instruction per cycle. A warp has a single instruction in flight, so there
// are no data hazards to check. The warp becomes ready again when writeback retires it.
class Scheduler
{
public:
    
    struct Input
    {
        // From OCs
        bool oc_ready[NUM_OCS];
        
        // From writeback
        bool core_retire_valid;
        uint8_t core_retire_warp_idx;
        bool sfu_retire_valid;
        uint8_t sfu_retire_warp_idx;
        
        // Warp launch, into launch_warp_idx
        bool launch_valid;
        uint32_t launch_warp_id;
    }
    __input = {};
    
    struct Output
    {
        // To OCs
        bool oc_start;
        uint8_t oc_target;
        uint32_t instruction;
        uint32_t warp_id;
        uint8_t warp_idx;
        
        // Free warp slot for the next launch
        bool launch_ready;
        uint8_t launch_warp_idx;
        
        // To ROP: this warp retired its last instruction
        bool finish_valid;
        uint8_t finish_warp_idx;
    }
    __output = {};
    
    struct Internal
    {
        InstructionBuffer inst_buffer;
        
        uint8_t warp_idx_start;
        
        uint32_t pc[NUM_WARPS];
        uint32_t warp_id[NUM_WARPS];
        bool warp_valid[NUM_WARPS];
        bool warp_done[NUM_WARPS]; // Last instruction issued
        bool warp_in_flight[NUM_WARPS];
        
        // Slot of the next launch. Held until then, its registers can take several cycles to write.
        bool launch_slot_valid;
        uint8_t launch_slot;
    }
    __internal = {};
    
    void Reset()
    {
        __internal = {};
    }
    
    void Comb()
    {
        __output = {};
        
        // Find the first valid warp ready to be issued
        for (int i = 0; i < NUM_WARP_SCHED_SEARCH; ++i)
        {
            uint8_t warp_idx = (__internal.warp_idx_start + i) % NUM_WARPS;
            if (!__internal.warp_valid[warp_idx] || __internal.warp_done[warp_idx] || __internal.warp_in_flight[warp_idx])
                continue;
            
            uint32_t instruction = __internal.inst_buffer.instructions[__internal.pc[warp_idx]];
            uint8_t opcode = (instruction & ISA::OPCODE_MASK) >> ISA::OPCODE_LOC;
            bool is_sfu = ISA::decode_table[opcode].is_sfu;
            
            // Find a ready OC of the right type
            int first_oc = is_sfu ? SFU_OC : 0;
            int end_oc = is_sfu ? NUM_OCS : NUM_CORE_OCS;
            int oc_target = first_oc;
            while (oc_target < end_oc && !__input.oc_ready[oc_target])
                ++oc_target;
            if (oc_target == end_oc)
                continue;
            
            __output.oc_start = true;
            __output.oc_target = oc_target;
            __output.instruction = instruction;
            __output.warp_id = __internal.warp_id[warp_idx];
            __output.warp_idx = warp_idx;
            break;
        }
        
        __output.launch_ready = __internal.launch_slot_valid;
        __output.launch_warp_idx = __internal.launch_slot;
        
        for (int i = 0; i < NUM_WARPS; ++i)
        {
            if (__internal.warp_valid[i] && __internal.warp_done[i] && !__internal.warp_in_flight[i])
            {
                __output.finish_valid = true;
                __output.finish_warp_idx = i;
                break;
            }
        }
    }
    
    void Simulate()
    {
        uint32_t num_instructions = __internal.inst_buffer.num_instructions;
        
        if (__output.oc_start)
        {
            uint8_t warp_idx = __output.warp_idx;
            ++__internal.pc[warp_idx];
            __internal.warp_done[warp_idx] = __internal.pc[warp_idx] == num_instructions;
            __internal.warp_in_flight[warp_idx] = true;
        }
        
        if (__input.core_retire_valid)
            __internal.warp_in_flight[__input.core_retire_warp_idx] = false;
        if (__input.sfu_retire_valid)
            __internal.warp_in_flight[__input.sfu_retire_warp_idx] = false;
        
        if (__output.finish_valid)
            __internal.warp_valid[__output.finish_warp_idx] = false;
        
        if (__input.launch_valid)
        {
            uint8_t warp_idx = __output.launch_warp_idx;
            __internal.pc[warp_idx] = 0;
            __internal.warp_id[warp_idx] = __input.launch_warp_id;
            __internal.warp_valid[warp_idx] = true;
            __internal.warp_done[warp_idx] = num_instructions == 0;
            __internal.warp_in_flight[warp_idx] = false;
        }
        
        // Choose the next launch slot
        if (!__internal.launch_slot_valid || __input.launch_valid)
        {
            __internal.launch_slot_valid = false;
            for (int i = 0; i < NUM_WARPS; ++i)
            {
                if (!__internal.warp_valid[i])
                {
                    __internal.launch_slot_valid = true;
                    __internal.launch_slot = i;
                    break;
                }
            }
        }
        
        __internal.warp_idx_start = (__internal.warp_idx_start + NUM_WARP_SCHED_SEARCH) % NUM_WARPS;
    }
};

}


#endif // !SCHEDULER_HPP
