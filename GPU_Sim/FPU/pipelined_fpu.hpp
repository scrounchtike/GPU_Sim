
#ifndef PIPELINED_FPU_HPP
#define PIPELINED_FPU_HPP

#include "fpu.hpp"
#include "fpu_stages.hpp"

#include <cstdint>

// One latch after each stage: decode, multiply, align, add, round.
// Sized for a ~200 MHz clock on the KV260 (Zynq UltraScale+, -2 speed grade). This is an
// estimate, not a synthesis result. To go faster, first split the multiply (DSP48E2 M and P
// registers) and the round stage (normalize, then round), which gives 7 stages.
#define FPU_PIPELINE_STAGES 5

// Pipelined version of FPU: same results, FPU_PIPELINE_STAGES cycles later.
// Accepts an operation every cycle and never stalls.
class PipelinedFPU
{
public:
    
    struct Input
    {
        bool valid;
        FPU::FPU_OP op;
        FPU::FPU_CONVERT convert;         // Only used by CVTFI and CVTIF
        FPU::FPU_ROUNDING rounding_mode;  // Travels with the operation
        float a, b, c;
    }
    __input = {};
    
    struct Output
    {
        bool valid;
        float res;
    }
    __output = {};
    
    struct Internal
    {
        // Operands selected and unpacked
        struct DecodeLatch
        {
            bool valid;
            FPU::FPU_OP op;
            FPU::FPU_ROUNDING rounding_mode;
            FPU::FPU_ROUNDING convert_mode;
            float raw_a; // For the operations that do not use the FMA
            FPUStages::Unpacked a, b, c;
        }
        decode_latch;
        
        // Exact product. The special values and the non FMA results are also ready here,
        // they travel to the output mux of the round stage.
        struct MultiplyLatch
        {
            bool valid;
            bool uses_fma;
            FPU::FPU_ROUNDING rounding_mode;
            FPUStages::Product product;
            FPUStages::Unpacked c;
            FPUStages::SpecialResult special;
            uint32_t non_fma_res;
        }
        multiply_latch;
        
        // Product and addend in the same window
        struct AlignLatch
        {
            bool valid;
            bool uses_fma;
            FPU::FPU_ROUNDING rounding_mode;
            FPUStages::AlignedTerms terms;
            FPUStages::SpecialResult special;
            uint32_t non_fma_res;
        }
        align_latch;
        
        // Unrounded sum
        struct AddLatch
        {
            bool valid;
            bool uses_fma;
            FPU::FPU_ROUNDING rounding_mode;
            FPUStages::Sum sum;
            FPUStages::SpecialResult special;
            uint32_t non_fma_res;
        }
        add_latch;
        
        // Final result
        struct RoundLatch
        {
            bool valid;
            float res;
        }
        round_latch;
    }
    __internal = {};
    
    void Reset();
    
    // Drives __output from round_latch
    void Comb();
    
    // clock_rising_edge: true on the rising edge of the clock. The latches hold their value otherwise.
    void Simulate(bool clock_rising_edge);
};


#endif // !PIPELINED_FPU_HPP
