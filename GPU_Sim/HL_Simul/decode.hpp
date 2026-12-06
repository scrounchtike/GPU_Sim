
#ifndef DECODE_HPP
#define DECODE_HPP

#include "../ISA/isa.hpp"

struct DecodeSignals
{
    uint32_t instruction;
    uint8_t opcode;
    ISA::INST_TYPE inst_type;
    bool predicated;
    bool pred_polarity;
    
    uint8_t reg_srca, reg_srcb, reg_d;
    uint16_t immediate;
    float fimm32;
    
    uint8_t res_sel;
    uint8_t oprt;
    bool is_sfu;
    bool wb;
    bool vcc_wb;
    uint8_t cond;
    
    ISA::OP_SRC opa_src;
    ISA::OP_SRC opb_src;
    ISA::OP_SRC opc_src;
};

class Decode
{
public:
    
    DecodeSignals DecodeInst(uint32_t instruction)
    {
        DecodeSignals decode_signals;
        
        decode_signals.instruction = instruction;
        uint8_t opcode = (instruction & ISA::OPCODE_MASK) >> ISA::OPCODE_LOC;
        decode_signals.opcode = opcode;
        decode_signals.inst_type = ISA::OPCODE_TO_INST_TYPE.at(decode_signals.opcode);
        uint8_t cond = (instruction & ISA::COND_DEC_MASK) >> ISA::COND_DEC_LOC;
        decode_signals.predicated = (cond & 0b10);
        decode_signals.pred_polarity = (cond & 0b01);
        
        decode_signals.reg_srca = (instruction & ISA::SRCA_MASK) >> ISA::SRCA_LOC;
        decode_signals.reg_srcb = (instruction & ISA::SRCB_MASK) >> ISA::SRCB_LOC;
        decode_signals.reg_d = (instruction & ISA::DEST_MASK) >> ISA::DEST_LOC;
        
        decode_signals.immediate = (instruction & ISA::SIMM_MASK) >> ISA::SIMM_LOC;
        __fp16 fimm16 = *reinterpret_cast<__fp16*>(&decode_signals.immediate);
        decode_signals.fimm32 = (float)fimm16;
        
        ISA::Decoded decoded = ISA::decode_table[opcode];
        decode_signals.oprt = decoded.oprt;
        decode_signals.res_sel = decoded.res_sel;
        decode_signals.is_sfu = decoded.is_sfu;
        decode_signals.wb = decoded.wb;
        decode_signals.vcc_wb = decoded.vccwb;
        decode_signals.cond = decoded.cond;
        
        // Operand collector modes
        //        | DEST  | OPA   | OPB   | OPC   |
        // NONE   |  ---  |  ---  |  ---  |  ---  |
        // VOP1   | reg_d | reg_a |  ---  |  ---  |
        // VOP2   | reg_d | reg_a | reg_b |  ---  |
        // VOP3   | reg_d | reg_a | reg_b | reg_d |
        // VOP1K  | reg_d | IMM32 |  ---  |  ---  |
        // VOP2K  | reg_d | reg_d | IMM32 |  ---  |
        // VOPC2  |  ---  | reg_a | reg_b |  ---  |
        // VOPCK  |  ---  | reg_d | IMM32 |  ---  |
        // VOPWR  | reg_d | reg_a |  ---  |  ---  |
        // VOPWRK | reg_d | IMM32 |  ---  |  ---  |
        decode_signals.opa_src = ISA::INST_TYPE_TO_OPA_SRC.at(decode_signals.inst_type);
        decode_signals.opb_src = ISA::INST_TYPE_TO_OPB_SRC.at(decode_signals.inst_type);
        decode_signals.opc_src = ISA::INST_TYPE_TO_OPC_SRC.at(decode_signals.inst_type);
        
        return decode_signals;
    }
};


#endif // !DECODE
