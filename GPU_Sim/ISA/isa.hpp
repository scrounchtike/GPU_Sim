
#ifndef ISA_HPP
#define ISA_HPP

#include <cstdint>
#include <string_view>
#include <utility>
#include <unordered_map>
#include <array>

namespace ISA
{

constexpr uint32_t NUM_REGISTERS = 32; // Per thread: $0 to $31
constexpr uint32_t NUM_CONSTANTS = 32; // Shared by every thread: C0 to C31

/*
 
 
 Opcode Decoding
 0000 0000  = Scalar
 1000 0000  = Vector
 x100 0000  = Immediate
 
 Format    0000 0000  XY  00 000  0 0000 0  000 000  0 0000
 S/VOP3    OP.......      DST...  SRCA....  SRCB...  SRCC..
 S/VOP2    OP.......      DST...  SRCA....  SRCB...
 S/VOP1    OP.......      DST...  SRCA....
 S/VOPC2   OP.......              SRCA....  SRCB...
 
 Format    0000 0000  XY  00 000  0  0000 0000 0000 0000
 S/VOPK    OP.......      DST/SRC    IMM16..............
 S/VOPCK   OP.......      SRC...     IMM16..............
 
 X = predicated operation -> only executes based on COND flag
 Y = Polarity of cond flag check -> 0 : COND=0, 1 : COND=1
 
 // Source modes (only for SRCA and SRCB)
 0x xxxx : register $0 to $31
 1x xxxx : constant C0 to C31
 */

constexpr uint32_t L_OPCODE   = 8;
constexpr uint32_t L_COND_DEC = 2;
constexpr uint32_t L_DEST     = 5;
constexpr uint32_t L_SRCA     = 6;
constexpr uint32_t L_SRCB     = 6;
constexpr uint32_t L_SRCC     = 5;
constexpr uint32_t L_SIMM16   = 16; // Replaces SRCA, SRCB and SRCC

constexpr uint32_t L_INSTRUCTION = L_OPCODE + L_COND_DEC + L_DEST + L_SRCA + L_SRCB + L_SRCC;
constexpr uint32_t NUM_OPCODES   = 1 << L_OPCODE;
static_assert(L_INSTRUCTION == 32);

constexpr uint64_t OPCODE_MASK   = 0xFF000000;
constexpr uint64_t COND_DEC_MASK = 0x00C00000;
constexpr uint64_t DEST_MASK     = 0x003E0000;
constexpr uint64_t SRCA_MASK     = 0x0001F800;
constexpr uint64_t SRCB_MASK     = 0x000007E0;
constexpr uint64_t SRCC_MASK     = 0x0000001F;
constexpr uint64_t SIMM_MASK     = 0x0000FFFF;

constexpr uint32_t OPCODE_LOC    = __builtin_ctzl(OPCODE_MASK);
constexpr uint32_t COND_DEC_LOC  = __builtin_ctzl(COND_DEC_MASK);
constexpr uint32_t DEST_LOC      = __builtin_ctzl(DEST_MASK);
constexpr uint32_t SRCA_LOC      = __builtin_ctzl(SRCA_MASK);
constexpr uint32_t SRCB_LOC      = __builtin_ctzl(SRCB_MASK);
constexpr uint32_t SRCC_LOC      = __builtin_ctzl(SRCC_MASK);
constexpr uint32_t SIMM_LOC      = __builtin_ctzl(SIMM_MASK);

// In SRCA and SRCB: the source is a constant, not a register
constexpr uint32_t SRC_IS_CONSTANT = 0x20;

constexpr uint32_t CORE_OPRT_MASK = 0x2F000000;
constexpr uint32_t SFU_OPRT_MASK  = 0x07000000;

constexpr uint32_t CORE_OPRT_LOC = __builtin_ctzl(CORE_OPRT_MASK);
constexpr uint32_t SFU_OPRT_LOC  = __builtin_ctzl(SFU_OPRT_MASK);


/*
 |---------------|---------------|---------------|---------------|---------------|
 |---------------|--- Opcode ----|- Destination -|--- Source A --|--- Source B --|
 |----  NONE ----|
 NOP             |     0x00      |
 HALT            |     0x01      |
 
 |----  VOP1 ----|     0x80      |
 V_ABS_F32       |     0x81      |     0x00      |     0x00      |     ----      |  D=|A|
 V_NEG_F32       |     0x82      |     0x00      |     0x00      |     ----      |  D=-A
 V_MOV_B32       |     0x83      |     0x00      |     0x00      |     ----      |  D=A
 V_FLOOR_F32     |     0x84      |     0x00      |     0x00      |     ----      |  D=floor(A)
 V_CEIL_F32      |     0x85      |     0x00      |     0x00      |     ----      |  D=ceil(A)
 V_ROUND_F32     |     0x86      |     0x00      |     0x00      |     ----      |  D=round(A)
 
 V_CVTFI_F32     |     0x87      |     0x00      |     0x00      |     ----      |  D=int(A)
 V_CVTIF_F32     |     0x88      |     0x00      |     0x00      |     ----      |  D=float(A)
 
 // Special Functions
 V_SIN_F32       |     0x8A      |     0x00      |     0x00      |     ----      |  D=sin(A)
 V_COS_F32       |     0x8B      |     0x00      |     0x00      |     ----      |  D=cos(A)
 V_RECIP_F32     |     0x8C      |     0x00      |     0x00      |     ----      |  D=1/A
 V_RECSQRT_F32   |     0x8D      |     0x00      |     0x00      |     ----      |  D=1/sqrt(A)
 V_EXP_F32       |     0x8E      |     0x00      |     0x00      |     ----      |  D=2^(A)
 V_LOG_F32       |     0x8F      |     0x00      |     0x00      |     ----      |  D=log2(A)
 
 |----  VOP2 ----|     0x90      |
 V_ADD_F32       |     0x91      |     0x00      |     0x00      |     0x00      |  D=A+B
 V_SUB_F32       |     0x92      |     0x00      |     0x00      |     0x00      |  D=A-B
 V_MUL_F32       |     0x93      |     0x00      |     0x00      |     0x00      |  D=A*B
 V_MIN_F32       |     0x94      |     0x00      |     0x00      |     0x00      |  D=min(A,B)
 V_MAX_F32       |     0x95      |     0x00      |     0x00      |     0x00      |  D=max(A,B)
 
 
 |--- SPECIAL ---|     0x9A      |
 V_OUTPUT_F32    |     0x9A      |     0x00      |     0x00      |     ----      |  OUT[D]=A
 
 //V_SAMPLE_F32    |     0x9B      |     0x00      |     0x00      |     0x00      |  reg[D,D+4] = sample(A,B)
 //V_STORE_B32     |     0x9C      |     0x00      |     0x00      |     ----      |  mem[D] = A
 
 |----  VOP3 ----|     0xA0      |               |               |               |--- Source C --|
 V_FMA_F32       |     0xA1      |     0x00      |     0x00      |     0x00      |     0x00      |  D=A*B+C
 V_CLAMP_F32     |     0xA2      |     0x00      |     0x00      |     0x00      |     0x00      |  D=max(B,min(A,C))
 
 |---- VOP2K ----|     0xD0      |
 V_ADDK_F16      |     0xD1      |     0x00      |             FIMM16            |  D=D+F32(FIMM16)
 V_MULK_F16      |     0xD3      |     0x00      |             FIMM16            |  D=D*F32(FIMM16)
 V_MINK_F16      |     0xD4      |     0x00      |             FIMM16            |  D=min(D,F32(FIMM16))
 V_MAXK_F16      |     0xD5      |     0x00      |             FIMM16            |  D=max(D,F32(FIMM16))
 
 |---- VOP1K ----|     0xDF      |
 V_MOVK_F16      |     0xDF      |     0x00      |             FIMM16            |  D=F32(FIMM16)
 
 |--  SPECIALK --|     0xDA      |
 V_OUTPUTK_F16   |     0xDA      |     0x00      |             FIMM16            |  OUT[D]=F32(FIMM16)
 
 
 // Comparisons follow IEEE 754: with a NaN they are all false, except NEQ
 |---  VOPC2  ---|     0xB0      |
 V_LT_F32        |     0xB1      |     ----      |     0x00      |     0x00      |  COND=(A<B)
 V_LTE_F32       |     0xB2      |     ----      |     0x00      |     0x00      |  COND=(A<=B)
 V_EQ_F32        |     0xB3      |     ----      |     0x00      |     0x00      |  COND=(A==B)
 V_GTE_F32       |     0xB4      |     ----      |     0x00      |     0x00      |  COND=(A>=B)
 V_GT_F32        |     0xB5      |     ----      |     0x00      |     0x00      |  COND=(A>B)
 V_NEQ_F32       |     0xB6      |     ----      |     0x00      |     0x00      |  COND=(A!=B)
 
 |---  VOPCK  ---|     0xE0      |
 V_LTK_F16       |     0xE1      |     0x00      |             FIMM16            |  COND=(D<F32(FIMM16))
 V_LTEK_F16      |     0xE2      |     0x00      |             FIMM16            |  COND=(D<=F32(FIMM16))
 V_EQK_F16       |     0xE3      |     0x00      |             FIMM16            |  COND=(D==F32(FIMM16))
 V_GTEK_F16      |     0xE4      |     0x00      |             FIMM16            |  COND=(D>=F32(FIMM16))
 V_GTK_F16       |     0xE5      |     0x00      |             FIMM16            |  COND=(D>F32(FIMM16))
 V_NEQK_F16      |     0xE6      |     0x00      |             FIMM16            |  COND=(D!=F32(FIMM16))
 
 
 
 */
enum class INST_TYPE : uint8_t
{
    NONE,
    
