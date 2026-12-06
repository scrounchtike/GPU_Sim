#ifndef Assembler_hpp
#define Assembler_hpp

#include <stdio.h>

#include <string>
#include <iostream>
#include <vector>
#include <array>
#include <unordered_map>

extern std::unordered_map<std::string, uint32_t> label_map;

// Pair -> <Instructions, Constants>
std::pair<std::vector<uint32_t>, std::array<uint32_t, 32>> Assemble(const std::string& program);

#endif /* Assembler_hpp */
