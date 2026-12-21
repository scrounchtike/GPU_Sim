
#ifndef CORE_TEST_HPP
#define CORE_TEST_HPP

namespace Testbench
{

// Each test prints [PASS]/[FAIL] lines and returns true if it passed

// PipelinedFPU against FPU::Execute, one operation per cycle with bubbles
bool TestPipelinedFPU();

// The SFU module alone: results, latency, throughput and halts.
// Needs SFU_HW's tables (SFU_HW::LoadLUTs()).
bool TestPipelinedSFU();

// Whole core: directed and random programs against a reference interpreter.
// Needs SFU_HW's tables (SFU_HW::LoadLUTs()).
bool TestCore();

}

#endif // !CORE_TEST_HPP
