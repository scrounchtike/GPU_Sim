#include "pipelined_fpu.hpp"

#include <bit>

using namespace FPUStages;

void PipelinedFPU::Reset()
{
    __internal = {};
}

void PipelinedFPU::Comb()
{
    __output.valid = __internal.round_latch.valid;
    __output.res = __internal.round_latch.res;
}

void PipelinedFPU::Simulate(bool clock_rising_edge)
{
    if (!clock_rising_edge)
        return;
    
    // Each stage reads the latch before it and writes the one after it. They run from last to
    // first, so that every stage sees the values from before the clock edge.
    Internal::DecodeLatch& decode_latch = __internal.decode_latch;
    Internal::MultiplyLatch& multiply_latch = __internal.multiply_latch;
    Internal::AlignLatch& align_latch = __internal.align_latch;
    Internal::AddLatch& add_latch = __internal.add_latch;
    Internal::RoundLatch& round_latch = __internal.round_latch;
    
    // ---- Stage 5: round and pack, then output mux ----
    uint32_t rounded = RoundAndPack(add_latch.sum.sign, add_latch.sum.mag, add_latch.sum.exp, add_latch.rounding_mode);
    uint32_t res = !add_latch.uses_fma           ? add_latch.non_fma_res
                 : add_latch.special.is_special  ? add_latch.special.bits
                 :                                 rounded;
    round_latch.valid = add_latch.valid;
    round_latch.res = std::bit_cast<float>(res);
    
    // ---- Stage 4: add ----
    add_latch.valid = align_latch.valid;
    add_latch.uses_fma = align_latch.uses_fma;
    add_latch.rounding_mode = align_latch.rounding_mode;
    add_latch.sum = AddTerms(align_latch.terms, align_latch.rounding_mode);
    add_latch.special = align_latch.special;
    add_latch.non_fma_res = align_latch.non_fma_res;
    
    // ---- Stage 3: align ----
    align_latch.valid = multiply_latch.valid;
    align_latch.uses_fma = multiply_latch.uses_fma;
    align_latch.rounding_mode = multiply_latch.rounding_mode;
    align_latch.terms = AlignTerms(multiply_latch.product, multiply_latch.c);
    align_latch.special = multiply_latch.special;
    align_latch.non_fma_res = multiply_latch.non_fma_res;
    
    // ---- Stage 2: multiply, special values, conversions ----
    multiply_latch.valid = decode_latch.valid;
    multiply_latch.uses_fma = UsesFma(decode_latch.op);
    multiply_latch.rounding_mode = decode_latch.rounding_mode;
    multiply_latch.product = Multiply(decode_latch.a, decode_latch.b);
    multiply_latch.c = decode_latch.c;
    multiply_latch.special = DetectSpecial(decode_latch.a, decode_latch.b, decode_latch.c);
    multiply_latch.non_fma_res = ExecuteNonFma(decode_latch.raw_a, decode_latch.op, decode_latch.convert_mode);
    
    // ---- Stage 1: select and decode the operands ----
    FmaInputs fma = SelectFmaInputs(__input.a, __input.b, __input.c, __input.op);
    decode_latch.valid = __input.valid;
    decode_latch.op = __input.op;
    decode_latch.rounding_mode = __input.rounding_mode;
    decode_latch.convert_mode = SelectConvertMode(__input.convert, __input.rounding_mode);
    decode_latch.raw_a = __input.a;
    decode_latch.a = Unpack(fma.a);
    decode_latch.b = Unpack(fma.b);
    decode_latch.c = Unpack(fma.c);
}
