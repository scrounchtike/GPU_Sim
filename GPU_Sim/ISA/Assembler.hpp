#ifndef Assembler_hpp
#define Assembler_hpp

#include <stdio.h>

#include <string>
#include <iostream>
#include <vector>
#include <array>
#include <unordered_map>

#include "isa.hpp"

// Labels of the last program assembled
extern std::unordered_map<std::string, uint32_t> label_map;

// Syntax, one instruction per line. Spaces, tabs and commas separate the operands:
//
//   .constants
//   C0 = 1.5              ; Float
//   C1 = 12               ; Integer
//   C2 = 0x3F800000       ; Raw bits
//   .endconstants
//
//   V_FMA_F32 $4 $1 C0 $2 ; D A B C. Only A and B can be constants
//   V_ADDK_F16 $4 1.0     ; 16-bit float immediate: 1.0, 1 and 0x3C00 (raw bits) are the same
//   +V_MOV_B32 $4 $5      ; Executes if COND=1 (- if COND=0)
//
// Prints an error and aborts if the program is not valid.
//
// Pair -> <Instructions, Constants>. Constants that are not defined are 0.
std::pair<std::vector<uint32_t>, std::array<uint32_t, ISA::NUM_CONSTANTS>> Assemble(const std::string& program);

#endif /* Assembler_hpp */
