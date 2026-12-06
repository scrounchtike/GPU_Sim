
#ifndef OPERAND_COLLECTOR_HPP
#define OPERAND_COLLECTOR_HPP

#include <cassert>

#include "decode.hpp"

#define NUM_THREADS 16

#define NUM_OCS 5


class OperandCollector
{
#define STATE_READ_IDLE 0
#define STATE_READ_OPA 1
#define STATE_READ_OPB 2
#define STATE_READ_OPC 3
#define STATE_READ_DONE 4
#define STATE_DISPATCH 5
    
public:
    
    Decode decoder;
    
    struct Input
    {
        // From scheduler
        uint32_t instruction;
        uint8_t warp_idx;
        bool start;
        
        // From regfile
        uint32_t regread[NUM_THREADS];
        
        // From OC Controller
        bool read_valid;
        
        // From dispatcher
        bool dispatched;
    }
    __input;
    
    struct Output
    {
        uint32_t ops[4][NUM_THREADS];
        
        // To scheduler
        bool ready_for_new_instruction;
        
        // To dispatcher
        bool ready_to_dispatch;
        
        // To OC Controller
        bool request_read_valid;
        uint8_t request_read_warp;
        uint8_t request_read_reg;
        
        uint32_t instruction;
        uint8_t warp_idx;
    }
    __output;
    
    struct Internal
    {
        uint32_t instruction;
        uint8_t warp_idx;
        
        DecodeSignals inst_decoded;
        
        //uint8_t inst_op_format = 0;
    }
    __internal;
    
    void Reset()
    {
        state = STATE_READ_IDLE;
        __output.ready_for_new_instruction = 1;
        __output.ready_to_dispatch = 0;
        __output.request_read_valid = 0;
    }
    
    // Return bool -> valid read performed that we have to wait on
    bool ReadControl(ISA::OP_SRC op_src, uint32_t op_storage[NUM_THREADS])
    {
        if (op_src == ISA::OP_SRC::OP_NONE)
        {
            __output.request_read_valid = 0;
            return false;
        }
        else if (op_src == ISA::OP_SRC::OP_REGA)
        {
            __output.request_read_valid = 1;
            __output.request_read_reg = __internal.inst_decoded.reg_srca;
            return true;
        }
        else if (op_src == ISA::OP_SRC::OP_REGB)
        {
            __output.request_read_valid = 1;
            __output.request_read_reg = __internal.inst_decoded.reg_srcb;
            return true;
        }
        else if (op_src == ISA::OP_SRC::OP_REGD)
        {
            __output.request_read_valid = 1;
            __output.request_read_reg = __internal.inst_decoded.reg_d;
            return true;
        }
        else if (op_src == ISA::OP_SRC::OP_IMM)
        {
            __output.request_read_valid = 0;
            for (int i = 0; i < NUM_THREADS; ++i)
                op_storage[i] = *reinterpret_cast<uint32_t*>(&__internal.inst_decoded.fimm32);
            return false;
        }
        
        return false;
    }
    
    void Comb()
    {
        ISA::OP_SRC opa_src = __internal.inst_decoded.opa_src;
        ISA::OP_SRC opb_src = __internal.inst_decoded.opb_src;
        ISA::OP_SRC opc_src = __internal.inst_decoded.opc_src;
        
        read_issued = 0;
        switch (state)
        {
            case STATE_READ_IDLE:
                __output.ready_to_dispatch = 0;
                __output.ready_for_new_instruction = 1;
                __output.request_read_valid = 0;
                break;
                
            case STATE_READ_OPA:
                __output.ready_to_dispatch = 0;
                __output.ready_for_new_instruction = 0;
                read_issued = ReadControl(opa_src, __output.ops[0]);
                read_issued_target = 0;
                
                if (opb_src == ISA::OP_SRC::OP_NONE)
                {
                    next_state = STATE_READ_DONE;
                }
                else
                {
                    next_state = STATE_READ_OPB;
                }
                
                break;
                
            case STATE_READ_OPB:
                __output.ready_to_dispatch = 0;
                __output.ready_for_new_instruction = 0;
                read_issued = ReadControl(opb_src, __output.ops[1]);
                read_issued_target = 1;
                
                if (opc_src == ISA::OP_SRC::OP_NONE)
                {
                    next_state = STATE_READ_DONE;
                }
                else
                {
                    next_state = STATE_READ_OPC;
                }
                
                break;
                
            case STATE_READ_OPC:
                __output.ready_to_dispatch = 0;
                __output.ready_for_new_instruction = 0;
                read_issued = ReadControl(opc_src, __output.ops[2]);
                read_issued_target = 2;
                next_state = STATE_READ_DONE;
                break;
                
//            case STATE_READ_OP3:
//                read_issued_target = 3;
//                break;
                
            case STATE_READ_DONE:
                __output.ready_to_dispatch = 0;
                __output.request_read_valid = 0;
                break;
                
            case STATE_DISPATCH:
                __output.ready_for_new_instruction = 0;
                __output.ready_to_dispatch = 1;
                break;
                
            default:
                next_state = STATE_READ_IDLE;
                break;
        };
    }
    
    void Comb2()
    {
        // Signals from dispatcher also available
        if (state == STATE_DISPATCH && __input.dispatched)
        {
            next_state = STATE_READ_IDLE;
        }
        
        bool any_save_ongoing = save_data_ongoing[0] | save_data_ongoing[1] | save_data_ongoing[2] | save_data_ongoing[3];
        if (state == STATE_READ_DONE && !any_save_ongoing)
        {
            next_state = STATE_DISPATCH;
        }
        
        for (int i = 0; i < 4; ++i)
        {
            if (save_data_ongoing[i])// && save_data_countdown[i] == 0)
            {
                // Data is ready this clock cycle
                save_data = true;
                save_target = i;
            }
        }
    }
    
    void Simulate()
    {
//        for (int i = 0; i < 4; ++i)
//        {
//            if (save_data_ongoing[i])
//            {
//                if (save_data_countdown[i] > 0)
//                {
//                    save_data_countdown[i]--;
//                }
//            }
//        }
        
        if (read_issued)
        {
            if (__input.read_valid)
            {
                state = next_state;
                
                //save_data_countdown[read_issued_target] = 1;
                save_data_ongoing[read_issued_target] = true;
            }
        }
        else
        {
            state = next_state;
        }
        
        if (save_data)
        {
            std::memcpy(__output.ops[save_target], __input.regread, sizeof(uint32_t) * NUM_THREADS);
            save_data_ongoing[save_target] = false;
        }
        
        if (state == STATE_READ_IDLE)
        {
            if (__input.start)
            {
                __internal.instruction = __input.instruction;
                __internal.warp_idx = __input.warp_idx;
                
                __internal.inst_decoded = decoder.DecodeInst(__internal.instruction);
                
                __output.request_read_warp = __input.warp_idx;
                state = STATE_READ_OPA;
            }
        }
    }
    
private:
    
    uint8_t state = STATE_READ_IDLE;
    
    uint8_t next_state = 0;
    bool read_issued = 0;
    
    bool save_data = 0;
    uint8_t save_target = 0;
    
    uint8_t read_issued_target;
    
    uint8_t save_data_countdown[4];
    bool save_data_ongoing[4];
    
};


#endif // !OPERAND_COLLECTOR_HPP
