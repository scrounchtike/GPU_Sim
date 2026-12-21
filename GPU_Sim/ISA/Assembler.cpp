
#include "Assembler.hpp"

#include <bit>
#include <cerrno>
#include <cmath>
#include <cstdlib>

#include "isa.hpp"

std::unordered_map<std::string, uint32_t> label_map;

// For error messages
static int current_line_number = 0;
static std::string current_line;

[[noreturn]] static void Error(const std::string& message)
{
    std::cerr << "Assembler error, line " << current_line_number << ": " << message << std::endl;
    std::cerr << "    " << current_line << std::endl;
    std::abort();
}

static std::vector<std::string> SplitLines(const std::string& program)
{
    std::vector<std::string> lines;
    size_t start = 0;
    while (start < program.size())
    {
        size_t end = program.find('\n', start);
        if (end == std::string::npos)
            end = program.size();
        lines.push_back(program.substr(start, end - start));
        start = end + 1;
    }
    return lines;
}

// Removes the comment, and splits the rest in words. '=' is always a word of its own.
static std::vector<std::string> Tokenize(const std::string& line)
{
    std::vector<std::string> tokens;
    std::string token;
    auto EndToken = [&]()
    {
        if (!token.empty())
            tokens.push_back(token);
        token.clear();
    };
    
    for (char c : line)
    {
        if (c == ';') // Comment
            break;
        if (c == ' ' || c == '\t' || c == '\r' || c == ',')
            EndToken();
        else if (c == '=')
        {
            EndToken();
            tokens.push_back("=");
        }
        else
            token += c;
    }
    EndToken();
    return tokens;
}

static bool IsHex(const std::string& token)
{
    return token.size() > 2 && token[0] == '0' && (token[1] == 'x' || token[1] == 'X');
}

// Returns false if the token is not entirely an integer
static bool ParseInteger(const std::string& token, int64_t& value)
{
    char* end = nullptr;
    errno = 0;
    value = std::strtoll(token.c_str(), &end, IsHex(token) ? 16 : 10);
    return !token.empty() && *end == '\0' && errno == 0;
}

static float ParseFloat(const std::string& token)
{
    char* end = nullptr;
    float value = std::strtof(token.c_str(), &end);
    if (end != token.c_str() && *end == 'f') // 1.0f
        ++end;
    if (end == token.c_str() || *end != '\0')
        Error("'" + token + "' is not a number");
    return value;
}

// Number of a register ($5) or of a constant (C5)
static uint32_t ParseIndex(const std::string& token, char prefix, uint32_t count)
{
    int64_t index = 0;
    bool digits = token.size() >= 2 && token[0] == prefix && token.find_first_not_of("0123456789", 1) == std::string::npos;
    if (!digits || !ParseInteger(token.substr(1), index))
        Error("'" + token + "' is not a " + (prefix == '$' ? "register ($0, $1...)" : "constant (C0, C1...)"));
    if (index >= count)
        Error("'" + token + "' does not exist, the last one is " + prefix + std::to_string(count - 1));
    return (uint32_t)index;
}

static uint32_t ParseRegister(const std::string& token)
{
    return ParseIndex(token, '$', ISA::NUM_REGISTERS);
}

// SRCA and SRCB: register or constant
static uint32_t ParseSource(const std::string& token)
{
    if (token[0] == 'C')
        return ISA::SRC_IS_CONSTANT | ParseIndex(token, 'C', ISA::NUM_CONSTANTS);
    if (token[0] != '$')
        Error("'" + token + "' is not a register ($0, $1...) or a constant (C0, C1...)");
    return ParseRegister(token);
}

// 16-bit float. Hexadecimal gives the raw bits.
static uint32_t ParseImmediate(const std::string& token)
{
    if (IsHex(token))
    {
        int64_t bits = 0;
        if (!ParseInteger(token, bits))
            Error("'" + token + "' is not a number");
        if (bits > 0xFFFF)
            Error("'" + token + "' does not fit in 16 bits, use a constant");
        return (uint32_t)bits;
    }
    
    float value = ParseFloat(token);
    __fp16 value16 = (__fp16)value;
    if (std::isinf((float)value16) && !std::isinf(value))
        Error("'" + token + "' is too large for a 16-bit float, use a constant");
    return std::bit_cast<uint16_t>(value16);
}

// 32 bits without a type: float (1.0, 1.0f, 1e3), integer (1, -1) or raw bits (0x3F800000)
static uint32_t ParseConstantValue(const std::string& token)
{
    int64_t value = 0;
    if (ParseInteger(token, value))
    {
        if (value < INT32_MIN || value > UINT32_MAX)
            Error("'" + token + "' does not fit in 32 bits");
        return (uint32_t)value;
    }
    if (IsHex(token))
        Error("'" + token + "' is not a number");
    return std::bit_cast<uint32_t>(ParseFloat(token));
}

