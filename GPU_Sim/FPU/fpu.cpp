#include "fpu.hpp"
#include "fpu_stages.hpp"

#include <bit>
#include <cassert>
#include <cstdint>

// FP32 software model of the FPU, written like the hardware datapath.
//
// One fused multiply-add unit does all the arithmetic, like the FMA pipe of a GPU.
// Execute() only sets the FMA's input muxes from the opcode:
//   ADD: a * 1 + b      SUB: a * 1 + (-b)      MUL: a * b + (+-0)      FMA: a * b + c
// (MUL adds a zero with the product's sign, which leaves the product unchanged in every
// rounding mode, signed zeros included).
//
// The FMA unit is a fixed set of stages that always run, each instantiated once (or once
// per operand). Predicates only select the inputs of the next stage, and an output mux
// picks between the rounded result and the special values (NaN, Inf), which are computed
// in parallel from the operand flags. The FMA rounds with the rounding_mode register.
//
// Two converter units handle CVTFI (float to int32) and CVTIF (int32 to float). Their
// rounding mode comes from the instruction, or from the rounding_mode register (CURRENT).
// Execute() runs every unit and an output mux picks the result of the requested operation.
//
// Everything here is combinational. PipelinedFPU calls the same stage functions with
// registers between them.

namespace FPUStages
{

const uint32_t SIGN_BIT = 0x80000000;
const uint32_t INF_BITS = 0x7F800000;      // +Inf
const uint32_t MAX_FINITE_BITS = 0x7F7FFFFF; // Largest finite value
const uint32_t QNAN_BITS = 0x7FC00000;     // Canonical quiet NaN

// Sign inverter: flips the sign bit (used by SUB's operand mux and by NEG)
static float FlipSign(float x)
{
    uint32_t bits = std::bit_cast<uint32_t>(x) ^ SIGN_BIT;
    return std::bit_cast<float>(bits);
}

// Operand decoder
Unpacked Unpack(float x)
{
    uint32_t bits = std::bit_cast<uint32_t>(x);
    bool sign = bits >> 31;
    uint32_t biased_exp = (bits >> 23) & 0xFF;
    uint32_t fraction = bits & 0x7FFFFF;

    Unpacked u;
    u.sign = sign;
    u.is_zero = biased_exp == 0 && fraction == 0;
    u.is_inf = biased_exp == 0xFF && fraction == 0;
    u.is_nan = biased_exp == 0xFF && fraction != 0;
    // Denormals have no implicit 1 and share the LSB exponent of the smallest normal
    u.sig = biased_exp == 0 ? fraction : (fraction | 0x800000);
    u.exp = biased_exp == 0 ? -149 : (int)biased_exp - 150;
    return u;
}

// Leading-one detector: position of the highest set bit + 1 (0 for 0)
static int BitLength(u128 x)
{
    uint64_t hi = (uint64_t)(x >> 64), lo = (uint64_t)x;
    return hi ? 128 - __builtin_clzll(hi) : lo ? 64 - __builtin_clzll(lo) : 0;
}

// Aligner: places sig * 2^exp in a 128-bit window whose bit 0 has exponent window_lsb.
// Bits shifted out on the right are ORed into bit 0 (sticky bit).
static u128 Align(uint64_t sig, int exp, int window_lsb)
{
    int shift = exp - window_lsb;
    if (sig == 0)
        return 0;
    if (shift >= 0)
        return (u128)sig << shift;
    if (shift <= -64)
        return 1;
    uint64_t lost = sig & ((1ull << -shift) - 1);
    return (sig >> -shift) | (lost != 0);
}

// Rounding decision, shared by the float rounder and the float-to-int converter: whether to
// add 1 to a truncated value, given its sign, whether it is odd, the bits dropped below it
// (rem) and half of its LSB (half)
static bool RoundIncrement(Rounding mode, bool sign, bool odd, u128 rem, u128 half)
{
    switch (mode)
    {
        case Rounding::ROUND_NEAREST_EVEN: return rem > half || (rem == half && odd);
        case Rounding::ROUND_NEAREST_AWAY: return rem >= half;
        case Rounding::ROUND_TOWARD_ZERO:  return false;
        case Rounding::ROUND_UP:           return rem != 0 && !sign;
        case Rounding::ROUND_DOWN:         return rem != 0 && sign;
    }
    return false;
}

// Rounder and packer: rounds  mag * 2^exp  (mag < 2^126) to FP32 in the given mode and
// returns the float's bits. A zero magnitude gives a zero with the given sign.
uint32_t RoundAndPack(bool sign, u128 mag, int exp, Rounding mode)
{
    // Keep 24 bits from the leading 1, but never go below 2^-149 (the denormal LSB)
    int normal_lsb = exp + BitLength(mag) - 24;
    bool denormal = normal_lsb < -149;
    int lsb = denormal ? -149 : normal_lsb;

    // Number of bits rounded away. The shifter saturates at 127: past that, the bits are all
    // below half an LSB anyway (mag < 2^126).
    int shift = lsb - exp;
    bool shift_saturated = shift > 127;
    shift = shift_saturated ? 127 : shift;

    uint64_t sig;
    if (shift <= 0)
        sig = (uint64_t)(mag << -shift);  // Exact
    else
    {
        sig = (uint64_t)(mag >> shift);
        u128 rem = mag & (((u128)1 << shift) - 1);
        u128 half = (u128)1 << (shift - 1);
        sig += RoundIncrement(mode, sign, sig & 1, rem, half);
    }
    if (sig == (1u << 24)) // Rounding carried into a 25th bit
    {
        sig >>= 1;
        lsb++;
    }

    // Below 2^23 the significand is a denormal (or zero), stored with a zero exponent field
    uint32_t sign_bit = (uint32_t)sign << 31;
    uint32_t biased_exp = sig < (1u << 23) ? 0 : lsb + 150;
    uint32_t packed = sign_bit | (biased_exp << 23) | ((uint32_t)sig & 0x7FFFFF);

    // Overflow: Inf, except when rounding toward zero or away from that Inf (largest finite value)
    bool overflow = biased_exp >= 255;
    bool overflow_to_inf = mode == Rounding::ROUND_NEAREST_EVEN || mode == Rounding::ROUND_NEAREST_AWAY
                        || (mode == Rounding::ROUND_UP && !sign) || (mode == Rounding::ROUND_DOWN && sign);
    uint32_t overflow_bits = sign_bit | (overflow_to_inf ? INF_BITS : MAX_FINITE_BITS);

    return overflow ? overflow_bits : packed;
}

// Input muxes of the FMA unit
FmaInputs SelectFmaInputs(float a, float b, float c, FPU::FPU_OP operation)
{
    uint32_t a_bits = std::bit_cast<uint32_t>(a);
    uint32_t b_bits = std::bit_cast<uint32_t>(b);

    bool uses_product = operation == FPU::FPU_OP::MUL || operation == FPU::FPU_OP::FMA;
    uint32_t product_signed_zero_bits = (a_bits ^ b_bits) & SIGN_BIT;  // Zero with the sign of a * b
    float product_signed_zero = std::bit_cast<float>(product_signed_zero_bits);

    FmaInputs inputs;
    inputs.a = a;
    inputs.b = uses_product ? b : 1.0f;
    inputs.c = operation == FPU::FPU_OP::ADD ? b
             : operation == FPU::FPU_OP::SUB ? FlipSign(b)
             : operation == FPU::FPU_OP::FMA ? c
             :                                 product_signed_zero;  // MUL (and unused for the others)
    return inputs;
}

// Multiplies the significands (exact, up to 48 bits)
Product Multiply(const Unpacked& ua, const Unpacked& ub)
{
    Product product;
    product.sign = ua.sign != ub.sign;
    product.sig = ua.sig * ub.sig;
    product.exp = ua.exp + ub.exp;
    return product;
}

// Aligns product and addend.
// The window puts the larger term's leading bit at bit 124. The smaller term keeps at
// least 76 bits below it; anything shifted further out only matters as a sticky bit.
// A zero term gets a very low exponent so it never sets the window.
AlignedTerms AlignTerms(const Product& product, const Unpacked& uc)
{
    const int zero_top = -1000;
    int product_top = product.sig != 0 ? product.exp + BitLength(product.sig) : zero_top;
    int addend_top = uc.sig != 0 ? uc.exp + BitLength(uc.sig) : zero_top;
    bool product_larger = product_top >= addend_top;

    AlignedTerms terms;
    terms.product_sign = product.sign;
    terms.addend_sign = uc.sign;
    terms.window_lsb = (product_larger ? product_top : addend_top) - 124;
    terms.product = Align(product.sig, product.exp, terms.window_lsb);
    terms.addend = Align(uc.sig, uc.exp, terms.window_lsb);
    return terms;
}

// Adds or subtracts the magnitudes
Sum AddTerms(const AlignedTerms& terms, Rounding mode)
{
    u128 x = terms.product;
    u128 y = terms.addend;
    bool subtract = terms.product_sign != terms.addend_sign;
    u128 sum = x + y;
    u128 difference = x >= y ? x - y : y - x;

    Sum result;
    result.mag = subtract ? difference : sum;
    result.exp = terms.window_lsb;
    // Sign: the product's when adding or when it is larger, the addend's when it is larger.
    // Exact cancellation (x == y while subtracting) gives +0, or -0 when rounding down.
    result.sign = !subtract ? terms.product_sign
                : x > y     ? terms.product_sign
                : x < y     ? terms.addend_sign
                :             mode == Rounding::ROUND_DOWN;
    return result;
}

// Special values, from the operand flags
SpecialResult DetectSpecial(const Unpacked& ua, const Unpacked& ub, const Unpacked& uc)
{
    bool product_sign = ua.sign != ub.sign;
    bool product_inf = ua.is_inf || ub.is_inf;
    bool invalid = ua.is_nan || ub.is_nan || uc.is_nan                       // NaN operand
                || (ua.is_inf && ub.is_zero) || (ub.is_inf && ua.is_zero)    // Inf * 0
                || (product_inf && uc.is_inf && product_sign != uc.sign);    // Inf - Inf
    bool infinite = product_inf || uc.is_inf;
    bool infinite_sign = product_inf ? product_sign : uc.sign;

    uint32_t infinite_bits = ((uint32_t)infinite_sign << 31) | INF_BITS;

    SpecialResult special;
    special.is_special = invalid || infinite;
    special.bits = invalid ? QNAN_BITS : infinite_bits;
    return special;
}

// Rounding mode of a conversion: from the instruction, or the rounding_mode register
Rounding SelectConvertMode(FPU::FPU_CONVERT convert, Rounding rounding_mode)
{
    return convert == FPU::FPU_CONVERT::RINT  ? Rounding::ROUND_NEAREST_EVEN
         : convert == FPU::FPU_CONVERT::ROUND ? Rounding::ROUND_NEAREST_AWAY
         : convert == FPU::FPU_CONVERT::TRUNC ? Rounding::ROUND_TOWARD_ZERO
         : convert == FPU::FPU_CONVERT::FLOOR ? Rounding::ROUND_DOWN
         : convert == FPU::FPU_CONVERT::CEIL  ? Rounding::ROUND_UP
         :                                      rounding_mode;  // CURRENT
}

// Float-to-int converter: rounds a to an integer in the given mode and saturates to the
// int32 range. NaN converts to 0.
static int32_t FloatToInt(float a, Rounding mode)
{
    Unpacked u = Unpack(a);

    // Integer magnitude: shift the significand so its LSB has exponent 0, rounding the bits
    // shifted out. Large values only need to stay large enough to saturate, and past 100 bits
    // the shifted-out bits are all below half anyway.
    u128 mag;
    if (u.exp >= 0)
    {
        bool shift_saturated = u.exp > 64;
        mag = (u128)u.sig << (shift_saturated ? 64 : u.exp);
    }
    else
    {
        bool shift_saturated = -u.exp > 100;
        int shift = shift_saturated ? 100 : -u.exp;
        mag = (u128)u.sig >> shift;
        u128 rem = (u128)u.sig & (((u128)1 << shift) - 1);
        u128 half = (u128)1 << (shift - 1);
        mag += RoundIncrement(mode, u.sign, mag & 1, rem, half);
    }

    // Saturation to [INT32_MIN, INT32_MAX]
    bool out_of_range = u.is_inf || (u.sign ? mag > 0x80000000u : mag > 0x7FFFFFFFu);
    uint32_t saturated = u.sign ? 0x80000000u : 0x7FFFFFFFu;

    // Two's complement of the low 32 bits (only used when in range)
    uint32_t low = (uint32_t)mag;
    uint32_t value = u.sign ? 0u - low : low;

    // ---- Output mux ----
    uint32_t result = u.is_nan     ? 0
                    : out_of_range ? saturated
                    :                value;
    return std::bit_cast<int32_t>(result);
}

// Int-to-float converter: rounds the int32 value to a float in the given mode
static float IntToFloat(int32_t i, Rounding mode)
{
    bool sign = i < 0;
    u128 mag = sign ? (u128)(-(int64_t)i) : (u128)i;
    uint32_t bits = RoundAndPack(sign, mag, 0, mode);
    return std::bit_cast<float>(bits);
}

// Units that do not use the FMA, and their output mux
uint32_t ExecuteNonFma(float a, FPU::FPU_OP operation, Rounding convert_mode)
{
    uint32_t a_bits = std::bit_cast<uint32_t>(a);

    // ---- Converters ----
    int32_t a_int = std::bit_cast<int32_t>(a);
    float cvtif_result = IntToFloat(a_int, convert_mode);
    int32_t cvtfi_int = FloatToInt(a, convert_mode);

    // NEG and ABS only change the sign bit
    float neg_result = FlipSign(a);
    uint32_t abs_bits = a_bits & ~SIGN_BIT;

    return operation == FPU::FPU_OP::NEG   ? std::bit_cast<uint32_t>(neg_result)
         : operation == FPU::FPU_OP::ABS   ? abs_bits
         : operation == FPU::FPU_OP::CVTFI ? std::bit_cast<uint32_t>(cvtfi_int)  // The int32's bits
         :                                   std::bit_cast<uint32_t>(cvtif_result);
}

bool UsesFma(FPU::FPU_OP operation)
{
    return operation == FPU::FPU_OP::ADD || operation == FPU::FPU_OP::SUB ||
           operation == FPU::FPU_OP::MUL || operation == FPU::FPU_OP::FMA;
}

}

