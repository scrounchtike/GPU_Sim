
#ifndef CORE_HPP
#define CORE_HPP

#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "params.hpp"

#include "../ISA/isa.hpp"
#include "../FPU/pipelined_fpu.hpp"

#define CORE_PIPELINE_CYCLES FPU_PIPELINE_STAGES

namespace HLSimul
{

// One pipelined FPU per thread. Operations the FPU does not have (MIN, MAX, CLAMP, FLOOR, CEIL,
// ROUND, MOV, comparisons) are computed beside it and travel down a pipeline of the same length.
class Core
{
public:
    
    struct Input
    {
        // From dispatcher
        bool start;
        
        // From the selected OC
        uint8_t warp_idx;
        uint8_t reg_d;
        uint8_t oprt;
        uint8_t res_sel;
        bool wb, vccwb, is_output;
        uint8_t cond;
        uint32_t opa[NUM_THREADS], opb[NUM_THREADS], opc[NUM_THREADS];
        
        // From FlagRegs
        bool thread_enable[NUM_THREADS];
    }
    __input = {};
    
    struct Output
    {
        bool valid;
        uint8_t warp_idx;
        uint8_t reg_d;
        
        uint32_t res[NUM_THREADS];
        bool cond_res[NUM_THREADS];
        
        // Per thread destination: register file, VCC or ROP
        bool res_wb[NUM_THREADS];
        bool res_vccwb[NUM_THREADS];
        bool res_output[NUM_THREADS];
    }
    __output = {};
    
    struct Internal
    {
        // Travels along the FPUs
        struct Stage
        {
            bool valid;
            uint8_t warp_idx;
            uint8_t reg_d;
            bool wb, vccwb, is_output;
            bool thread_enable[NUM_THREADS];
            
            bool res_from_fpu;
            uint32_t bypass_res[NUM_THREADS];
            bool cond_res[NUM_THREADS];
        }
        stages[CORE_PIPELINE_CYCLES];
    }
    __internal = {};
    
    PipelinedFPU fpus[NUM_THREADS];
    
    void Reset()
    {
        __internal = {};
        for (PipelinedFPU& fpu : fpus)
            fpu.Reset();
    }
    
    void Comb()
    {
        const Internal::Stage& last = __internal.stages[CORE_PIPELINE_CYCLES - 1];
        
        __output.valid = last.valid;
        __output.warp_idx = last.warp_idx;
        __output.reg_d = last.reg_d;
        
        for (int i = 0; i < NUM_THREADS; ++i)
        {
            fpus[i].Comb();
            float fpu_res = fpus[i].__output.res;
            
            __output.res[i] = last.res_from_fpu ? std::bit_cast<uint32_t>(fpu_res) : last.bypass_res[i];
            __output.cond_res[i] = last.cond_res[i];
            
            bool enable = last.valid && last.thread_enable[i];
            __output.res_wb[i] = enable && last.wb;
            __output.res_vccwb[i] = enable && last.vccwb;
            __output.res_output[i] = enable && last.is_output;
        }
    }
    
    void Simulate()
    {
        for (int s = CORE_PIPELINE_CYCLES - 1; s > 0; --s)
            __internal.stages[s] = __internal.stages[s - 1];
        
        FPU::FPU_OP fpu_op = FPU::FPU_OP::ADD;
        bool is_fpu_op = SelectFpuOp(__input.oprt, fpu_op);
        
        Internal::Stage& first = __internal.stages[0];
        first.valid = __input.start;
        first.warp_idx = __input.warp_idx;
        first.reg_d = __input.reg_d;
        first.wb = __input.wb;
        first.vccwb = __input.vccwb;
        first.is_output = __input.is_output;
        first.res_from_fpu = __input.res_sel == ISA::RES_SEL_FPU && is_fpu_op;
        std::memcpy(first.thread_enable, __input.thread_enable, sizeof(first.thread_enable));
        
        for (int i = 0; i < NUM_THREADS; ++i)
        {
            float opa = std::bit_cast<float>(__input.opa[i]);
            float opb = std::bit_cast<float>(__input.opb[i]);
            float opc = std::bit_cast<float>(__input.opc[i]);
            
            first.bypass_res[i] = __input.res_sel == ISA::RES_SEL_OPA ? __input.opa[i]
                                : __input.res_sel == ISA::RES_SEL_FPU ? std::bit_cast<uint32_t>(ExecBypass(opa, opb, opc, __input.oprt))
                                :                                       0;
            
            first.cond_res[i] = Compare(opa, opb, __input.cond);
            
            fpus[i].__input.valid = __input.start && is_fpu_op;
            fpus[i].__input.op = fpu_op;
            fpus[i].__input.convert = fpu_op == FPU::FPU_OP::CVTFI ? FPU::FPU_CONVERT::TRUNC : FPU::FPU_CONVERT::CURRENT;
            fpus[i].__input.rounding_mode = FPU::FPU_ROUNDING::ROUND_NEAREST_EVEN;
            fpus[i].__input.a = opa;
            fpus[i].__input.b = opb;
            fpus[i].__input.c = opc;
            fpus[i].Simulate(true); // Core::Simulate() is the rising clock edge
        }
    }
    
private:
    
    // Returns false if the FPU does not have this operation
    static bool SelectFpuOp(uint8_t oprt, FPU::FPU_OP& op)
    {
        switch (oprt)
        {
            case ISA::OPRT_ABS:   op = FPU::FPU_OP::ABS;   return true;
            case ISA::OPRT_NEG:   op = FPU::FPU_OP::NEG;   return true;
            case ISA::OPRT_ADD:   op = FPU::FPU_OP::ADD;   return true;
            case ISA::OPRT_SUB:   op = FPU::FPU_OP::SUB;   return true;
            case ISA::OPRT_MUL:   op = FPU::FPU_OP::MUL;   return true;
            case ISA::OPRT_FMA:   op = FPU::FPU_OP::FMA;   return true;
            case ISA::OPRT_CVTFI: op = FPU::FPU_OP::CVTFI; return true;
            case ISA::OPRT_CVTIF: op = FPU::FPU_OP::CVTIF; return true;
            default:              return false;
        };
    }
    
    static float ExecBypass(float opa, float opb, float opc, uint8_t oprt)
    {
        switch (oprt)
        {
            case ISA::OPRT_FLOOR: return std::floor(opa);
            case ISA::OPRT_CEIL:  return std::ceil(opa);
            case ISA::OPRT_ROUND: return std::round(opa);
            case ISA::OPRT_MIN:   return std::fminf(opa, opb);
            case ISA::OPRT_MAX:   return std::fmaxf(opa, opb);
            case ISA::OPRT_CLAMP: return std::fmaxf(opb, std::fminf(opa, opc));
            default:              return 0.0f;
        };
    }
    
    // IEEE 754: a comparison with a NaN is false, except NEQ.
    // Hardware: an integer comparator and the NaN and zero checks, the FPU is not needed.
    static bool Compare(float opa, float opb, uint8_t cond)
    {
        switch (cond)
        {
            case ISA::COND_LT:  return opa < opb;
            case ISA::COND_LTE: return opa <= opb;
            case ISA::COND_EQ:  return opa == opb;
            case ISA::COND_GTE: return opa >= opb;
            case ISA::COND_GT:  return opa > opb;
            case ISA::COND_NEQ: return opa != opb;
            default:            return false;
        };
    }
};

}


#endif // !CORE_HPP
