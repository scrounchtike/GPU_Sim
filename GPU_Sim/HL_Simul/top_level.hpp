
#ifndef HL_SIMUL_TOP_LEVEL_HPP
#define HL_SIMUL_TOP_LEVEL_HPP

#include <array>
#include <cstdint>
#include <vector>

#include "params.hpp"
#include "warp_data.hpp"

namespace HLSimul
{

// Resets every module, and clears the program, the constants, the warp queue and the fragments
void Reset();

// Program run by every warp. Only load while IsIdle().
void LoadProgram(const std::vector<uint32_t>& instructions);

// Constants C0 to C31, as given by Assemble(). Shared by every warp. Only load while IsIdle().
void LoadConstants(const std::array<uint32_t, CONSTANT_BUFFER_SIZE>& constants);

// Queues a warp, launched as soon as a warp slot is free
void PushWarp(const Warp& warp);

// Runs one clock cycle
void Simulate();

// No warp queued or running
bool IsIdle();

// Fragments emitted by the ROP since the last Reset()
const std::vector<Fragment>& GetFragments();

}

#endif // !HL_SIMUL_TOP_LEVEL_HPP
