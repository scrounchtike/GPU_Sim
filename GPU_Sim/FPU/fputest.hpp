
#ifndef FPUTEST_HPP
#define FPUTEST_HPP

// Each test prints one [PASS]/[FAIL] line (plus the first few failing cases)
// and returns true if it passed.

// Runs every FPU test below and prints a summary
bool FPUTest();

bool FPUTestAdd();
bool FPUTestSub();
bool FPUTestMul();
bool FPUTestFMA();
bool FPUTestRounding();  // FMA in each of the 5 rounding modes
bool FPUTestNeg();
bool FPUTestAbs();
bool FPUTestCVTFI();     // Float to int32 in each conversion mode
bool FPUTestCVTIF();     // Int32 to float in each conversion mode

#endif // !FPUTEST_HPP