    //    SOP1,
    //    SOP2,
    //    SOPK,
    //    SOPC2,
    //    SOPCK,
    //    SOPBK,
    
    VOP1,
    VOP2,
    VOP3,
    
    VOP1K,
    VOP2K,
    
    VOPC2,
    VOPCK,
    
    VOPWR,
    VOPWRK,
};

const std::unordered_map<uint32_t, INST_TYPE> OPCODE_TO_INST_TYPE =
{
    {0x00, INST_TYPE::NONE},
    
    {0x80, INST_TYPE::VOP1},
    {0x81, INST_TYPE::VOP1},
    {0x82, INST_TYPE::VOP1},
    {0x83, INST_TYPE::VOP1},
    {0x84, INST_TYPE::VOP1},
    {0x85, INST_TYPE::VOP1},
    {0x86, INST_TYPE::VOP1},
    
    {0x87, INST_TYPE::VOP1},
    {0x88, INST_TYPE::VOP1},
    
    {0x8A, INST_TYPE::VOP1},
    {0x8B, INST_TYPE::VOP1},
    {0x8C, INST_TYPE::VOP1},
    {0x8D, INST_TYPE::VOP1},
    {0x8E, INST_TYPE::VOP1},
    {0x8F, INST_TYPE::VOP1},
    
    {0x90, INST_TYPE::VOP2},
    {0x91, INST_TYPE::VOP2},
    {0x92, INST_TYPE::VOP2},
    {0x93, INST_TYPE::VOP2},
    {0x94, INST_TYPE::VOP2},
    {0x95, INST_TYPE::VOP2},
    
    {0x9A, INST_TYPE::VOPWR},
    //{0x9B, INST_TYPE::VOP2},
    //{0x9C, INST_TYPE::VOP1},
    
    {0xA0, INST_TYPE::VOP3},
    {0xA1, INST_TYPE::VOP3},
    {0xA2, INST_TYPE::VOP3},
    
    {0xD0, INST_TYPE::VOP2K},
    {0xD1, INST_TYPE::VOP2K},
    {0xD3, INST_TYPE::VOP2K},
    {0xD4, INST_TYPE::VOP2K},
    {0xD5, INST_TYPE::VOP2K},
    
    
    {0xDF, INST_TYPE::VOP1K},
    
    {0xDA, INST_TYPE::VOPWRK},
    
    {0xB0, INST_TYPE::VOPC2},
    {0xB1, INST_TYPE::VOPC2},
    {0xB2, INST_TYPE::VOPC2},
    {0xB3, INST_TYPE::VOPC2},
    {0xB4, INST_TYPE::VOPC2},
    {0xB5, INST_TYPE::VOPC2},
    {0xB6, INST_TYPE::VOPC2},
    
    {0xE0, INST_TYPE::VOPCK},
    {0xE1, INST_TYPE::VOPCK},
    {0xE2, INST_TYPE::VOPCK},
    {0xE3, INST_TYPE::VOPCK},
    {0xE4, INST_TYPE::VOPCK},
    {0xE5, INST_TYPE::VOPCK},
    {0xE6, INST_TYPE::VOPCK}
};

enum OP_SRC : uint8_t
{
    OP_NONE,
    OP_REGD,
    OP_REGA,
    OP_REGB,
    OP_REGC,
    OP_IMM
};

// Operand collector modes (reg_a and reg_b can also be constants)
//        | DEST  | OPA   | OPB   | OPC   |
// NONE   |  ---  |  ---  |  ---  |  ---  |
// VOP1   | reg_d | reg_a |  ---  |  ---  |
// VOP2   | reg_d | reg_a | reg_b |  ---  |
// VOP3   | reg_d | reg_a | reg_b | reg_c |
// VOP1K  | reg_d | IMM32 |  ---  |  ---  |
// VOP2K  | reg_d | reg_d | IMM32 |  ---  |
// VOPC2  |  ---  | reg_a | reg_b |  ---  |
// VOPCK  |  ---  | reg_d | IMM32 |  ---  |
// VOPWR  | reg_d | reg_a |  ---  |  ---  |
// VOPWRK | reg_d | IMM32 |  ---  |  ---  |
const std::unordered_map<INST_TYPE, OP_SRC> INST_TYPE_TO_OPA_SRC =
{
    {INST_TYPE::NONE, OP_NONE},
    {INST_TYPE::VOP1, OP_REGA},
    {INST_TYPE::VOP2, OP_REGA},
    {INST_TYPE::VOP3, OP_REGA},
    {INST_TYPE::VOP1K, OP_IMM},
    {INST_TYPE::VOP2K, OP_REGD},
    {INST_TYPE::VOPC2, OP_REGA},
    {INST_TYPE::VOPCK, OP_REGD},
    {INST_TYPE::VOPWR, OP_REGA},
    {INST_TYPE::VOPWRK, OP_IMM},
};
const std::unordered_map<INST_TYPE, OP_SRC> INST_TYPE_TO_OPB_SRC =
{
    {INST_TYPE::NONE, OP_NONE},
    {INST_TYPE::VOP1, OP_NONE},
    {INST_TYPE::VOP2, OP_REGB},
    {INST_TYPE::VOP3, OP_REGB},
    {INST_TYPE::VOP1K, OP_NONE},
    {INST_TYPE::VOP2K, OP_IMM},
    {INST_TYPE::VOPC2, OP_REGB},
    {INST_TYPE::VOPCK, OP_IMM},
    {INST_TYPE::VOPWR, OP_NONE},
    {INST_TYPE::VOPWRK, OP_NONE},
};
const std::unordered_map<INST_TYPE, OP_SRC> INST_TYPE_TO_OPC_SRC =
{
    {INST_TYPE::NONE, OP_NONE},
    {INST_TYPE::VOP1, OP_NONE},
    {INST_TYPE::VOP2, OP_NONE},
    {INST_TYPE::VOP3, OP_REGC},
    {INST_TYPE::VOP1K, OP_NONE},
    {INST_TYPE::VOP2K, OP_NONE},
    {INST_TYPE::VOPC2, OP_NONE},
    {INST_TYPE::VOPCK, OP_NONE},
    {INST_TYPE::VOPWR, OP_NONE},
    {INST_TYPE::VOPWRK, OP_NONE},
};

// Map Mnemonic opcode name to Opcode + Opcode type (SOP1, SOP2, VOP1, etc)
const std::unordered_map<std::string_view, std::pair<uint8_t, INST_TYPE>> opcode_map =
{
    {"NOP", {0x00, INST_TYPE::NONE}},
    
    /// Vector VOP1
    {"V_ABS_F32", {0x81, INST_TYPE::VOP1}},
    {"V_NEG_F32", {0x82, INST_TYPE::VOP1}},
    {"V_MOV_B32", {0x83, INST_TYPE::VOP1}},
    {"V_FLOOR_F32", {0x84, INST_TYPE::VOP1}},
    {"V_CEIL_F32", {0x85, INST_TYPE::VOP1}},
    {"V_ROUND_F32", {0x86, INST_TYPE::VOP1}},
    
    {"V_CVTFI_F32", {0x87, INST_TYPE::VOP1}},
    {"V_CVTIF_F32", {0x88, INST_TYPE::VOP1}},
    
    {"V_SIN_F32", {0x8A, INST_TYPE::VOP1}},
    {"V_COS_F32", {0x8B, INST_TYPE::VOP1}},
    {"V_RECIP_F32", {0x8C, INST_TYPE::VOP1}},
    {"V_RECSQRT_F32", {0x8D, INST_TYPE::VOP1}},
    {"V_EXP_F32", {0x8E, INST_TYPE::VOP1}},
    {"V_LOG_F32", {0x8F, INST_TYPE::VOP1}},
    
    /// Vector VOP2
    {"V_ADD_F32", {0x91, INST_TYPE::VOP2}},
    {"V_SUB_F32", {0x92, INST_TYPE::VOP2}},
    {"V_MUL_F32", {0x93, INST_TYPE::VOP2}},
    {"V_MIN_F32", {0x94, INST_TYPE::VOP2}},
    {"V_MAX_F32", {0x95, INST_TYPE::VOP2}},
    
    /// Special VOPWR
    {"V_OUTPUT_F32", {0x9A, INST_TYPE::VOPWR}},
    //{"V_SAMPLE_F32", {0x9B, INST_TYPE::VOP2}},
    //{"V_STORE_B32", {0x9C, INST_TYPE::VOP1}},
    
    /// Vector VOP3
    {"V_FMA_F32", {0xA1, INST_TYPE::VOP3}},
    {"V_CLAMP_F32", {0xA2, INST_TYPE::VOP3}},
    
    /// Vector VOPK
    {"V_ADDK_F16", {0xD1, INST_TYPE::VOP2K}},
    {"V_MULK_F16", {0xD3, INST_TYPE::VOP2K}},
    {"V_MINK_F16", {0xD4, INST_TYPE::VOP2K}},
    {"V_MAXK_F16", {0xD5, INST_TYPE::VOP2K}},
    
    {"V_MOVK_F16", {0xDF, INST_TYPE::VOP1K}},
    
    /// Special VOPWRK
    {"V_OUTPUTK_F16", {0xDA, INST_TYPE::VOPWRK}},
    
    /// Vector VOPC2
    {"V_LT_F32", {0xB1, INST_TYPE::VOPC2}},
    {"V_LTE_F32", {0xB2, INST_TYPE::VOPC2}},
    {"V_EQ_F32", {0xB3, INST_TYPE::VOPC2}},
    {"V_GTE_F32", {0xB4, INST_TYPE::VOPC2}},
    {"V_GT_F32", {0xB5, INST_TYPE::VOPC2}},
    {"V_NEQ_F32", {0xB6, INST_TYPE::VOPC2}},
    
    /// Vector VOPCK
    {"V_LTK_F16", {0xE1, INST_TYPE::VOPCK}},
    {"V_LTEK_F16", {0xE2, INST_TYPE::VOPCK}},
    {"V_EQK_F16", {0xE3, INST_TYPE::VOPCK}},
    {"V_GTEK_F16", {0xE4, INST_TYPE::VOPCK}},
    {"V_GTK_F16", {0xE5, INST_TYPE::VOPCK}},
    {"V_NEQK_F16", {0xE6, INST_TYPE::VOPCK}},
    
    
};

enum RES_SEL
{
    RES_SEL_0 = 0,
    RES_SEL_FPU = 1,
    RES_SEL_OPA = 2
};

enum OPRT
{
    OPRT_ABS = 0,
    OPRT_NEG,
    OPRT_FLOOR,
    OPRT_CEIL,
    OPRT_ROUND,
    
