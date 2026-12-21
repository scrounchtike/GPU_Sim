
#ifndef PARAMS_HPP
#define PARAMS_HPP

// Every module follows the same clocking convention:
//   __input    : wires driven by the top level
//   __output   : wires driven by Comb(), from __internal (and __input when combinational)
//   __internal : registers, only written by Simulate() (the rising clock edge)
// Modules without registers have no __internal.

#define NUM_THREADS 16 // Per warp
#define NUM_WARPS 32 // All that the register file can store, see Regfile.hpp
#define NUM_REGS_PER_THREAD 32
#define CONSTANT_BUFFER_SIZE 32 // Shared by every warp, see constant_buffer.hpp

// Operand collectors: the first ones feed the core, the last one feeds the SFU
#define NUM_CORE_OCS 4
#define NUM_SFU_OCS 1
#define NUM_OCS (NUM_CORE_OCS + NUM_SFU_OCS)
#define SFU_OC NUM_CORE_OCS
#define NUM_OPERANDS_PER_OC 3 // A, B, C

#endif // !PARAMS_HPP
