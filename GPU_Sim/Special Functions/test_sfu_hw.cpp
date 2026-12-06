
#include "test_sfu_hw.hpp"

#include <cinttypes>
#include <cstdlib>
#include <cassert>

void SFU_HW::TestSFUHW_Recp()
{
    float denormal = 1e-40f;
    float recp_zero = 1.0f / 0.0f;
    float recp_pinf = 1.0f / INFINITY;
    float recp_ninf = 1.0f / -INFINITY;
    float recp_posdnorm = 1.0f / denormal;
    float recp_negdnorm = 1.0f / -denormal;
    assert(ExecuteSFU(0.0f, SFU_OP::RECIP) == recp_zero);
    assert(ExecuteSFU(INFINITY, SFU_OP::RECIP) == recp_pinf);
    assert(ExecuteSFU(-INFINITY, SFU_OP::RECIP) == recp_ninf);
    assert(isnan(ExecuteSFU(NAN, SFU_OP::RECIP)));
    assert(ExecuteSFU(denormal, SFU_OP::RECIP) == recp_posdnorm);
    assert(ExecuteSFU(-denormal, SFU_OP::RECIP) == recp_negdnorm);
    for (int i = 0; i < 1000000; ++i)
    {
        // Random float number between 1.0f and 2.0f
        float x = (std::rand() / (float)RAND_MAX) + 1.0f;
        
        float expected = 1.0f / x;
        
        float approx = ExecuteSFU(x, SFU_OP::RECIP);
        
        float error = std::abs(expected - approx);
        assert(error <= 0.0001f);
    }
    for (int i = 0; i < 1000000; ++i)
    {
        // Random float number between -1000.0f and 1000.0f
        float x = (std::rand() / (float)RAND_MAX) * 2000.0f - 1000.0f;
        if (x == 0.0f) continue;
        
        float expected = 1.0f / x;
        
        float approx = ExecuteSFU(x, SFU_OP::RECIP);
        
        float error = std::abs(expected - approx);
        assert(error <= 0.0001f);
    }
}

void SFU_HW::TestSFUHW_Exp2()
{
    float denormal = 1e-40f;
    float op_zero = std::exp2(0.0f);
    float op_pinf = std::exp2(INFINITY);
    float op_ninf = std::exp2(-INFINITY);
    float op_posdnorm = std::exp2(denormal);
    float op_negdnorm = std::exp2(-denormal);
    assert(ExecuteSFU(0.0f, SFU_OP::EXP2) == op_zero);
    assert(ExecuteSFU(INFINITY, SFU_OP::EXP2) == op_pinf);
    assert(ExecuteSFU(-INFINITY, SFU_OP::EXP2) == op_ninf);
    assert(isnan(ExecuteSFU(NAN, SFU_OP::EXP2)));
    assert(ExecuteSFU(denormal, SFU_OP::EXP2) == op_posdnorm);
    assert(ExecuteSFU(-denormal, SFU_OP::EXP2) == op_negdnorm);
}

void SFU_HW::TestSFUHW_Log2()
{
    float denormal = 1e-40f;
    float op_zero = std::log2(0.0f);
    float op_pinf = std::log2(INFINITY);
    assert(ExecuteSFU(0.0f, SFU_OP::LOG2) == op_zero);
    assert(ExecuteSFU(INFINITY, SFU_OP::LOG2) == op_pinf);
    assert(isnan(ExecuteSFU(-INFINITY, SFU_OP::LOG2)));
    assert(isnan(ExecuteSFU(NAN, SFU_OP::LOG2)));
    // log2(1e-40) is about -132.877, which is representable as a normal float
    // We will not support denormals at all, should return NAN
    assert(isnan(ExecuteSFU(denormal, SFU_OP::LOG2)));
    assert(isnan(ExecuteSFU(-denormal, SFU_OP::LOG2)));
    assert(isnan(ExecuteSFU(-1.0f, SFU_OP::LOG2)));
}

void SFU_HW::TestSFUHW_Cos()
{
    float denormal = 1e-40f;
    float op_zero = std::cos(0.0f);
    float op_posdnorm = std::cos(denormal);
    float op_negdnorm = std::cos(-denormal);
    assert(ExecuteSFU(0.0f, SFU_OP::COS) == op_zero);
    assert(isnan(ExecuteSFU(INFINITY, SFU_OP::COS)));
    assert(isnan(ExecuteSFU(-INFINITY, SFU_OP::COS)));
    assert(isnan(ExecuteSFU(NAN, SFU_OP::COS)));
    assert(ExecuteSFU(denormal, SFU_OP::COS) == op_posdnorm);
    assert(ExecuteSFU(-denormal, SFU_OP::COS) == op_negdnorm);
}

void SFU_HW::TestSFUHW_Sin()
{
    float denormal = 1e-40f;
    float op_zero = std::sin(0.0f);
    assert(ExecuteSFU(0.0f, SFU_OP::SIN) == op_zero);
    assert(isnan(ExecuteSFU(INFINITY, SFU_OP::SIN)));
    assert(isnan(ExecuteSFU(-INFINITY, SFU_OP::SIN)));
    assert(isnan(ExecuteSFU(NAN, SFU_OP::SIN)));
    // C library sin() supports denormals
    // We simply default to 0.0f
    assert(ExecuteSFU(denormal, SFU_OP::SIN) == 0.0f);
    assert(ExecuteSFU(-denormal, SFU_OP::SIN) == 0.0f);
}

void SFU_HW::TestSFU_Recpsqrt()
{
    float denormal = 1e-40f;
    float op_zero = 1.0f / std::sqrt(0.0f);
    float op_pinf = 1.0f / std::sqrt(INFINITY);
    assert(ExecuteSFU(0.0f, SFU_OP::RECSQRT) == op_zero);
    assert(ExecuteSFU(INFINITY, SFU_OP::RECSQRT) == op_pinf);
    assert(isnan(ExecuteSFU(-INFINITY, SFU_OP::RECSQRT)));
    assert(isnan(ExecuteSFU(NAN, SFU_OP::RECSQRT)));
    // C library computes 1/sqrt(denormal) as a normal float, but we will not support denormals at all, should return NAN
    assert(isnan(ExecuteSFU(denormal, SFU_OP::RECSQRT)));
    assert(isnan(ExecuteSFU(-denormal, SFU_OP::RECSQRT)));
    assert(isnan(ExecuteSFU(-1.0f, SFU_OP::RECSQRT)));
}


void SFU_HW::TestSFUHW()
{
    
    TestSFUHW_Recp();
    TestSFUHW_Exp2();
    TestSFUHW_Log2();
    TestSFUHW_Cos();
    TestSFUHW_Sin();
    TestSFU_Recpsqrt();
}
