
#ifndef OPERAND_COLLECTOR_HPP
#define OPERAND_COLLECTOR_HPP

#include <bit>
#include <cstdint>
#include <cstring>

#include "params.hpp"
#include "decode.hpp"
#include "Regfile.hpp"

namespace HLSimul
{

// Holds one instruction while its operands are read:
//   1. The scheduler gives it an instruction.
//   2. It requests the next register or constant it needs from the OC controller, one per cycle.
//   3. If the controller grants it, the data arrives in the next cycle and is stored, while the
//      following one is requested. Otherwise it requests the same one again.
//   4. Once it has every operand, it is ready, until the dispatcher releases the instruction.
class OperandCollector
{
public:
    
    Decode decoder;
    
    struct Input
    {
        // From scheduler
        uint32_t instruction;
        uint8_t warp_idx;
        bool start;
        
        // From OC Controller: the operand will be on regread[read_bank], or on constread, in the
        // next cycle
        bool read_granted;
        uint8_t read_bank;
        
        // From regfile: data of the reads granted in the previous cycle
        uint32_t regread[REGFILE_NUM_BANKS][NUM_THREADS];
        // From ConstantBuffer: same timing
        uint32_t constread;
        
        // From dispatcher
        bool dispatched;
    }
    __input = {};
    
    struct Output
    {
        // To scheduler
        bool ready_for_new_instruction;
        
        // To OC Controller
        bool request_read_valid;
        bool request_read_constant; // request_read_reg is a constant
        uint8_t request_read_reg;
        uint8_t request_read_warp;
        
        // To dispatcher
        bool ready_to_dispatch;
        
        // To Core / SFU
        uint32_t ops[NUM_OPERANDS_PER_OC][NUM_THREADS];
        DecodeSignals inst_decoded;
        uint8_t warp_idx;
    }
    __output = {};
    
    struct Internal
    {
        bool busy; // Holds an instruction
        uint8_t warp_idx;
        DecodeSignals inst_decoded;
        
        // Operands A, B and C
        uint32_t ops[NUM_OPERANDS_PER_OC][NUM_THREADS];
        uint8_t op_reg[NUM_OPERANDS_PER_OC];
        bool op_is_constant[NUM_OPERANDS_PER_OC];
        bool op_waiting[NUM_OPERANDS_PER_OC]; // Read not granted yet
        
        // Read granted in the previous cycle: ops[arriving_op] is on regread[arriving_bank], or on
        // constread
        bool arriving;
        uint8_t arriving_op;
        bool arriving_constant;
        uint8_t arriving_bank;
    }
    __internal = {};
    
    void Reset()
    {
        __internal = {};
    }
    
    void Comb()
    {
        // Request the first operand still waiting
        __output.request_read_valid = false;
        request_op = 0;
        for (int op = 0; op < NUM_OPERANDS_PER_OC; ++op)
        {
            if (__internal.op_waiting[op])
            {
                __output.request_read_valid = true;
                request_op = op;
                break;
            }
        }
        __output.request_read_constant = __internal.op_is_constant[request_op];
        __output.request_read_reg = __internal.op_reg[request_op];
        __output.request_read_warp = __internal.warp_idx;
        
        __output.ready_for_new_instruction = !__internal.busy;
        __output.ready_to_dispatch = __internal.busy && !__output.request_read_valid && !__internal.arriving;
        
        std::memcpy(__output.ops, __internal.ops, sizeof(__output.ops));
        __output.inst_decoded = __internal.inst_decoded;
        __output.warp_idx = __internal.warp_idx;
    }
    
    void Simulate()
    {
        // Store the operand granted in the previous cycle
        if (__internal.arriving && __internal.arriving_constant)
        {
            for (int i = 0; i < NUM_THREADS; ++i)
                __internal.ops[__internal.arriving_op][i] = __input.constread;
        }
        else if (__internal.arriving)
            std::memcpy(__internal.ops[__internal.arriving_op], __input.regread[__internal.arriving_bank], sizeof(__internal.ops[0]));
        
        // Remember this cycle's grant
        __internal.arriving = __input.read_granted;
        __internal.arriving_op = request_op;
        __internal.arriving_constant = __internal.op_is_constant[request_op];
        __internal.arriving_bank = __input.read_bank;
        if (__input.read_granted)
            __internal.op_waiting[request_op] = false;
        
        if (__input.dispatched)
            __internal.busy = false;
        
        if (__input.start) // Only when ready_for_new_instruction
            LoadInstruction();
    }
    
private:
    
    // Wire: from Comb() to the registers. Operand being requested.
    uint8_t request_op = 0;
    
    void LoadInstruction()
    {
        __internal.busy = true;
        __internal.warp_idx = __input.warp_idx;
        __internal.inst_decoded = decoder.DecodeInst(__input.instruction);
        
        const DecodeSignals& inst = __internal.inst_decoded;
        const ISA::OP_SRC op_src[NUM_OPERANDS_PER_OC] = { inst.opa_src, inst.opb_src, inst.opc_src };
        for (int op = 0; op < NUM_OPERANDS_PER_OC; ++op)
        {
            ISA::OP_SRC src = op_src[op];
            __internal.op_waiting[op] = src == ISA::OP_REGA || src == ISA::OP_REGB ||
                                       src == ISA::OP_REGC || src == ISA::OP_REGD;
            __internal.op_reg[op] = src == ISA::OP_REGA ? inst.reg_srca
                                  : src == ISA::OP_REGB ? inst.reg_srcb
                                  : src == ISA::OP_REGC ? inst.reg_srcc
                                  :                       inst.reg_d;
            __internal.op_is_constant[op] = (src == ISA::OP_REGA && inst.srca_is_constant) ||
                                            (src == ISA::OP_REGB && inst.srcb_is_constant);
            
            // An instruction has at most one immediate. It is stored now, when no register can
            // arrive, so there is still a single operand stored per cycle. Unused operands keep
            // their old value.
            if (src == ISA::OP_IMM)
            {
                for (int i = 0; i < NUM_THREADS; ++i)
                    __internal.ops[op][i] = std::bit_cast<uint32_t>(inst.fimm32);
            }
        }
    }
};

}


#endif // !OPERAND_COLLECTOR_HPP