static uint32_t AssembleInstruction(std::vector<std::string> tokens)
{
    // Predicated instruction ?
    std::string& mnemonic = tokens[0];
    uint32_t cond_desc = 0;
    if (mnemonic[0] == '-' || mnemonic[0] == '+')
    {
        cond_desc = mnemonic[0] == '+' ? 0b11 : 0b10;
        mnemonic = mnemonic.substr(1);
    }
    
    auto it = ISA::opcode_map.find(mnemonic);
    if (it == ISA::opcode_map.end())
        Error("unknown instruction '" + mnemonic + "'");
    uint32_t opcode = it->second.first;
    ISA::INST_TYPE inst_type = it->second.second;
    
    auto ExpectOperands = [&](size_t count)
    {
        if (tokens.size() - 1 != count)
            Error(mnemonic + " needs " + std::to_string(count) + " operands, " + std::to_string(tokens.size() - 1) + " given");
    };
    
    // Instruction formats
    // VOP1   | OPCODE D A
    // VOP2   | OPCODE D A B
    // VOP3   | OPCODE D A B C
    // VOP1K  | OPCODE D IMM16
    // VOP2K  | OPCODE D IMM16
    // VOPC2  | OPCODE A B
    // VOPCK  | OPCODE D IMM16
    // VOPWR  | OPCODE D A
    // VOPWRK | OPCODE D IMM16
    uint32_t dest = 0, srca = 0, srcb = 0, srcc = 0, imm16 = 0;
    switch (inst_type)
    {
        case ISA::INST_TYPE::NONE:
            ExpectOperands(0);
            break;
            
        case ISA::INST_TYPE::VOP1:
        case ISA::INST_TYPE::VOPWR: // D is the output target, also written $0, $1...
            ExpectOperands(2);
            dest = ParseRegister(tokens[1]);
            srca = ParseSource(tokens[2]);
            break;
            
        case ISA::INST_TYPE::VOP2:
            ExpectOperands(3);
            dest = ParseRegister(tokens[1]);
            srca = ParseSource(tokens[2]);
            srcb = ParseSource(tokens[3]);
            break;
            
        case ISA::INST_TYPE::VOP3:
            ExpectOperands(4);
            dest = ParseRegister(tokens[1]);
            srca = ParseSource(tokens[2]);
            srcb = ParseSource(tokens[3]);
            srcc = ParseRegister(tokens[4]);
            break;
            
        case ISA::INST_TYPE::VOPC2:
            ExpectOperands(2);
            srca = ParseSource(tokens[1]);
            srcb = ParseSource(tokens[2]);
            break;
            
        case ISA::INST_TYPE::VOP1K:
        case ISA::INST_TYPE::VOP2K:
        case ISA::INST_TYPE::VOPCK:
        case ISA::INST_TYPE::VOPWRK:
            ExpectOperands(2);
            dest = ParseRegister(tokens[1]);
            imm16 = ParseImmediate(tokens[2]);
            break;
    }
    
    // The immediate and the sources share the same bits, the unused ones are 0
    return (opcode << ISA::OPCODE_LOC) |
           (cond_desc << ISA::COND_DEC_LOC) |
           (dest << ISA::DEST_LOC) |
           (srca << ISA::SRCA_LOC) |
           (srcb << ISA::SRCB_LOC) |
           (srcc << ISA::SRCC_LOC) |
           (imm16 << ISA::SIMM_LOC);
}

std::pair<std::vector<uint32_t>, std::array<uint32_t, ISA::NUM_CONSTANTS>> Assemble(const std::string& program)
{
    std::vector<uint32_t> instructions;
    std::array<uint32_t, ISA::NUM_CONSTANTS> constants = {};
    label_map.clear();
    
    bool constant_block = false;
    current_line_number = 0;
    for (const std::string& line : SplitLines(program))
    {
        ++current_line_number;
        current_line = line;
        
        std::vector<std::string> tokens = Tokenize(line);
        if (tokens.empty())
            continue;
        
        if (tokens[0][0] == '.') // Special meaning
        {
            if (tokens.size() == 1 && tokens[0] == ".constants")
                constant_block = true;
            else if (tokens.size() == 1 && tokens[0] == ".endconstants")
                constant_block = false;
            else
                Error("unknown block '" + tokens[0] + "'");
        }
        else if (constant_block)
        {
            if (tokens.size() != 3 || tokens[1] != "=")
                Error("a constant is defined with C0 = value");
            constants[ParseIndex(tokens[0], 'C', ISA::NUM_CONSTANTS)] = ParseConstantValue(tokens[2]);
        }
        else if (tokens[0].back() == ':') // Label: address of the next instruction
        {
            std::string label = tokens[0].substr(0, tokens[0].size() - 1);
            if (label.empty() || tokens.size() != 1)
                Error("a label must be alone on its line");
            if (!label_map.insert({ label, (uint32_t)instructions.size() }).second)
                Error("label '" + label + "' already exists");
        }
        else
        {
            instructions.push_back(AssembleInstruction(tokens));
        }
    }
    if (constant_block)
        Error(".endconstants is missing");
    
    return std::make_pair(instructions, constants);
}
