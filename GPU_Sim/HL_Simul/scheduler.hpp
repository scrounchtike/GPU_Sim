
#ifndef SCHEDULER_HPP
#define SCHEDULER_HPP

#include <cstdint>

#define NUM_WARPS 32

#define NUM_OPERAND_COLLECTORS 4
#define NUM_SFU_OPERAND_COLLECTORS 1

#define NUM_WARP_SCHED_SEARCH 8

#define MAX_NUM_INSTRUCTIONS 256
struct InstructionBuffer
{
    uint32_t instructions[MAX_NUM_INSTRUCTIONS];
    uint32_t num_instructions;
};

class Scheduler
{
public:
    
    InstructionBuffer inst_buffer;
    
    struct Input
    {
        bool oc_ready[NUM_OPERAND_COLLECTORS];
        bool sfu_oc_ready[NUM_SFU_OPERAND_COLLECTORS];
    }
    __input;
    
    struct Output
    {
        uint32_t instruction;
        uint32_t warp_id;
        uint8_t warp_idx;
        uint8_t oc_start;
        
        uint8_t oc_target;
        uint8_t sfu_oc_target;
    }
    __output;
    
    void Comb()
    {
        
    }
    
    void Simulate()
    {
        // Find the first valid warp ready to be dispatched
        bool warp_found = 0;
        for (int i = 0; i < NUM_WARP_SCHED_SEARCH; ++i)
        {
            if (!warp_valid[warp_idx_start + i])
                continue;
            if (warp_done[warp_idx_start + i])
                continue;
            
            if (warp_in_flight[warp_idx_start + i])
                continue;
            
            uint32_t warp_pc = pc[warp_idx_start + i];
            uint32_t instruction = inst_buffer.instructions[warp_pc];
            uint8_t opcode = (instruction & ISA::OPCODE_MASK) >> ISA::OPCODE_LOC;
            bool is_sfu = (opcode >= 0x8A && opcode <= 0x8F);
            
            __output.sfu_oc_target = 0;
            
            if (!is_sfu)
            {
                uint8_t oc_ready = NUM_OPERAND_COLLECTORS + 1;
                for (int oci = 0; oci < NUM_OPERAND_COLLECTORS; ++oci)
                {
                    if (__input.oc_ready[oci])
                    {
                        oc_ready = oci;
                        break;
                    }
                }
                if (oc_ready > NUM_OPERAND_COLLECTORS)
                {
                    // Could not find a ready OC for the instruction
                    continue;
                }
                __output.oc_target = oc_ready;
            }
            else
            {
                if (!__input.sfu_oc_ready[0])
                    continue;
                __output.sfu_oc_target = 1;
            }
            
            bool last_inst = (warp_pc == (inst_buffer.num_instructions - 1));
            warp_done[warp_idx_start + i] = last_inst;
            ++pc[warp_idx_start + i];
            
            __output.instruction = instruction;
            __output.warp_idx = warp_idx_start + i;
            __output.warp_id = warp_id[warp_idx_start + i];
            __output.oc_start = 1;
            
            warp_in_flight[warp_idx_start + i] = 1;
            
            warp_found = 1;
            break; // Found one valid warp
        }
        
        if (!warp_found)
        {
            __output.oc_start = 0;
        }
        
        warp_idx_start = (warp_idx_start + NUM_WARP_SCHED_SEARCH) % NUM_WARPS;
    }
    
    void Reset()
    {
        warp_idx_start = 0;
        std::memset(pc, 0, sizeof(pc));
        std::memset(warp_id, 0, sizeof(warp_id));
        std::memset(warp_valid, 0, sizeof(warp_valid));
        std::memset(warp_done, 0, sizeof(warp_done));
        std::memset(warp_in_flight, 0, sizeof(warp_in_flight));
    }
    
    uint8_t warp_idx_start = 0;
    
    uint32_t pc[NUM_WARPS];
    
    bool warp_id[NUM_WARPS];
    bool warp_valid[NUM_WARPS];
    bool warp_done[NUM_WARPS];
    bool warp_in_flight[NUM_WARPS];
    
};


#endif // !SCHEDULER_HPP
