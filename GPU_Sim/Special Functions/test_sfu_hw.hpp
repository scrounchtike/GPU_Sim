#ifndef TEST_SFU_HW
#define TEST_SFU_HW

#include "sfu_hw.hpp"

namespace SFU_HW
{

// Each test prints one [PASS]/[FAIL] line (plus the first few failing cases)
// and returns true if it passed. The LUTs must be loaded first (SFU::ComputeCoefficients
// then SFU_HW::LoadLUTs).

// Runs every SFU test below and prints a summary
bool TestSFUHW();

bool TestSFUHW_Recp();
bool TestSFUHW_Sqrt();
bool TestSFUHW_RecSqrt();
bool TestSFUHW_Exp2();
bool TestSFUHW_Log2();
bool TestSFUHW_Cos();
bool TestSFUHW_Sin();

}

#endif // !TEST_SFU_HW
