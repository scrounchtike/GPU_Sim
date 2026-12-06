
#ifndef FPU_HPP
#define FPU_HPP

class FPU
{
public:
    
    enum class FPU_OP
    {
        ADD, SUB, MUL, FMA
    };
    enum class FPU_ROUNDING
    {
        ROUND_NEAREST_EVEN, ROUND_NEAREST_AWAY, ROUND_TOWARD_ZERO
    };
    
    float Execute(float a, float b, FPU_OP operation, float c = 0.0f);

};

void FPUTest();


#endif // !FPU_HPP
