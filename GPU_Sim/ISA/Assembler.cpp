
#include "Assembler.hpp"

#include <sstream>
#include <cassert>

#include "isa.hpp"

std::unordered_map<std::string, uint32_t> label_map;

static std::vector<std::string_view> SplitByDelimiter(const std::string_view& input, char delimiter)
{
    std::vector<std::string_view> parts;
    size_t start = 0;
    size_t len = input.size();

    while (start < len) {
        size_t end = input.find(delimiter, start);
        if (end == std::string::npos) end = len;

        size_t part_end = end;
        if (part_end > start && input[part_end - 1] == '\r') --part_end;

        parts.emplace_back(&input[start], part_end - start);
        start = end + 1;
    }

    return parts;
}

static uint32_t ProcessRawValue(const std::string_view& part, bool convert_to_fp16 = true)
{
    bool is_float = part.back() == 'f' || part.find('.') != std::string_view::npos;
    
    if (!is_float)
    {
        uint32_t value = std::stoi(std::string(part), nullptr, 0); // Auto-detect base
        return value;
        
    }
    else
    {
        float val = std::stof(std::string(part));
        if (convert_to_fp16)
        {
            __fp16 val16 = (__fp16)val;
            uint16_t val16_imm16 =  *reinterpret_cast<uint16_t*>(&val16);
            return (uint32_t)val16_imm16;
        }
        else
        {
            return *reinterpret_cast<uint32_t*>(&val);;
        }
    }
}

static uint32_t ProcessOperand(const std::string_view& part)
{
    if (part.size() == 0)
        return 0;
    if (part.front() == ';')
        return 0;
    uint8_t addressing = 0;
    if (part[0] == '$') // Register
        addressing = 1;
    
    bool uniform_addressing = false;
    if (part[0] == 'U') // Uniform
        uniform_addressing = true;
    
    bool constant_addressing = false;
    if (part[0] == 'C') // Constant
        constant_addressing = true;
    
    // Is the part found in label map ?
    bool simm_is_label = false;
    if (label_map.find(std::string(part)) != label_map.end())
    {
        simm_is_label = true;
    }
    
    std::string_view stripped_part = part;
    if (part.front() == '$' || part.front() == 'U' || part.front() == 'C') {
        stripped_part = part.substr(1);
    }
    
    if (simm_is_label)
    {
        uint32_t value = label_map.at(std::string(part));
        return value;
    }
    else
    {
        uint32_t value = ProcessRawValue(stripped_part);
        assert(constant_addressing == 0 || (constant_addressing != uniform_addressing)); // Not both at the same time
        if (uniform_addressing)
            value |= 0x00000040;
        else if (constant_addressing)
            value |= 0x00000080;
        return value;
    }
}