    OPRT_ADD,
    OPRT_SUB,
    OPRT_MUL,
    
    OPRT_MIN,
    OPRT_MAX,
    
    OPRT_FMA,
    OPRT_CLAMP,
    
    OPRT_CVTFI,
    OPRT_CVTIF,
    
    OPRT_CMP, // Only sets the flag, see CONDS
};

enum SFU_OPRT
{
    SFU_OPRT_SIN = 0,
    SFU_OPRT_COS,
    SFU_OPRT_RECIP,
    SFU_OPRT_RECSQRT,
    SFU_OPRT_EXP,
    SFU_OPRT_LOG
};

enum CONDS
{
    COND_LT = 0,
    COND_LTE,
    COND_EQ,
    COND_GT,
    COND_GTE,
    COND_NEQ
};

struct Decoded
{
    uint8_t res_sel;
    uint8_t oprt;
    bool wb;
    bool vccwb;
    bool is_sfu;
    uint8_t cond;
};

constexpr Decoded GenerateDecodeSignals(uint8_t RES_SEL, uint8_t OPRT,
                                        uint8_t WB, uint8_t VCCWB,
                                        bool IS_SFU,
                                        uint8_t COND = 0b0000)
{
    Decoded decoded;
    decoded.res_sel = RES_SEL;
    decoded.oprt = OPRT;
    decoded.wb = WB;
    decoded.vccwb = VCCWB;
    decoded.is_sfu = IS_SFU;
    decoded.cond = COND;
    return decoded;
}

constexpr std::array<Decoded, NUM_OPCODES> CreateDecodeTable()
{
    std::array<Decoded, NUM_OPCODES> decode_table = {};
    
    //    Control Decode:  | RES_SEL | OPRT  | WB | SCCWB | IS_SFU | COND |
    
//    {"NOP", {0x00, INST_TYPE::NONE}},
    decode_table[0x00] = GenerateDecodeSignals(0, 0, 0, 0, 0);
//
//    /// Vector VOP1
//    {"V_ABS_F32", {0x81, INST_TYPE::VOP1}},
    decode_table[0x81] = GenerateDecodeSignals(RES_SEL_FPU, OPRT_ABS, 1, 0, 0);
//    {"V_NEG_F32", {0x82, INST_TYPE::VOP1}},
    decode_table[0x82] = GenerateDecodeSignals(RES_SEL_FPU, OPRT_NEG, 1, 0, 0);
//    {"V_MOV_B32", {0x83, INST_TYPE::VOP1}},
    decode_table[0x83] = GenerateDecodeSignals(RES_SEL_OPA, 0, 1, 0, 0);
//    {"V_FLOOR_F32", {0x84, INST_TYPE::VOP1}},
    decode_table[0x84] = GenerateDecodeSignals(RES_SEL_FPU, OPRT_FLOOR, 1, 0, 0);
//    {"V_CEIL_F32", {0x85, INST_TYPE::VOP1}},
    decode_table[0x85] = GenerateDecodeSignals(RES_SEL_FPU, OPRT_CEIL, 1, 0, 0);
//    {"V_ROUND_F32", {0x86, INST_TYPE::VOP1}},
    decode_table[0x86] = GenerateDecodeSignals(RES_SEL_FPU, OPRT_ROUND, 1, 0, 0);
    
//    {"V_CVTFI_F32", {0x87, INST_TYPE::VOP1}},
    decode_table[0x87] = GenerateDecodeSignals(RES_SEL_FPU, OPRT_CVTFI, 1, 0, 0);
//    {"V_CVTIF_F32", {0x88, INST_TYPE::VOP1}},
    decode_table[0x88] = GenerateDecodeSignals(RES_SEL_FPU, OPRT_CVTIF, 1, 0, 0);
    
//
//    {"V_SIN_F32", {0x8A, INST_TYPE::VOP1}},
    decode_table[0x8A] = GenerateDecodeSignals(RES_SEL_0, SFU_OPRT_SIN, 1, 0, 1);
//    {"V_COS_F32", {0x8B, INST_TYPE::VOP1}},
    decode_table[0x8B] = GenerateDecodeSignals(RES_SEL_0, SFU_OPRT_COS, 1, 0, 1);
//    {"V_RECIP_F32", {0x8C, INST_TYPE::VOP1}},
    decode_table[0x8C] = GenerateDecodeSignals(RES_SEL_0, SFU_OPRT_RECIP, 1, 0, 1);
//    {"V_RECSQRT_F32", {0x8D, INST_TYPE::VOP1}},
    decode_table[0x8D] = GenerateDecodeSignals(RES_SEL_0, SFU_OPRT_RECSQRT, 1, 0, 1);
//    {"V_EXP_F32", {0x8E, INST_TYPE::VOP1}},
    decode_table[0x8E] = GenerateDecodeSignals(RES_SEL_0, SFU_OPRT_EXP, 1, 0, 1);
//    {"V_LOG_F32", {0x8F, INST_TYPE::VOP1}},
    decode_table[0x8F] = GenerateDecodeSignals(RES_SEL_0, SFU_OPRT_LOG, 1, 0, 1);
//
//    /// Vector VOP2
//    {"V_ADD_F32", {0x91, INST_TYPE::VOP2}},
    decode_table[0x91] = GenerateDecodeSignals(RES_SEL_FPU, OPRT_ADD, 1, 0, 0);
//    {"V_SUB_F32", {0x92, INST_TYPE::VOP2}},
    decode_table[0x92] = GenerateDecodeSignals(RES_SEL_FPU, OPRT_SUB, 1, 0, 0);
//    {"V_MUL_F32", {0x93, INST_TYPE::VOP2}},
    decode_table[0x93] = GenerateDecodeSignals(RES_SEL_FPU, OPRT_MUL, 1, 0, 0);
//    {"V_MIN_F32", {0x94, INST_TYPE::VOP2}},
    decode_table[0x94] = GenerateDecodeSignals(RES_SEL_FPU, OPRT_MIN, 1, 0, 0);
//    {"V_MAX_F32", {0x95, INST_TYPE::VOP2}},
    decode_table[0x95] = GenerateDecodeSignals(RES_SEL_FPU, OPRT_MAX, 1, 0, 0);
//
//    /// Special VOPWR
//    {"V_OUTPUT_F32", {0x9A, INST_TYPE::VOPWR}},
    decode_table[0x9A] = GenerateDecodeSignals(RES_SEL_OPA, 0, 0, 0, 0);
//    //{"V_SAMPLE_F32", {0x9B, INST_TYPE::VOP2}},
//    //{"V_STORE_B32", {0x9C, INST_TYPE::VOP1}},
//    
//    /// Vector VOP3
//    {"V_FMA_F32", {0xA1, INST_TYPE::VOP3}},
    decode_table[0xA1] = GenerateDecodeSignals(RES_SEL_FPU, OPRT_FMA, 1, 0, 0);
//    {"V_CLAMP_F32", {0xA2, INST_TYPE::VOP3}},
    decode_table[0xA2] = GenerateDecodeSignals(RES_SEL_FPU, OPRT_CLAMP, 1, 0, 0);
//
//    /// Vector VOP2K
//    {"V_ADDK_F16", {0xD1, INST_TYPE::VOPK}},
    decode_table[0xD1] = GenerateDecodeSignals(RES_SEL_FPU, OPRT_ADD, 1, 0, 0);
//    {"V_MULK_F16", {0xD3, INST_TYPE::VOPK}},
    decode_table[0xD3] = GenerateDecodeSignals(RES_SEL_FPU, OPRT_MUL, 1, 0, 0);
//    {"V_MINK_F16", {0xD4, INST_TYPE::VOPK}},
    decode_table[0xD4] = GenerateDecodeSignals(RES_SEL_FPU, OPRT_MIN, 1, 0, 0);
//    {"V_MAXK_F16", {0xD5, INST_TYPE::VOPK}},
    decode_table[0xD5] = GenerateDecodeSignals(RES_SEL_FPU, OPRT_MAX, 1, 0, 0);
    
//    /// Vector VOP1K
//    {"V_MOVK_F16", {0xDF, INST_TYPE::VOPK}},
    decode_table[0xDF] = GenerateDecodeSignals(RES_SEL_OPA, 0, 1, 0, 0);
//
//    /// Special VOPWRK
//    {"V_OUTPUTK_F16", {0xDA, INST_TYPE::VOPWRK}},
    decode_table[0xDA] = GenerateDecodeSignals(RES_SEL_OPA, 0, 0, 0, 0);
//
//    /// Vector VOPC2
//    {"V_LT_F32", {0xB1, INST_TYPE::VOPC2}},
    decode_table[0xB1] = GenerateDecodeSignals(RES_SEL_0, OPRT_CMP, 0, 1, 0, COND_LT);
//    {"V_LTE_F32", {0xB2, INST_TYPE::VOPC2}},
    decode_table[0xB2] = GenerateDecodeSignals(RES_SEL_0, OPRT_CMP, 0, 1, 0, COND_LTE);
//    {"V_EQ_F32", {0xB3, INST_TYPE::VOPC2}},
    decode_table[0xB3] = GenerateDecodeSignals(RES_SEL_0, OPRT_CMP, 0, 1, 0, COND_EQ);
//    {"V_GTE_F32", {0xB4, INST_TYPE::VOPC2}},
    decode_table[0xB4] = GenerateDecodeSignals(RES_SEL_0, OPRT_CMP, 0, 1, 0, COND_GTE);
//    {"V_GT_F32", {0xB5, INST_TYPE::VOPC2}},
    decode_table[0xB5] = GenerateDecodeSignals(RES_SEL_0, OPRT_CMP, 0, 1, 0, COND_GT);
//    {"V_NEQ_F32", {0xB6, INST_TYPE::VOPC2}},
    decode_table[0xB6] = GenerateDecodeSignals(RES_SEL_0, OPRT_CMP, 0, 1, 0, COND_NEQ);
//
//    /// Vector VOPCK
//    {"V_LTK_F16", {0xE1, INST_TYPE::VOPCK}},
    decode_table[0xE1] = GenerateDecodeSignals(RES_SEL_0, OPRT_CMP, 0, 1, 0, COND_LT);
//    {"V_LTEK_F16", {0xE2, INST_TYPE::VOPCK}},
    decode_table[0xE2] = GenerateDecodeSignals(RES_SEL_0, OPRT_CMP, 0, 1, 0, COND_LTE);
//    {"V_EQK_F16", {0xE3, INST_TYPE::VOPCK}},
    decode_table[0xE3] = GenerateDecodeSignals(RES_SEL_0, OPRT_CMP, 0, 1, 0, COND_EQ);
//    {"V_GTEK_F16", {0xE4, INST_TYPE::VOPCK}},
    decode_table[0xE4] = GenerateDecodeSignals(RES_SEL_0, OPRT_CMP, 0, 1, 0, COND_GTE);
//    {"V_GTK_F16", {0xE5, INST_TYPE::VOPCK}},
    decode_table[0xE5] = GenerateDecodeSignals(RES_SEL_0, OPRT_CMP, 0, 1, 0, COND_GT);
//    {"V_NEQK_F16", {0xE6, INST_TYPE::VOPCK}},
    decode_table[0xE6] = GenerateDecodeSignals(RES_SEL_0, OPRT_CMP, 0, 1, 0, COND_NEQ);
    
    return decode_table;
}

constexpr std::array<Decoded, NUM_OPCODES> decode_table = CreateDecodeTable();

}

#endif // !ISA_HPP

