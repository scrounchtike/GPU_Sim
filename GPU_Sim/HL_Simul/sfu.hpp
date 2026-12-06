
#ifndef SFU_HPP
#define SFU_HPP

#include <cstdint>

class SFU
{
public:
    
    struct Input
    {
        bool start;
        uint8_t oprt;
        //bool wb;
        
        // From writeback
        bool halt;
        
        // From OC
        uint32_t opa[NUM_THREADS];//, opb[16];
    }
    __input;
    
    struct Output
    {
        bool done;
        uint32_t res[NUM_THREADS];
    }
    __output;
    
    void Reset()
    {
        busy = 0;
        state = 0;
        //simul_delay = 0;
    }
    
    void Simulate()
    {
        if (!busy && __input.start)
        {
            busy = 1;
            //simul_delay = 0;
            state = 0;
            __output.done = 0;
        }
        
        auto Exec = [](float val, uint8_t oprt)->float
        {
            switch (oprt)
            {
                case ISA::SFU_OPRT_RECIP:
                    return 1.0f / val;
                case ISA::SFU_OPRT_EXP:
                    return std::exp2(val);
                case ISA::SFU_OPRT_LOG:
                    return std::log2(val);
                case ISA::SFU_OPRT_COS:
                    return std::cos(val);
                case ISA::SFU_OPRT_SIN:
                    return std::sin(val);
                case ISA::SFU_OPRT_RECSQRT:
                    return 1.0f / std::sqrt(val);
                default:
                    return 0.0f;
            };
        };
        
        if (busy)
        {
//#define SFU_PIPELINE_CYCLES 5
//            if (simul_delay < SFU_PIPELINE_CYCLES)
//            {
//                ++simul_delay;
//                return;
//            }
            
            float val = *reinterpret_cast<float*>(&__input.opa[state]);
            float res = Exec(val, __input.oprt);
            __output.res[state] = *reinterpret_cast<uint32_t*>(&res);
            
            float val2 = *reinterpret_cast<float*>(&__input.opa[state+8]);
            float res2 = Exec(val2, __input.oprt);
            __output.res[state+8] = *reinterpret_cast<uint32_t*>(&res2);
            
            ++state;
        }
        
        if (state == 8)
        {
            busy = 0;
            //simul_delay = 0;
            __output.done = 1;
        }
    }
    
private:
    
    //uint8_t simul_delay;
    
    bool busy;
    uint8_t state;
};


#endif // !SFU_HPP
