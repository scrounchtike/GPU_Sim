
#ifndef ROP_HPP
#define ROP_HPP

#include <bit>
#include <cassert>
#include <cstdint>
#include <cstring>

#include "params.hpp"
#include "warp_data.hpp"

// V_OUTPUT targets 0 to 3 are the color's R, G, B and A
#define ROP_NUM_TARGETS 4

namespace HLSimul
{

// Collects the V_OUTPUT results of each warp, and emits its fragments when the warp finishes.
// A thread that never executed a V_OUTPUT emits nothing (discarded fragment).
// There is no depth test or blending yet.
class ROP
{
public:
    
    struct Input
    {
        // Warp launch
        bool launch_valid;
        uint8_t launch_warp_idx;
        Vec2i fragpos[NUM_THREADS];
        float fragz[NUM_THREADS];
        
        // From Core
        bool output_enable[NUM_THREADS];
        uint8_t output_warp_idx;
        uint8_t output_target;
        uint32_t output_data[NUM_THREADS];
        
        // From scheduler
        bool finish_valid;
        uint8_t finish_warp_idx;
    }
    __input = {};
    
    struct Output
    {
        // To the framebuffer
        bool frag_valid[NUM_THREADS];
        Fragment frag[NUM_THREADS];
    }
    __output = {};
    
    struct Internal
    {
        Vec2i fragpos[NUM_WARPS][NUM_THREADS];
        float fragz[NUM_WARPS][NUM_THREADS];
        float color[NUM_WARPS][ROP_NUM_TARGETS][NUM_THREADS];
        bool written[NUM_WARPS][NUM_THREADS];
    }
    __internal = {};
    
    void Reset()
    {
        __internal = {};
    }
    
    void Comb()
    {
        uint8_t warp_idx = __input.finish_warp_idx;
        for (int i = 0; i < NUM_THREADS; ++i)
        {
            __output.frag_valid[i] = __input.finish_valid && __internal.written[warp_idx][i];
            __output.frag[i].pos = __internal.fragpos[warp_idx][i];
            __output.frag[i].z = __internal.fragz[warp_idx][i];
            __output.frag[i].color = Vec4(__internal.color[warp_idx][0][i], __internal.color[warp_idx][1][i],
                                          __internal.color[warp_idx][2][i], __internal.color[warp_idx][3][i]);
        }
    }
    
    void Simulate()
    {
        for (int i = 0; i < NUM_THREADS; ++i)
        {
            if (__input.output_enable[i])
            {
                assert(__input.output_target < ROP_NUM_TARGETS);
                __internal.color[__input.output_warp_idx][__input.output_target][i] = std::bit_cast<float>(__input.output_data[i]);
                __internal.written[__input.output_warp_idx][i] = true;
            }
        }
        
        if (__input.launch_valid)
        {
            uint8_t warp_idx = __input.launch_warp_idx;
            for (int i = 0; i < NUM_THREADS; ++i)
            {
                __internal.fragpos[warp_idx][i] = __input.fragpos[i];
                __internal.fragz[warp_idx][i] = __input.fragz[i];
            }
            std::memset(__internal.color[warp_idx], 0, sizeof(__internal.color[warp_idx]));
            std::memset(__internal.written[warp_idx], 0, sizeof(__internal.written[warp_idx]));
        }
    }
};

}


#endif // ROP_HPP