using namespace FPUStages;

// FMA unit: a * b + c with a single rounding
float FPU::FusedMultiplyAdd(float a, float b, float c) const
{
    // ---- Stage 1: decode the three operands ----
    Unpacked ua = Unpack(a);
    Unpacked ub = Unpack(b);
    Unpacked uc = Unpack(c);

    // ---- Stage 2: multiply, and detect the special values ----
    Product product = Multiply(ua, ub);
    SpecialResult special = DetectSpecial(ua, ub, uc);

    // ---- Stage 3: align product and addend ----
    AlignedTerms terms = AlignTerms(product, uc);

    // ---- Stage 4: add or subtract the magnitudes ----
    Sum sum = AddTerms(terms, rounding_mode);

    // ---- Stage 5: round and pack, then output mux ----
    uint32_t rounded = RoundAndPack(sum.sign, sum.mag, sum.exp, rounding_mode);
    uint32_t result = special.is_special ? special.bits : rounded;
    return std::bit_cast<float>(result);
}

float FPU::Execute(float a, float b, FPU_OP operation, float c, FPU_CONVERT convert)
{
    assert(operation >= FPU_OP::ADD && operation <= FPU_OP::CVTIF && "Invalid FPU operation");

    FmaInputs fma = SelectFmaInputs(a, b, c, operation);
    float fma_result = FusedMultiplyAdd(fma.a, fma.b, fma.c);

    Rounding convert_mode = SelectConvertMode(convert, rounding_mode);
    uint32_t non_fma_bits = ExecuteNonFma(a, operation, convert_mode);

    // ---- Output mux ----
    return UsesFma(operation) ? fma_result : std::bit_cast<float>(non_fma_bits);
}
