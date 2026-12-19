
#ifndef FPU_HPP
#define FPU_HPP

class FPU
{
public:

    enum class FPU_OP
    {
        ADD, SUB, MUL, FMA, NEG, ABS,
        CVTFI,  // Float to int32: a is a float, the result holds the int32's bits
        CVTIF,  // Int32 to float: a holds the int32's bits, the result is a float
    };
    enum class FPU_ROUNDING
    {
        ROUND_NEAREST_EVEN, ROUND_NEAREST_AWAY, ROUND_TOWARD_ZERO,
        ROUND_UP,    // Toward +Inf
        ROUND_DOWN,  // Toward -Inf
    };
    // Rounding of the conversion instructions (CVTFI, CVTIF), chosen per instruction
    enum class FPU_CONVERT
    {
        CURRENT,  // Use the rounding_mode register
        RINT,     // Nearest, ties to even
        ROUND,    // Nearest, ties away from zero
        TRUNC,    // Toward zero
        FLOOR,    // Toward -Inf
        CEIL,     // Toward +Inf
    };

    // Rounding mode register, read by the FMA unit on every operation
    FPU_ROUNDING rounding_mode = FPU_ROUNDING::ROUND_NEAREST_EVEN;

    // Registers are untyped: integer operands and results are passed as the raw 32 bits of a float.
    // convert is only used by CVTFI and CVTIF.
    float Execute(float a, float b, FPU_OP operation, float c = 0.0f, FPU_CONVERT convert = FPU_CONVERT::CURRENT);

private:
    // FMA unit: a * b + c with a single rounding (used by ADD, SUB, MUL and FMA)
    float FusedMultiplyAdd(float a, float b, float c) const;
};


#endif // !FPU_HPP