static bool ProcessLine(const std::string_view& line, uint32_t& built_instruction)
{
    if (line.size() == 0)
        return false;
    
    if (line[0] == ';') // Comment
        return false;
    
    std::vector<std::string_view> parts = SplitByDelimiter(line, ' ');
    if (parts.size() == 0) // Empty line
        return false;
    
    // Predicated instruction ?
    bool predicated = true;
    uint32_t cond_desc = 0;
    if (parts[0].front() == '-' || parts[0].front() == '+')
    {
        if (parts[0].front() == '-')
            cond_desc |= (uint32_t)0b10;
        if (parts[0].front() == '+')
            cond_desc |= (uint32_t)0b11;
        parts[0] = parts[0].substr(1);
    }
    
    // At this point, the instruction can either have 1, 2, 3 or 4 parts
    // depending on whether instruction is VOP1 - VOP3, etc
    //
    // Instruction modes
    //        | DEST  | OPA   | OPB   | OPC   |
    // NONE   |  ---  |  ---  |  ---  |  ---  |
    // VOP1   | reg_d | reg_a |  ---  |  ---  |
    // VOP2   | reg_d | reg_a | reg_b |  ---  |
    // VOP3   | reg_d | reg_a | reg_b | reg_d |
    // VOP1K  | reg_d | IMM32 |  ---  |  ---  |
    // VOP2K  | reg_d | reg_d | IMM32 |  ---  |
    // VOPC2  |  ---  | reg_a | reg_b |  ---  |
    // VOPCK  |  ---  | reg_d | IMM32 |  ---  |
    // VOPWR  | reg_d | reg_a |  ---  |  ---  |
    // VOPWRK | reg_d | IMM32 |  ---  |  ---  |
    //
    // Instruction formats
    // VOP1   | OPCODE D A
    // VOP2   | OPCODE D A B
    // VOP3   | OPCODE D A B
    // VOP1K  | OPCODE D IMM16
    // VOP2K  | OPCODE D IMM16
    // VOPC2  | OPCODE A B
    // VOPCK  | OPCODE D IMM16
    // VOPWR  | OPCODE D A
    // VOPWRK | OPCODE D IMM16
    
    std::string_view& instruction = parts[0];
    // Opcode exists ?
    auto it = ISA::opcode_map.find(instruction);
    if (it == ISA::opcode_map.end()) // Invalid instruction opcode
        assert(false);
    
    auto& opcode_desc = ISA::opcode_map.at(instruction);
    uint64_t opcode = opcode_desc.first;
    ISA::INST_TYPE inst_type = opcode_desc.second;
    
    //uint64_t argd = 0;
//    uint64_t arga = 0;
//    uint64_t argb = 0;
//    uint64_t argc = 0;
//    uint64_t simm = 0;
//    if (parts.size() >= 2) // Atleast 1 operands
//    {
//        argd = ProcessOperand(parts[1]);
//        arga = argd;
//    }
//    if (parts.size() >= 3) // Atleast 2 operands
//    {
//        arga = ProcessOperand(parts[2]);
//        simm = ProcessOperand(parts[2]);
//    }
//    if (parts.size() >= 4) // Atleast 3 operands
//    {
//        argb = ProcessOperand(parts[3]);
//        argc = ProcessOperand(parts[3]);
//    }
//    if (parts.size() >= 5) // Atleast 4 operands
//    {
//        argc = ProcessOperand(parts[4]);
//    }
    uint32_t arg1 = 0;
    uint32_t arg2 = 0;
    uint32_t arg3 = 0;
    uint32_t simm = 0;
    if (parts.size() >= 2) // Atleast 1 operands
    {
        arg1 = ProcessOperand(parts[1]);
    }
    if (parts.size() >= 3) // Atleast 2 operands
    {
        arg2 = ProcessOperand(parts[2]);
        simm = ProcessOperand(parts[2]);
    }
    if (parts.size() >= 4) // Atleast 3 operands
    {
        arg3 = ProcessOperand(parts[3]);
    }
    
    
    // Force loading simm if instruction is a branch
//    if (inst_type == ISA::INST_TYPE::VOPBK)
//    {
//        simm = ProcessOperand(parts[1]);
//    }
    
    // Force loading 3rd argument as REGC if instruction is K type
//    if (inst_type == ISA::INST_TYPE::SOPK ||
//        inst_type == ISA::INST_TYPE::SOPCK ||
//        inst_type == ISA::INST_TYPE::VOPK)
//    {
//        // ex: V_DIVK_F16 $10 1.0f $10
//        argc = ProcessOperand(parts[3]);
//    }
    
    built_instruction = 0;
    built_instruction |= opcode << ISA::OPCODE_LOC;
    built_instruction |= cond_desc << ISA::COND_DEC_LOC;
    
    // Instruction formats
    // VOP1K  | OPCODE D IMM16
    // VOP2K  | OPCODE D IMM16
    // VOPC2  | OPCODE A B
    // VOPCK  | OPCODE D IMM16
    // VOPWRK | OPCODE D IMM16
    
    if (inst_type == ISA::INST_TYPE::NONE)
    {
        
    }
    else if (inst_type == ISA::INST_TYPE::VOP1 ||
             inst_type == ISA::INST_TYPE::VOPWR) // D, A
    {
        built_instruction |= (arg1 & 0xFF) << ISA::DEST_LOC;
        built_instruction |= (arg2 & 0xFF) << ISA::SRCA_LOC;
        assert(parts.size() >= 3);
    }
    else if (inst_type == ISA::INST_TYPE::VOP2 ||
             inst_type == ISA::INST_TYPE::VOP3) // D, A, B
    {
        built_instruction |= (arg1 & 0xFF) << ISA::DEST_LOC;
        built_instruction |= (arg2 & 0xFF) << ISA::SRCA_LOC;
        built_instruction |= (arg3 & 0xFF) << ISA::SRCB_LOC;
        assert(parts.size() >= 4);
    }
    else if (inst_type == ISA::INST_TYPE::VOP2K ||
             inst_type == ISA::INST_TYPE::VOP1K ||
             inst_type == ISA::INST_TYPE::VOPCK ||
             inst_type == ISA::INST_TYPE::VOPWRK) // D, IMM16
    {
        built_instruction |= (arg1 & 0xFF) << ISA::DEST_LOC;
        built_instruction |= (simm & 0xFFFF) << ISA::SIMM_LOC;
        assert(parts.size() >= 3);
    }
    else if (inst_type == ISA::INST_TYPE::VOPC2) // A, B
    {
        built_instruction |= 0 << ISA::DEST_LOC;
        built_instruction |= (arg1 & 0xFF) << ISA::SRCA_LOC;
        built_instruction |= (arg2 & 0xFF) << ISA::SRCB_LOC;
        assert(parts.size() >= 3);
    }
//    else if (inst_type == ISA::INST_TYPE::VOPBK) // SIMM16
//    {
//        //built_instruction |= (simm & 0xFFFF) << (0+32);
//        assert(parts.size() >= 2);
//    }
    else
    {
        assert(false);
    }
    
    return true;
    
}

