
#ifndef CORE_HPP
#define CORE_HPP

#include "../ISA/isa.hpp"

#include <cstdint>
#include <memory>

#define CORE_PIPELINE_CYCLES 5

#define NUM_THREADS 16

class Core
{
public:
    
    struct Input
    {
        uint8_t opcode;
        uint8_t oprt;
        uint8_t res_sel;
        bool wb, vccwb;
        uint8_t cond;
        
        uint32_t opa[NUM_THREADS], opb[NUM_THREADS], opc[NUM_THREADS];
    }
    __input;
    
    struct Output
    {
        uint32_t res[NUM_THREADS];
        bool cond_res[NUM_THREADS];
        
        bool res_wb[NUM_THREADS];
        bool res_vccwb[NUM_THREADS];
    }
    __output;
    
    struct Internal
    {
    }
    __internal;
    
    void Simulate()
    {
        auto Exec = [&](uint32_t opai, uint32_t opbi, uint32_t opci, uint8_t oprt)->float
        {
            float opa = *reinterpret_cast<float*>(&opai);
            uint32_t opa_cvtfi = (uint32_t)opa;
            float opb = *reinterpret_cast<float*>(&opbi);
            float opc = *reinterpret_cast<float*>(&opci);
            
            switch(oprt)
            {
                case ISA::OPRT_ABS:
                    return fabs(opa);
                case ISA::OPRT_NEG:
                    return -opa;
                case ISA::OPRT_FLOOR:
                    return floor(opa);
                case ISA::OPRT_CEIL:
                    return std::ceil(opa);
                case ISA::OPRT_ROUND:
                    return std::round(opa);
                    
                case ISA::OPRT_ADD:
                    return opa + opb;
                case ISA::OPRT_SUB:
                    return opa - opb;
                case ISA::OPRT_MUL:
                    return opa * opb;
                case ISA::OPRT_MIN:
                    return std::fminf(opa, opb);
                case ISA::OPRT_MAX:
                    return std::fmaxf(opa, opb);
                    
                case ISA::OPRT_FMA:
                    return opa * opb + opc;
                case ISA::OPRT_CLAMP:
                    return std::fmaxf(opb, std::fminf(opa, opc));
                    
                case ISA::OPRT_CVTFI:
                    return *reinterpret_cast<float*>(&opa_cvtfi);
                case ISA::OPRT_CVTIF:
                    return (float)opai;
                    
                default: return 0.0f;
            };
            
            return 0.0f;
        };
        
        auto ComputeVccFlags = [](float fpu_res, uint8_t cond)->bool
        {
            bool overflow = fpu_res < 0.0f;
            bool zero = fpu_res == 0.0f;
            
            bool cond_res = false;
            
            switch (cond)
            {
                case ISA::COND_LT:
                    cond_res = !zero & overflow;
                    break;
                case ISA::COND_LTE:
                    cond_res = zero | overflow;
                    break;
                case ISA::COND_EQ:
                    cond_res = zero;
                    break;
                case ISA::COND_GTE:
                    cond_res = zero | !overflow;
                    break;
                case ISA::COND_GT:
                    cond_res = !zero & !overflow;
                    break;
                case ISA::COND_NEQ:
                    cond_res = !zero;
                    break;
                default:
                    cond_res = 0;
            };
            
            return cond_res;
        };
        
        for(int i = 0; i < NUM_THREADS; ++i)
        {
            float fpu_res = Exec(__input.opa[i], __input.opb[i], __input.opc[i], __input.oprt);
            
            bool cond_res = ComputeVccFlags(fpu_res, __input.cond);
            
            uint32_t res;
            float zerof = 0.0f;
            switch (__input.res_sel)
            {
                case ISA::RES_SEL_0:
                    res = *reinterpret_cast<uint32_t*>(&zerof);
                    break;
                case ISA::RES_SEL_OPA:
                    res = __input.opa[i];
                    break;
                case ISA::RES_SEL_FPU:
                    res = *reinterpret_cast<uint32_t*>(&fpu_res);
                    break;
                default:
                    res = *reinterpret_cast<uint32_t*>(&zerof);
                    break;
            }

            int write_idx_simul = (write_idx++) % CORE_PIPELINE_CYCLES;
            res_buffer_simul[write_idx_simul][i] = res;
            cond_res_buffer_simul[write_idx_simul][i] = cond_res;
            wb_buffer_simul[write_idx_simul][i] = __input.wb;
            vccwb_buffer_simul[write_idx_simul][i] = __input.vccwb;
        }
        
        int read_idx_simul = (read_idx++) % CORE_PIPELINE_CYCLES;
        std::memcpy(__output.res, res_buffer_simul[read_idx_simul], sizeof(__output.res));
        std::memcpy(__output.cond_res, cond_res_buffer_simul[read_idx_simul], sizeof(__output.cond_res));
        std::memcpy(__output.res_wb, wb_buffer_simul[read_idx_simul], sizeof(__output.res_wb));
        std::memcpy(__output.res_vccwb, vccwb_buffer_simul[read_idx_simul], sizeof(__output.res_vccwb));
        
    }
    
private:
    
    uint8_t write_idx = 0, read_idx = 1;
    
    uint32_t res_buffer_simul[CORE_PIPELINE_CYCLES][NUM_THREADS];
    bool cond_res_buffer_simul[CORE_PIPELINE_CYCLES][NUM_THREADS];
    
    bool wb_buffer_simul[CORE_PIPELINE_CYCLES][NUM_THREADS];
    bool vccwb_buffer_simul[CORE_PIPELINE_CYCLES][NUM_THREADS];
    
};


#endif // !CORE_HPP
