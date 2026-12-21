
#ifndef FPU_STAGES_HPP
#define FPU_STAGES_HPP

#include "fpu.hpp"

#include <cstdint>

// Combinational blocks of the FPU (implemented in fpu.cpp), and the signals between them.
// Shared by FPU, which chains them, and PipelinedFPU, which puts registers between them.
namespace FPUStages
{

typedef unsigned __int128 u128;
typedef FPU::FPU_ROUNDING Rounding;

// Decoded operand: finite value = sig * 2^exp (integer significand, exponent of its LSB)
struct Unpacked
{
    bool sign;
    uint64_t sig;
    int exp;
    bool is_zero;
    bool is_inf;
    bool is_nan;
};

struct FmaInputs
{
    float a, b, c;
};

// Exact product = (-1)^sign * sig * 2^exp
struct Product
{
    bool sign;
    uint64_t sig;
    int exp;
};

// Magnitudes of both terms in the same 128-bit window, whose bit 0 has exponent window_lsb
struct AlignedTerms
{
    bool product_sign, addend_sign;
    u128 product, addend;
    int window_lsb;
};

// Unrounded result = (-1)^sign * mag * 2^exp
struct Sum
{
    bool sign;
    u128 mag;
    int exp;
};

// NaN or Inf result that replaces the rounded one
struct SpecialResult
{
    bool is_special;
    uint32_t bits;
};

// FMA unit, in order
FmaInputs SelectFmaInputs(float a, float b, float c, FPU::FPU_OP operation);
Unpacked Unpack(float x);
Product Multiply(const Unpacked& ua, const Unpacked& ub);
SpecialResult DetectSpecial(const Unpacked& ua, const Unpacked& ub, const Unpacked& uc);
AlignedTerms AlignTerms(const Product& product, const Unpacked& uc);
Sum AddTerms(const AlignedTerms& terms, Rounding mode);
uint32_t RoundAndPack(bool sign, u128 mag, int exp, Rounding mode);

// NEG, ABS, CVTFI and CVTIF
bool UsesFma(FPU::FPU_OP operation);
Rounding SelectConvertMode(FPU::FPU_CONVERT convert, Rounding rounding_mode);
uint32_t ExecuteNonFma(float a, FPU::FPU_OP operation, Rounding convert_mode);

}


#endif // !FPU_STAGES_HPP