static void FindLabels(const std::string& program)
{
    uint32_t instruction_line = 0;
    std::vector<std::string_view> lines = SplitByDelimiter(program, '\n');
    
    bool constant_block = false;
    for (const std::string_view& line : lines)
    {
        if (line.size() == 0 || line.front() == '\t')
            continue;
        if (line.size() == 0)
            continue;
        if (line[0] == ';') // Comment
            continue;
        if (line.front() == '.') // Special meaning
        {
            if (line.size() >= 10 && line.substr(0,10) == ".constants")
            {
                constant_block = true;
                continue;
            }
            else if (line.size() >= 13 && line.substr(0,13) == ".endconstants")
            {
                constant_block = false;
                continue;
            }
            else
            {
                assert(false); // Unknown special block
            }
        }
        if (constant_block)
            continue;
        
        std::vector<std::string_view> parts = SplitByDelimiter(line, ' ');
        if (parts.size() == 0) // Empty line
            continue;
        
        size_t colon = line.find(':');
        if (colon == std::string_view::npos)
        {
            // Valid instruction to be decoded AND also not a label
            ++instruction_line;
        }
        else
        {
            // Line is valid, but a label -> decode the label
            std::string_view prefix = line.substr(0, colon);
            label_map.insert(std::make_pair(std::string(prefix), instruction_line));
        }
        
    }
}

std::pair<std::vector<uint32_t>, std::array<uint32_t, 32>> Assemble(const std::string& program)
{
    // Split program into lines
    std::vector<std::string_view> lines = SplitByDelimiter(program, '\n');
    
    // 1. First pass -> identify all labels for jumps/branches
    FindLabels(program);
    
    // 2. Create instructions for every valid line
    std::vector<uint32_t> instructions;
    std::array<uint32_t, 32> constants;
    bool constant_block = false;
    for (const std::string_view& line : lines)
    {
        // Strip white spaces
        // TODO
        
        if (line.size() == 0 || line.front() == '\t')
            continue;
        size_t colon = line.find(':');
        if (colon != std::string_view::npos)
            continue;
        
        if (line.front() == '.') // Special meaning
        {
            if (line.size() >= 10 && line.substr(0,10) == ".constants")
            {
                constant_block = true;
                continue;
            }
            else if (line.size() >= 13 && line.substr(0,13) == ".endconstants")
            {
                constant_block = false;
                continue;
            }
            else
            {
                assert(false); // Unknown special block
            }
        }
        
        uint32_t built_instruction = 0;
        
        if (!constant_block)
        {
            if (ProcessLine(line, built_instruction))
            {
                instructions.push_back(built_instruction);
            }
        }
        else
        {
            if (line.size() == 0)
                continue;
            if (line[0] == ';') // Comment
                continue;
            
            std::vector<std::string_view> parts = SplitByDelimiter(line, ' ');
            //if (parts.size() != 3)
            //    assert(false); // Invalid constant definition
            assert(parts.size() >= 3);
            std::string_view c_reg = parts[0];
            std::string_view c_val = parts[2];
            
            assert(c_reg.length() >= 2 && c_reg.length() <= 3);
            assert(c_reg.front() == 'C');
            
            // Strip the front 'C'
            std::string_view c_reg_stripped = c_reg.substr(1, std::string::npos);
            uint32_t reg = ProcessRawValue(c_reg_stripped, false);
            assert(reg >= 0 && reg <= 31);
            uint32_t val = ProcessRawValue(c_val, false);
            
            constants[reg] = val;
        }
    }
    
    return std::make_pair(instructions, constants);
    
}

