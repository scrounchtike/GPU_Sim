
#ifndef old_isa_h
#define old_isa_h

#include <array>
#include <unordered_map>
#include <string>

// GPU ISA

namespace ISA
{

/*
 
 Opcode Decoding
 0000 0000  = Scalar
 1000 0000  = Floating-point
 x100 0000  = Conditional
 xx10 0000  = Immediate
 
 1111 xxxx = Special ops
 
 Format  0000 0000  XY00 0000  0000 0000  0000 0000
 SOP2    OP.......    DST....  SRC2.....  SRC1.....
 SOPK    OP.......    DST/SRC  SIMM16..............
 SOP1    OP.......    DST....  SRC1.....
 
 X = predicated operation -> only executes based on COND flag
 Y = Polarity of cond flag check -> 0 : COND=0, 1 : COND=1
 
 // 40 bit format
 Format  0000 0000  XY00 0000  0000 0000  0000 0000  0000 0000
 SOP2    OP.......    DST....  SRC2.....  SRC1.....  SRC3.....
 
 
 |---------------|---------------|---------------|---------------|---------------|
 |---------------|--- Opcode ----|- Destination -|--- Source A --|--- Source B --|
 |----  NONE ----|
 NOP               |     0x00      |
 
 |----  SOP2 ----|               |
 S_ADD_I32       |     0x01      |     0x00      |     0x00      |     0x00      |  D=A+B
 S_ADD_U32       |     0x02      |     0x00      |     0x00      |     0x00      |  D=A+B
 S_SUB_I32       |     0x03      |     0x00      |     0x00      |     0x00      |  D=A-B
 S_SUB_U32       |     0x04      |     0x00      |     0x00      |     0x00      |  D=A-B
 S_MIN_I32       |     0x05      |     0x00      |     0x00      |     0x00      |  D=min(A,B)
 S_MIN_U32       |     0x06      |     0x00      |     0x00      |     0x00      |  D=min(A,B)
 S_MAX_I32       |     0x07      |     0x00      |     0x00      |     0x00      |  D=max(A,B)
 S_MAX_U32       |     0x08      |     0x00      |     0x00      |     0x00      |  D=max(A,B)
 S_MUL_I32       |     0x09      |     0x00      |     0x00      |     0x00      |  D=A*B
 S_LSHL_B32      |     0x0A      |     0x00      |     0x00      |     0x00      |  D=A<<B
 S_LSHR_B32      |     0x0B      |     0x00      |     0x00      |     0x00      |  D=A>>B
 S_ASHR_I32      |     0x0C      |     0x00      |     0x00      |     0x00      |  D=A>>>B
 // Bitwise
 S_AND_B32       |     0x0D      |     0x00      |     0x00      |     0x00      |  D=A&B
 S_OR_B32        |     0x0E      |     0x00      |     0x00      |     0x00      |  D=A|B
 S_XOR_B32       |     0x0F      |     0x00      |     0x00      |     0x00      |  D=A^B
 
 
 |----  SOP1 ----|
 S_ABS_I32       |     0x10      |     0x00      |     0x00      |     ----      |  D=abs(A)
 S_NEG_I32       |     0x11      |     0x00      |     0x00      |     ----      |  D=(-A)
 // Bitwise
 S_NOT_B32       |     0x12      |     0x00      |     0x00      |     ----      |  D=(~A)
 
 S_MOV_B32         |     0x13      |     0x00      |     0x00      |     ----      |  D=A
 
 |----  SOPK ----|
 S_ADDK_I32      |     0x20      |     0x00      |             SIMM16                |  D=D+SIMM16
 S_MULK_I32      |     0x21      |     0x00      |             SIMM16                |  D=D*SIMM16
 S_MOVK_I32      |     0x22      |     0x00      |             SIMM16                |  D=SIMM16
 S_LSHLK_B32     |     0x23      |     0x00      |             SIMM16                |  D=D<<abs(SIMM16)
 S_LSHRK_B32     |     0x24      |     0x00      |             SIMM16                |  D=D>>abs(SIMM16)
 
 |----  VOPK ----|
 V_ADDK_F16      |     0x26      |     0x00      |             FIMM16                |  D=D+F32(FIMM16)
 V_MULK_F16      |     0x27      |     0x00      |             FIMM16                |  D=D*F32(FIMM16)
 V_DIVK_F16      |     0x28      |     0x00      |             FIMM16                |  D=D/F32(FIMM16)
 V_MOVK_F16      |     0x29      |     0x00      |             FIMM16                |  D=F32(FIMM16)
 
 
 // Control logic
 |----  SOPBK ---|     0x30      |
 JUMP            |     0x31      |     ----      |             SIMM16                |  PC=abs(SIMM16)
 
 CALL            |     0x32      |     ----      |             SIMM16                |  stack_pc.push(PC+1); PC=abs(SIMM16)
 
 |----  NONE ----|
 RET             |     0x33      |     ----      |     ----      |     ----      |  PC=stack_pc.pop()
 
 // Conditionals
 |----  SOPC2 ---|     0x40      |
 
 S_TEST_LT         |     0x41      |     ----      |     0x00      |     0x00      |  SCC=(A-B); COND=(!scc.zero & scc.overflow)
 S_TEST_LTE         |     0x42      |     ----      |     0x00      |     0x00      |  SCC=(A-B); COND=(scc.zero | scc.overflow)
 S_TEST_EQ         |     0x43      |     ----      |     0x00      |     0x00      |  SCC=(A-B); COND=(scc.zero)
 S_TEST_GTE         |     0x44      |     ----      |     0x00      |     0x00      |  SCC=(A-B); COND=(scc.zero | !scc.overflow)
 S_TEST_GT         |     0x45      |     ----      |     0x00      |     0x00      |  SCC=(A-B); COND=(!scc.zero & !scc.overflow)
 S_TEST_NEQ         |     0x46      |     ----      |     0x00      |     0x00      |  SCC=(A-B); COND=(!scc.zero)
 
 |----  SOPCK ---|     0x60      |
 S_TESTK_LT         |     0x61      |     0x00      |             SIMM16                |  SCC=(D-SIMM16); COND=(!scc.zero & scc.overflow)
 S_TESTK_LTE     |     0x62      |     0x00      |             SIMM16                |  SCC=(D-SIMM16); COND=(scc.zero | scc.overflow)
 S_TESTK_EQ         |     0x63      |     0x00      |             SIMM16                |  SCC=(D-SIMM16); COND=(scc.zero)
 S_TESTK_GTE     |     0x64      |     0x00      |             SIMM16                |  SCC=(D-SIMM16); COND=(scc.zero | !scc.overflow)
 S_TESTK_GT         |     0x65      |     0x00      |             SIMM16                |  SCC=(D-SIMM16); COND=(!scc.zero & !scc.overflow)
 S_TESTK_NEQ     |     0x66      |     0x00      |             SIMM16                |  SCC=(D-SIMM16); COND=(!scc.zero)
 
 
 |----  VOP2 ----|     0x80      |
 V_ADD_F32       |     0x80      |     0x00      |     0x00      |     0x00      |  D=A+B
 V_SUB_F32       |     0x81      |     0x00      |     0x00      |     0x00      |  D=A-B
 V_MAD_F32       |     0x82      |     0x00      |     0x00      |     0x00      |  D=D+A*B
 V_MUL_F32       |     0x83      |     0x00      |     0x00      |     0x00      |  D=A*B
 V_DIV_F32       |     0x84      |     0x00      |     0x00      |     0x00      |  D=A/B
 V_MIN_F32       |     0x85      |     0x00      |     0x00      |     0x00      |  D=min(A,B)
 V_MAX_F32       |     0x86      |     0x00      |     0x00      |     0x00      |  D=max(A,B)
 
 
 |----  VOP1 ----|
 // Transcendental Functions
 V_SIN_F32       |     0xB0      |     0x00      |     0x00      |     ----      |  D=sin(A)
 V_COS_F32       |     0xB1      |     0x00      |     0x00      |     ----      |  D=cos(A)
 V_REC_F32       |     0xB2      |     0x00      |     0x00      |     ----      |  D=1/A
 V_SQRT_F32      |     0xB3      |     0x00      |     0x00      |     ----      |  D=sqrt(A)
 V_EXP_F32       |     0xB4      |     0x00      |     0x00      |     ----      |  D=2^(A)
 V_LOG_F32       |     0xB5      |     0x00      |     0x00      |     ----      |  D=log2(A)
 
 
 
 V_ABS_F32         |     0x8A      |     0x00      |     0x00      |     ----      |  D=abs(A)
 V_NEG_F32         |     0x8B      |     0x00      |     0x00      |     ----      |  D=-A
 
 
 V_FLOOR_F32     |     0xA0      |     0x00      |     0x00      |     ----      |  D=floor(a)
 V_CEIL_F32      |     0xA1      |     0x00      |     0x00      |     ----      |  D=ceil(a)
 V_ROUND_F32     |     0xA2      |     0x00      |     0x00      |     ----      |  D=round(a)
 
 
 V_CVT_I32_F32   |     0x91      |     0x00      |     0x00      |     ----      |  D=float(A)
 V_CVT_U32_F32   |     0x92      |     0x00      |     0x00      |     ----      |  D=float(A)
 
 V_F32_I32_FL    |     0x93      |     0x00      |     0x00      |     ----      |  D=floor(A)
 V_F32_I32_CE    |     0x94      |     0x00      |     0x00      |     ----      |  D=ceil(A)
 V_F32_I32_RO    |     0x95      |     0x00      |     0x00      |     ----      |  D=round(A)
 
 
 |----  NONE ----|
 HALT               |     0xF0      |     ----      |     ----      |     ----      |  Halt
 SLEEP             |     0xF1      |     ----      |     ----      |     ----      |  Inform warp scheduler to stop executing this thread;
                                                                                    Once all threads are asleep, sleep the warp
 |----  VOP2 ----|
 OUTPUT             |     0xFA      |     0x00      |     0x00      |     0x00      |  OUTPUT.write(D,A,B)
 SAMPLE             |     0xFB      |     0x00      |     0x00      |     ----      |  TEX.write(D,A,A+n)
 |----  NONE ----|
 GATHER             |     0xFC      |     0x00      |     0x00      |     ----      |  TEX.write(D,A,A+n)
 
 */

enum class INST_TYPE : uint8_t
{
    NONE,
    
    SOP1,
    SOP2,
    SOPK,
    SOPC2,
    SOPCK,
    
    SOPBK,
    
    VOP1,
    VOP2,
    VOP3,
    VOPK
};

// Map Mnemonic opcode name to Opcode + Opcode type (SOP1, SOP2, VOP1, etc)
const std::unordered_map<std::string_view, std::pair<uint8_t, INST_TYPE>> opcode_map = {
    {"NOP", {0x00, INST_TYPE::NONE}},
    
    /// Scalar SOP2
    // Scalar Arithmetic SOP2
    {"S_ADD_I32", {0x01, INST_TYPE::SOP2}},
    {"S_ADD_U32", {0x02, INST_TYPE::SOP2}},
    {"S_SUB_I32", {0x03, INST_TYPE::SOP2}},
    {"S_SUB_U32", {0x04, INST_TYPE::SOP2}},
    {"S_MIN_I32", {0x05, INST_TYPE::SOP2}},
    {"S_MIN_U32", {0x06, INST_TYPE::SOP2}},
    {"S_MAX_I32", {0x07, INST_TYPE::SOP2}},
    {"S_MAX_U32", {0x08, INST_TYPE::SOP2}},
    {"S_MUL_I32", {0x09, INST_TYPE::SOP2}},
    
    {"S_LSHL_B32", {0x0A, INST_TYPE::SOP2}},
    {"S_LSHR_B32", {0x0B, INST_TYPE::SOP2}},
    {"S_ASHR_I32", {0x0C, INST_TYPE::SOP2}},
    
    // Scalar Bitwise SOP2
    {"S_AND_B32",  {0x0D, INST_TYPE::SOP2}},
    {"S_OR_B32",   {0x0E, INST_TYPE::SOP2}},
    {"S_XOR_B32",  {0x0F, INST_TYPE::SOP2}},
    
    /// Scalar SOP1
    // Scalar Arithmetic SOP1
    {"S_ABS_I32", {0x10, INST_TYPE::SOP1}},
    {"S_NEG_I32", {0x11, INST_TYPE::SOP1}},
    // Scalar Bitwise SOP1
    {"S_NOT_B32", {0x12, INST_TYPE::SOP1}},
    
    {"S_MOV_B32", {0x13, INST_TYPE::SOP1}}, // Technically this is neither SOP1 or VOP1 but both..
    
    /// Scalar SOPK
    // Scalar Arithmetic SOPK
    {"S_ADDK_I32", {0x20, INST_TYPE::SOPK}},
    {"S_MULK_I32", {0x21, INST_TYPE::SOPK}},
    {"S_MOVK_I32", {0x22, INST_TYPE::SOPK}},
    {"S_LSHLK_B32", {0x23, INST_TYPE::SOPK}},
    {"S_LSHRK_B32", {0x24, INST_TYPE::SOPK}},
    
    {"V_ADDK_F16", {0x26, INST_TYPE::VOPK}},
    {"V_MULK_F16", {0x27, INST_TYPE::VOPK}},
    {"V_DIVK_F16", {0x28, INST_TYPE::VOPK}},
    {"V_MOVK_F16", {0x29, INST_TYPE::VOPK}},
    
    
    /// Flow control
    {"JUMP",  {0x31, INST_TYPE::SOPBK}},
    
    {"CALL",  {0x32, INST_TYPE::SOPBK}},
    {"RET",  {0x33, INST_TYPE::NONE}},
    
    /// Scalar Conditionals
    {"S_TEST_LT",  {0x41, INST_TYPE::SOPC2}},
    {"S_TEST_LTE",  {0x42, INST_TYPE::SOPC2}},
    {"S_TEST_EQ",  {0x43, INST_TYPE::SOPC2}},
    {"S_TEST_GTE",  {0x44, INST_TYPE::SOPC2}},
    {"S_TEST_GT",  {0x45, INST_TYPE::SOPC2}},
    {"S_TEST_NEQ",  {0x46, INST_TYPE::SOPC2}},
    
    {"S_TESTK_LT",  {0x61, INST_TYPE::SOPCK}},
    {"S_TESTK_LTE",  {0x62, INST_TYPE::SOPCK}},
    {"S_TESTK_EQ",  {0x63, INST_TYPE::SOPCK}},
    {"S_TESTK_GTE",  {0x64, INST_TYPE::SOPCK}},
    {"S_TESTK_GT",  {0x65, INST_TYPE::SOPCK}},
    {"S_TESTK_NEQ",  {0x66, INST_TYPE::SOPCK}},
    
    /// Floating-point VOP2
    // Floating-point Arithmetic VOP2 and VOP3 (MAD)
    {"V_ADD_F32", {0x80, INST_TYPE::VOP2}},
    {"V_SUB_F32", {0x81, INST_TYPE::VOP2}},
    {"V_MAD_F32", {0x82, INST_TYPE::VOP3}},
    {"V_MUL_F32", {0x83, INST_TYPE::VOP2}},
    {"V_DIV_F32", {0x84, INST_TYPE::VOP2}},
    {"V_MIN_F32", {0x85, INST_TYPE::VOP2}},
    {"V_MAX_F32", {0x86, INST_TYPE::VOP2}},
    
    /// Floating-point VOP1
    // Floating-point special VOP1
    {"V_SIN_F32",  {0xB0, INST_TYPE::VOP1}},
    {"V_COS_F32",  {0xB1, INST_TYPE::VOP1}},
    {"V_REC_F32",  {0xB2, INST_TYPE::VOP1}},
    {"V_SQRT_F32", {0xB3, INST_TYPE::VOP1}},
    {"V_EXP_F32", {0xB4, INST_TYPE::VOP1}},
    {"V_LOG_F32", {0xB5, INST_TYPE::VOP1}},
    
    
    {"V_ABS_F32",  {0x8A, INST_TYPE::VOP1}},
    {"V_NEG_F32",  {0x8B, INST_TYPE::VOP1}},
    
    {"V_FLOOR_F32",  {0xA0, INST_TYPE::VOP1}},
    {"V_CEIL_F32",  {0xA1, INST_TYPE::VOP1}},
    {"V_ROUND_F32",  {0xA2, INST_TYPE::VOP1}},
    
    // Floating-point conversions VOP1/SOP1
    //{"V_CVT_F32_I32",  {0x90, INST_TYPE::VOP1}},
    {"V_CVT_I32_F32",  {0x91, INST_TYPE::SOP1}},
    {"V_CVT_U32_F32",  {0x92, INST_TYPE::SOP1}},
    
    {"V_F32_I32_FL",  {0x93, INST_TYPE::SOP1}},
    {"V_F32_I32_CE",  {0x94, INST_TYPE::SOP1}},
    {"V_F32_I32_RO",  {0x95, INST_TYPE::SOP1}},
    
    
    /// Special opcodes
    {"HALT",  {0xF0, INST_TYPE::NONE}},
    
    {"OUTPUT",  {0xFA, INST_TYPE::VOP2}},
    {"SAMPLE",  {0xFB, INST_TYPE::NONE}},
    {"GATHER",  {0xFC, INST_TYPE::NONE}},

};


/*

Control Decode  | OPA  | OPB  | OPC  | OPRES | OPRT  | WB | SCCWB |
                | xx   | xx   |      |  xx   | xxxxx | 0  | 0     |

NOP              | xx   | xx   |      |  xx   | xxxxx | 0  | 0     |

|----  SOP2 ----|
S_ADD_I32       | REGA | REGB | xxxx |  ALU  |  ADD  | 1  | 0     |
S_ADD_U32       | REGA | REGB | xxxx |  ALU  |  ADD  | 1  | 0     |
S_SUB_I32       | REGA | REGB | xxxx |  ALU  |  SUB  | 1  | 0     |
S_SUB_U32       | REGA | REGB | xxxx |  ALU  |  SUB  | 1  | 0     |
S_MIN_I32       | REGA | REGB | xxxx |  ALU  |  MIN  | 1  | 0     |
S_MIN_U32       | REGA | REGB | xxxx |  ALU  |  MIN  | 1  | 0     |
S_MAX_I32       | REGA | REGB | xxxx |  ALU  |  MAX  | 1  | 0     |
S_MAX_U32       | REGA | REGB | xxxx |  ALU  |  MAX  | 1  | 0     |
S_MUL_I32       | REGA | REGB | xxxx |  ALU  |  MUL  | 1  | 0     |
S_LSHL_B32      | REGA | REGB | xxxx |  ALU  |  LSHL | 1  | 0     |
S_LSHR_B32      | REGA | REGB | xxxx |  ALU  |  LSHR | 1  | 0     |
S_ASHR_I32      | REGA | REGB | xxxx |  ALU  |  ASHR | 1  | 0     |
// Bitwise
S_AND_B32       | REGA | REGB | xxxx |  ALU  |  AND  | 1  | 0     |
S_OR_B32        | REGA | REGB | xxxx |  ALU  |  OR   | 1  | 0     |
S_XOR_B32       | REGA | REGB | xxxx |  ALU  |  XOR  | 1  | 0     |


|----  SOP1 ----|
S_ABS_I32       | REGA | xxxx | xxxx |  ALU  |  ABS  | 1  | 0     |
S_NEG_I32       | REGA | xxxx | xxxx |  ALU  |  NEG  | 1  | 0     |
// Bitwise
S_NOT_B32       | REGA | xxxx | xxxx |  ALU  |  NOT  | 1  | 0     |
 
S_MOV_B32       | REGA | xxxx | xxxx |  OPA  |  xxx  | 1  | 0     |

|----  SOPK ----|
S_ADDK_I32      | REGD | SIMM | xxxx |  ALU  |  ADD  | 1  | 0     | D=D+signextent(SIMM16)
S_MULK_I32      | REGD | SIMM | xxxx |  ALU  |  MUL  | 1  | 0     | D=D*signextent(SIMM16)
S_MOVK_I32      | SIMM | xxxx | xxxx |  OPA  |  xxx  | 1  | 0     | D=signextent(SIMM16)
S_LSHLK_B32     | REGD | SIMM | xxxx |  ALU  |  LSHL | 1  | 0     | D=D<<abs(SIMM16)
S_LSHRK_B32     | REGD | SIMM | xxxx |  ALU  |  LSHR | 1  | 0     | D=D>>abs(SIMM16)
 
V_ADDK_F16      | REGD | SIMM | xxxx |  FPU  |  ADD  | 1  | 0     | D=D+F32(FIMM16)
V_MULK_F16      | REGD | SIMM | xxxx |  FPU  |  MUL  | 1  | 0     | D=D*F32(FIMM16)
V_DIVK_F16      | REGD | SIMM | xxxx |  FPU  |  DIV  | 1  | 0     | D=D/F32(FIMM16)
V_MOVK_F16      | SIMM | xxxx | xxxx |  OPA  |  xxx  | 1  | 0     | D=F32(FIMM16)

// Flow control
|---- SOPK/C ---|     0x30      |
JUMP            | xxxx | xxxx | xxxx |  xxx  |  xxx  | 0  | 0     | PC=abs(SIMM16)
 
CALL            | xxxx | xxxx | xxxx |  xxx  |  xxx  | 0  | 0     | stack_pc.push(PC); PC=abs(SIMM16)
RET             | xxxx | xxxx | xxxx |  xxx  |  xxx  | 0  | 0     | PC=stack_pc.pop()
 
// Conditionals
|----  SOP2 ----|     0x40      |
S_TEST_LT        | REGA | REGB | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(A-B); COND=(!scc.zero & scc.overflow)
S_TEST_LTE        | REGA | REGB | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(A-B); COND=(scc.zero | scc.overflow)
S_TEST_EQ        | REGA | REGB | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(A-B); COND=(scc.zero)
S_TEST_GTE        | REGA | REGB | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(A-B); COND=(scc.zero | !scc.overflow)
S_TEST_GT        | REGA | REGB | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(A-B); COND=(!scc.zero & !scc.overflow)
S_TEST_NEQ        | REGA | REGB | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(A-B); COND=(!scc.zero)

|----  SOPK ----|     0x60      |
S_TESTK_LT        | REGD | SIMM | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(D-SIMM16); COND=(!scc.zero & scc.overflow)
S_TESTK_LTE         | REGD | SIMM | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(D-SIMM16); COND=(scc.zero | scc.overflow)
S_TESTK_EQ        | REGD | SIMM | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(D-SIMM16); COND=(scc.zero)
S_TESTK_GTE         | REGD | SIMM | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(D-SIMM16); COND=(scc.zero | !scc.overflow)
S_TESTK_GT        | REGD | SIMM | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(D-SIMM16); COND=(!scc.zero & !scc.overflow)
S_TESTK_NEQ         | REGD | SIMM | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(D-SIMM16); COND=(!scc.zero)


|----  VOP2 ----|     0x80      |
V_ADD_F32       | REGA | REGB | xxxx |  FPU  |  ADD  | 1  | 0     |
V_SUB_F32       | REGA | REGB | xxxx |  FPU  |  SUB  | 1  | 0     |
V_MAD_F32       | REGD | REGA | REGB |  FPU  |  MAD  | 1  | 0     |
V_MUL_F32       | REGA | REGB | xxxx |  FPU  |  MUL  | 1  | 0     |
V_DIV_F32       | REGA | REGB | xxxx |  FPU  |  DIV  | 1  | 0     |
V_MIN_F32       | REGA | REGB | xxxx |  FPU  |  MIN  | 1  | 0     |
V_MAX_F32       | REGA | REGB | xxxx |  FPU  |  MAX  | 1  | 0     |


|----  VOP1 ----|     0xB0      |
V_SIN_F32       | REGA | xxxx | xxxx |  FPU  |  SIN  | 1  | 0     |
V_COS_F32       | REGA | xxxx | xxxx |  FPU  |  COS  | 1  | 0     |
V_REC_F32       | REGA | xxxx | xxxx |  FPU  |  REC  | 1  | 0     |
V_SQRT_F32      | REGA | xxxx | xxxx |  FPU  |  SQRT | 1  | 0     |
V_EXP_F32       | REGA | xxxx | xxxx |  FPU  |  EXP  | 1  | 0     |
V_LOG_F32       | REGA | xxxx | xxxx |  FPU  |  LOG  | 1  | 0     |
 
V_ABS_F32        | REGA | xxxx | xxxx |  FPU  |  ABS  | 1  | 0     |
V_NEG_F32        | REGA | xxxx | xxxx |  FPU  |  NEG  | 1  | 0     |
 
V_FLOOR_F32        | REGA | xxxx | xxxx |  FPU  |  FLR  | 1  | 0     |
V_CEIL_F32        | REGA | xxxx | xxxx |  FPU  |  CEI  | 1  | 0     |
V_ROUND_F32        | REGA | xxxx | xxxx |  FPU  |  ROU  | 1  | 0     |
 
V_CVT_I32_F32   | REGA | xxxx | xxxx |  FPU  | CVTIF | 1  | 0     |
V_CVT_U32_F32   | REGA | xxxx | xxxx |  FPU  | CVTUF | 1  | 0     |
 
V_FLOOR_F32_I32 | REGA | xxxx | xxxx |  FPU  | CVTFI_FL | 1  | 0     |
V_CEIL_F32_I32  | REGA | xxxx | xxxx |  FPU  | CVTFI_CE | 1  | 0     |
V_ROUND_F32_I32 | REGA | xxxx | xxxx |  FPU  | CVTFI_RO | 1  | 0     |


HALT              | xxxx | xxxx | xxxx |  xxx  |  xxx  | 0  | 0     |
 
OUTPUT          | REGD | REGA | REGB |  OPA  |  xxx  | 0  | 0     |
SAMPLE          | xxxx | xxxx | xxxx |  xxx  |  xxx  | 0  | 0     |
GATHER          | xxxx | xxxx | xxxx |  xxx  |  xxx  | 0  | 0     |

*/



///
///  Instruction format decoding
///

constexpr uint32_t L_OPCODE   = 8;
constexpr uint32_t L_COND_DEC = 2;
constexpr uint32_t L_DEST       = 6;
constexpr uint32_t L_SRCA       = 6;
constexpr uint32_t L_SRCB       = 6;
constexpr uint32_t L_SIMM16   = 16;
constexpr uint32_t L_SRCC     = 8;

constexpr uint32_t L_INSTRUCTION = L_OPCODE + L_COND_DEC + L_DEST + L_SIMM16 + L_SRCC;
constexpr uint32_t NUM_OPCODES      = 1 << L_OPCODE;

constexpr uint64_t OPCODE_MASK      = 0xFF00000000000000;
constexpr uint64_t COND_DEC_MASK = 0x00C0000000000000;
constexpr uint64_t DEST_MASK        = 0x003F000000000000;
constexpr uint64_t SRCA_MASK     = 0x00003F0000000000;
constexpr uint64_t SRCB_MASK     = 0x0000003F00000000;
constexpr uint64_t SIMM_MASK     = 0x0000FFFF00000000;
constexpr uint64_t SRCC_MASK     = 0x000000003F000000;

constexpr uint32_t OPCODE_LOC      = __builtin_ctzl(OPCODE_MASK);
constexpr uint32_t COND_DEC_LOC     = __builtin_ctzl(COND_DEC_MASK);
constexpr uint32_t DEST_LOC         = __builtin_ctzl(DEST_MASK);
constexpr uint32_t SRCA_LOC      = __builtin_ctzl(SRCA_MASK);
constexpr uint32_t SRCB_LOC         = __builtin_ctzl(SRCB_MASK);
constexpr uint32_t SRCC_LOC         = __builtin_ctzl(SRCC_MASK);
constexpr uint32_t SIMM_LOC         = __builtin_ctzl(SIMM_MASK);



///
/// Instruction control signals decoding
///

// OPA - OPB - OPC
constexpr uint8_t OP_REGA = 0b000;
constexpr uint8_t OP_REGB = 0b001;
constexpr uint8_t OP_REGC = 0b010;
constexpr uint8_t OP_REGD = 0b011;
constexpr uint8_t OP_SIMM = 0b100;
// OPRES
constexpr uint8_t RES_ALU = 0b00;
constexpr uint8_t RES_FPU = 0b01;
constexpr uint8_t RES_OPA = 0b10;
// OPRT
constexpr uint8_t OPRT_ADD   = 0b00000;
constexpr uint8_t OPRT_SUB   = 0b00001;
constexpr uint8_t OPRT_MUL   = 0b00010;
constexpr uint8_t OPRT_DIV   = 0b00011;
//constexpr uint8_t OPRT_MIN   = 0b00100;
//constexpr uint8_t OPRT_MAX   = 0b00101;
constexpr uint8_t OPRT_AND   = 0b00110;
constexpr uint8_t OPRT_OR    = 0b00111;
constexpr uint8_t OPRT_XOR   = 0b01000;
constexpr uint8_t OPRT_LSHL  = 0b01001;
constexpr uint8_t OPRT_LSHR  = 0b01010;
constexpr uint8_t OPRT_ASHR  = 0b01011;
constexpr uint8_t OPRT_ABS   = 0b01100;
constexpr uint8_t OPRT_NEG   = 0b01101;
constexpr uint8_t OPRT_NOT   = 0b01110;
constexpr uint8_t OPRT_MAD   = 0b01111;
constexpr uint8_t OPRT_SIN   = 0b10000;
constexpr uint8_t OPRT_COS   = 0b10001;
constexpr uint8_t OPRT_SQRT  = 0b10010;
constexpr uint8_t OPRT_REC   = 0b10011;
//constexpr uint8_t OPRT_CVTFI = 0b10100;
constexpr uint8_t OPRT_CVTIF = 0b10100;
constexpr uint8_t OPRT_CVTUF = 0b10101;
constexpr uint8_t OPRT_EXP   = 0b10110;
constexpr uint8_t OPRT_LOG   = 0b10111;

constexpr uint8_t OPRT_IMIN   = 0b10110;
constexpr uint8_t OPRT_IMAX   = 0b10111;
constexpr uint8_t OPRT_UMIN   = 0b11000;
constexpr uint8_t OPRT_UMAX   = 0b11001;

constexpr uint8_t OPRT_CVTFI_FL = 0b11010;
constexpr uint8_t OPRT_CVTFI_CE = 0b11011;
constexpr uint8_t OPRT_CVTFI_RO = 0b11100;

constexpr uint8_t OPRT_FLOOR = 0b11101;
constexpr uint8_t OPRT_CEIL = 0b11110;
constexpr uint8_t OPRT_ROUND = 0b11111;


// COND format
// COND = invert(scc.zero) (ignore/&/|) invert(scc.overflow)
// encoding : 0bXYZW
// X : scc.zero, !scc.zero
// Y : scc.overflow, !scc.overflow
// Z : &, |
// W : scc.zero alone
//S_TEST_LT         |  SCC=(A-B); COND=(!scc.zero & scc.overflow)
//S_TEST_LTE     |  SCC=(A-B); COND=(scc.zero | scc.overflow)
//S_TEST_EQ         |  SCC=(A-B); COND=(scc.zero)
//S_TEST_GTE     |  SCC=(A-B); COND=(scc.zero | !scc.overflow)
//S_TEST_GT         |  SCC=(A-B); COND=(!scc.zero & !scc.overflow)
//S_TEST_NEQ     |  SCC=(A-B); COND=(!scc.zero)
constexpr uint32_t COND_LT  = 0b1000;
constexpr uint32_t COND_LTE = 0b0010;
constexpr uint32_t COND_EQ  = 0b0001;
constexpr uint32_t COND_GTE = 0b0110;
constexpr uint32_t COND_GT  = 0b1100;
constexpr uint32_t COND_NEQ = 0b1001;


constexpr uint32_t OPA_MASK   = 0b111;
constexpr uint32_t OPB_MASK   = 0b111;
constexpr uint32_t OPC_MASK   = 0b111;
constexpr uint32_t OPRES_MASK = 0b11;
constexpr uint32_t OPRT_MASK  = 0b11111;
constexpr uint32_t WB_MASK       = 0b1;
constexpr uint32_t SCCWB_MASK = 0b1;
constexpr uint32_t COND_MASK  = 0b1111;

constexpr uint32_t COND_LOC  = 0;
constexpr uint32_t SCCWB_LOC = COND_LOC  + __builtin_ctz(~COND_MASK);
constexpr uint32_t WB_LOC    = SCCWB_LOC + __builtin_ctz(~SCCWB_MASK);
constexpr uint32_t OPRT_LOC  = WB_LOC    + __builtin_ctz(~WB_MASK);
constexpr uint32_t OPRES_LOC = OPRT_LOC  + __builtin_ctz(~OPRT_MASK);
constexpr uint32_t OPC_LOC   = OPRES_LOC + __builtin_ctz(~OPRES_MASK);
constexpr uint32_t OPB_LOC   = OPC_LOC   + __builtin_ctz(~OPC_MASK);
constexpr uint32_t OPA_LOC   = OPB_LOC   + __builtin_ctz(~OPB_MASK);

constexpr uint32_t GenerateDecodeSignals(uint32_t OPA, uint32_t OPB, uint32_t OPC,
                                         uint32_t OPRES, uint32_t OPRT,
                                         uint32_t WB, uint32_t SCCWB,
                                         uint32_t COND = 0b0000)
{
    return (((OPA & OPA_MASK)       << OPA_LOC) |
            ((OPB & OPB_MASK)       << OPB_LOC) |
            ((OPC & OPC_MASK)       << OPC_LOC) |
            ((OPRES & OPRES_MASK) << OPRES_LOC) |
            ((OPRT & OPRT_MASK)   << OPRT_LOC) |
            ((WB & WB_MASK)       << WB_LOC) |
            ((SCCWB & SCCWB_MASK) << SCCWB_LOC) |
            ((COND & COND_MASK)   << COND_LOC));
}

constexpr std::array<uint64_t, NUM_OPCODES> CreateDecodeTable()
{
    std::array<uint64_t, NUM_OPCODES> decode_table = {};
    
//    Control Decode  | OPA  | OPB  | OPC  | OPRES | OPRT  | WB | SCCWB |
//    NOP                | xx   | xx   |      | xx    | xxxxx | 0  | 0     |
    decode_table[0x00] = GenerateDecodeSignals(0, 0, 0, 0, 0, 0, 0);
//
//    |----  SOP2 ----|
//    S_ADD_I32       | REGA | REGB | xxxx |  ALU  |  ADD  | 1  | 0     |
    decode_table[0x01] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_ALU, OPRT_ADD, 1, 0);
//    S_ADD_U32       | REGA | REGB | xxxx |  ALU  |  ADD  | 1  | 0     |
    decode_table[0x02] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_ALU, OPRT_ADD, 1, 0);
//    S_SUB_I32       | REGA | REGB | xxxx |  ALU  |  SUB  | 1  | 0     |
    decode_table[0x03] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_ALU, OPRT_SUB, 1, 0);
//    S_SUB_U32       | REGA | REGB | xxxx |  ALU  |  SUB  | 1  | 0     |
    decode_table[0x04] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_ALU, OPRT_SUB, 1, 0);
//    S_MIN_I32       | REGA | REGB | xxxx |  ALU  |  MIN  | 1  | 0     |
    decode_table[0x05] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_ALU, OPRT_IMIN, 1, 0);
//    S_MIN_U32       | REGA | REGB | xxxx |  ALU  |  MIN  | 1  | 0     |
    decode_table[0x06] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_ALU, OPRT_UMIN, 1, 0);
//    S_MAX_I32       | REGA | REGB | xxxx |  ALU  |  MAX  | 1  | 0     |
    decode_table[0x07] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_ALU, OPRT_IMAX, 1, 0);
//    S_MAX_U32       | REGA | REGB | xxxx |  ALU  |  MAX  | 1  | 0     |
    decode_table[0x08] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_ALU, OPRT_UMAX, 1, 0);
//    S_MUL_I32       | REGA | REGB | xxxx |  ALU  |  MUL  | 1  | 0     |
    decode_table[0x09] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_ALU, OPRT_MUL, 1, 0);
//    S_LSHL_B32      | REGA | REGB | xxxx |  ALU  |  LSHL | 1  | 0     |
    decode_table[0x0A] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_ALU, OPRT_LSHL, 1, 0);
//    S_LSHR_B32      | REGA | REGB | xxxx |  ALU  |  LSHR | 1  | 0     |
    decode_table[0x0B] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_ALU, OPRT_LSHR, 1, 0);
//    S_ASHR_I32      | REGA | REGB | xxxx |  ALU  |  ASHR | 1  | 0     |
    decode_table[0x0C] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_ALU, OPRT_ASHR, 1, 0);
//    // Bitwise
//    S_AND_B32       | REGA | REGB | xxxx |  ALU  |  AND  | 1  | 0     |
    decode_table[0x0D] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_ALU, OPRT_AND, 1, 0);
//    S_OR_B32        | REGA | REGB | xxxx |  ALU  |  OR   | 1  | 0     |
    decode_table[0x0E] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_ALU, OPRT_OR, 1, 0);
//    S_XOR_B32       | REGA | REGB | xxxx |  ALU  |  XOR  | 1  | 0     |
    decode_table[0x0F] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_ALU, OPRT_XOR, 1, 0);
//
//
//    |----  SOP1 ----|
//    S_ABS_I32       | REGA | xxxx | xxxx |  ALU  |  ABS  | 1  | 0     |
    decode_table[0x10] = GenerateDecodeSignals(OP_REGA, 0, 0, RES_ALU, OPRT_ABS, 1, 0);
//    S_NEG_I32       | REGA | xxxx | xxxx |  ALU  |  NEG  | 1  | 0     |
    decode_table[0x11] = GenerateDecodeSignals(OP_REGA, 0, 0, RES_ALU, OPRT_NEG, 1, 0);
//    // Bitwise
//    S_NOT_B32       | REGA | xxxx | xxxx |  ALU  |  NOT  | 1  | 0     |
    decode_table[0x12] = GenerateDecodeSignals(OP_REGA, 0, 0, RES_ALU, OPRT_NOT, 1, 0);
    
//  S_MOV_B32       | REGA | xxxx | xxxx |  OPA  |  xxx  | 1  | 0     |
    decode_table[0x13] = GenerateDecodeSignals(OP_REGA, 0, 0, RES_OPA, 0, 1, 0);
    
//
//    |----  SOPK ----|
//    S_ADDK_I32      | REGC | SIMM | xxxx |  ALU  |  ADD  | 1  | 0     |
    decode_table[0x20] = GenerateDecodeSignals(OP_REGC, OP_SIMM, 0, RES_ALU, OPRT_ADD, 1, 0);
//    S_MULK_I32      | REGC | SIMM | xxxx |  ALU  |  MUL  | 1  | 0     |
    decode_table[0x21] = GenerateDecodeSignals(OP_REGC, OP_SIMM, 0, RES_ALU, OPRT_MUL, 1, 0);
//    S_MOVK_I32      | SIMM | xxxx | xxxx |  OPA  |  xxx  | 1  | 0     |
    decode_table[0x22] = GenerateDecodeSignals(OP_SIMM, 0, 0, RES_OPA, 0, 1, 0);
//    S_LSHLK_B32     | REGC | SIMM | xxxx |  ALU  |  LSHL | 1  | 0     |
    decode_table[0x23] = GenerateDecodeSignals(OP_REGC, OP_SIMM, 0, RES_ALU, OPRT_LSHL, 1, 0);
//    S_LSHRK_B32     | REGC | SIMM | xxxx |  ALU  |  LSHR | 1  | 0     |
    decode_table[0x24] = GenerateDecodeSignals(OP_REGC, OP_SIMM, 0, RES_ALU, OPRT_LSHR, 1, 0);
    
//    |----  VOPK ----|
//    V_ADDK_F16      | REGC | SIMM | xxxx |  ALU  |  ADD  | 1  | 0     | D=D+F32(FIMM16)
    decode_table[0x26] = GenerateDecodeSignals(OP_REGC, OP_SIMM, 0, RES_FPU, OPRT_ADD, 1, 0);
//    V_MULK_F16      | REGC | SIMM | xxxx |  ALU  |  MUL  | 1  | 0     | D=D*F32(FIMM16)
    decode_table[0x27] = GenerateDecodeSignals(OP_REGC, OP_SIMM, 0, RES_FPU, OPRT_MUL, 1, 0);
//    V_DIVK_F16      | REGC | SIMM | xxxx |  FPU  |  DIV  | 1  | 0     | D=D/F32(FIMM16)
    decode_table[0x28] = GenerateDecodeSignals(OP_REGC, OP_SIMM, 0, RES_FPU, OPRT_DIV, 1, 0);
//    V_MOVK_F16      | SIMM | xxxx | xxxx |  OPA  |  xxx  | 1  | 0     | D=F32(FIMM16)
    decode_table[0x29] = GenerateDecodeSignals(OP_SIMM, 0, 0, RES_OPA, 0, 1, 0);
    
    // Flow control
//  |---- SOPK/C ---|     0x30      |
//  JUMP            | xxxx | xxxx | xxxx |  xxx  |  xxx  | 0  | 0     | PC=abs(SIMM16)
    decode_table[0x31] = GenerateDecodeSignals(0, 0, 0, 0, 0, 0, 0);
//
//
//  |---- SOPBK ----|
//    CALL            | xxxx | xxxx | xxxx |  xxx  |  xxx  | 0  | 0     | stack_pc.push(PC); PC=abs(SIMM16)
    decode_table[0x32] = GenerateDecodeSignals(0, 0, 0, 0, 0, 0, 0);
//    RET             | xxxx | xxxx | xxxx |  xxx  |  xxx  | 0  | 0     | PC=stack_pc.pop()
    decode_table[0x33] = GenerateDecodeSignals(0, 0, 0, 0, 0, 0, 0);
//
//    // Conditionals
//    |----  SOP  ----|     0x40      |
//    S_CMP           | REGA | REGB | xxxx |  ALU  |  SUB  | 0  | 1     |
    decode_table[0x40] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_ALU, OPRT_SUB, 0, 1);
//    S_CMPK          | REGD | SIMM | xxxx |  ALU  |  SUB  | 0  | 1     |
    decode_table[0x60] = GenerateDecodeSignals(OP_REGA, OP_SIMM, 0, RES_ALU, OPRT_SUB, 0, 1);
    
    
//    S_TEST_LT        | REGA | REGB | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(A-B); COND=(!scc.zero & scc.overflow)
    decode_table[0x41] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_ALU, OPRT_SUB, 0, 1, COND_LT);
//    S_TEST_LTE        | REGA | REGB | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(A-B); COND=(scc.zero | scc.overflow)
    decode_table[0x42] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_ALU, OPRT_SUB, 0, 1, COND_LTE);
//    S_TEST_EQ        | REGA | REGB | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(A-B); COND=(scc.zero)
    decode_table[0x43] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_ALU, OPRT_SUB, 0, 1, COND_EQ);
//    S_TEST_GTE        | REGA | REGB | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(A-B); COND=(scc.zero | !scc.overflow)
    decode_table[0x44] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_ALU, OPRT_SUB, 0, 1, COND_GTE);
//    S_TEST_GT        | REGA | REGB | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(A-B); COND=(!scc.zero & !scc.overflow)
    decode_table[0x45] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_ALU, OPRT_SUB, 0, 1, COND_GT);
//    S_TEST_NEQ        | REGA | REGB | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(A-B); COND=(!scc.zero)
    decode_table[0x46] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_ALU, OPRT_SUB, 0, 1, COND_NEQ);
//
//    S_TESTK_LT        | REGD | SIMM | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(D-SIMM16); COND=(!scc.zero & scc.overflow)
    decode_table[0x61] = GenerateDecodeSignals(OP_REGD, OP_SIMM, 0, RES_ALU, OPRT_SUB, 0, 1, COND_LT);
//    S_TESTK_LTE         | REGD | SIMM | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(D-SIMM16); COND=(scc.zero | scc.overflow)
    decode_table[0x62] = GenerateDecodeSignals(OP_REGD, OP_SIMM, 0, RES_ALU, OPRT_SUB, 0, 1, COND_LTE);
//    S_TESTK_EQ        | REGD | SIMM | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(D-SIMM16); COND=(scc.zero)
    decode_table[0x63] = GenerateDecodeSignals(OP_REGD, OP_SIMM, 0, RES_ALU, OPRT_SUB, 0, 1, COND_EQ);
//    S_TESTK_GTE         | REGD | SIMM | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(D-SIMM16); COND=(scc.zero | !scc.overflow)
    decode_table[0x64] = GenerateDecodeSignals(OP_REGD, OP_SIMM, 0, RES_ALU, OPRT_SUB, 0, 1, COND_GTE);
//    S_TESTK_GT        | REGD | SIMM | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(D-SIMM16); COND=(!scc.zero & !scc.overflow)
    decode_table[0x65] = GenerateDecodeSignals(OP_REGD, OP_SIMM, 0, RES_ALU, OPRT_SUB, 0, 1, COND_GT);
//    S_TESTK_NEQ         | REGD | SIMM | xxxx |  ALU  |  SUB  | 0  | 1     |  SCC=(D-SIMM16); COND=(!scc.zero)
    decode_table[0x66] = GenerateDecodeSignals(OP_REGD, OP_SIMM, 0, RES_ALU, OPRT_SUB, 0, 1, COND_NEQ);
//
//    |----  VOP2 ----|     0x80      |
//    V_ADD_F32       | REGA | REGB | xxxx |  FPU  |  ADD  | 1  | 0     |
    decode_table[0x80] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_FPU, OPRT_ADD, 1, 0);
//    V_SUB_F32       | REGA | REGB | xxxx |  FPU  |  SUB  | 1  | 0     |
    decode_table[0x81] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_FPU, OPRT_SUB, 1, 0);
//    V_MAD_F32       | REGA | REGB | REGC |  FPU  |  MAD  | 1  | 0     |
    decode_table[0x82] = GenerateDecodeSignals(OP_REGA, OP_REGB, OP_REGC, RES_FPU, OPRT_MAD, 1, 0); // D=A+B*C
//    V_MUL_F32       | REGA | REGB | xxxx |  FPU  |  MUL  | 1  | 0     |
    decode_table[0x83] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_FPU, OPRT_MUL, 1, 0);
//    V_DIV_F32       | REGA | REGB | xxxx |  FPU  |  DIV  | 1  | 0     |
    decode_table[0x84] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_FPU, OPRT_DIV, 1, 0);
//    V_MIN_F32       | REGA | REGB | xxxx |  FPU  |  MIN  | 1  | 0     |
    decode_table[0x85] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_FPU, OPRT_IMIN, 1, 0);
//    V_MAX_F32       | REGA | REGB | xxxx |  FPU  |  MAX  | 1  | 0     |
    decode_table[0x86] = GenerateDecodeSignals(OP_REGA, OP_REGB, 0, RES_FPU, OPRT_IMAX, 1, 0);
//
//
//    |----  VOP1 ----|     0xB0      |
//    V_SIN_F32       | REGA | xxxx | xxxx |  FPU  |  SIN  | 1  | 0     |
    decode_table[0xB0] = GenerateDecodeSignals(OP_REGA, 0, 0, RES_FPU, OPRT_SIN, 1, 0);
//    V_COS_F32       | REGA | xxxx | xxxx |  FPU  |  COS  | 1  | 0     |
    decode_table[0xB1] = GenerateDecodeSignals(OP_REGA, 0, 0, RES_FPU, OPRT_COS, 1, 0);
//    V_REC_F32       | REGA | xxxx | xxxx |  FPU  |  REC  | 1  | 0     |
    decode_table[0xB2] = GenerateDecodeSignals(OP_REGA, 0, 0, RES_FPU, OPRT_REC, 1, 0);
//    V_SQRT_F32      | REGA | xxxx | xxxx |  FPU  |  SQRT | 1  | 0     |
    decode_table[0xB3] = GenerateDecodeSignals(OP_REGA, 0, 0, RES_FPU, OPRT_SQRT, 1, 0);
//    V_EXP_F32       | REGA | xxxx | xxxx |  FPU  |  SQRT | 1  | 0     |
    decode_table[0xB4] = GenerateDecodeSignals(OP_REGA, 0, 0, RES_FPU, OPRT_EXP, 1, 0);
//    V_LOG_F32       | REGA | xxxx | xxxx |  FPU  |  SQRT | 1  | 0     |
    decode_table[0xB5] = GenerateDecodeSignals(OP_REGA, 0, 0, RES_FPU, OPRT_LOG, 1, 0);
    
    
    
    
//    V_ABS_F32        | REGA | xxxx | xxxx |  FPU  |  ABS  | 1  | 0     |
    decode_table[0x8A] = GenerateDecodeSignals(OP_REGA, 0, 0, RES_FPU, OPRT_ABS, 1, 0);
//    V_NEG_F32        | REGA | xxxx | xxxx |  FPU  |  NEG  | 1  | 0     |
    decode_table[0x8B] = GenerateDecodeSignals(OP_REGA, 0, 0, RES_FPU, OPRT_NEG, 1, 0);
//
//    V_FLOOR_F32        | REGA | xxxx | xxxx |  FPU  |  FLR  | 1  | 0     |
    decode_table[0xA0] = GenerateDecodeSignals(OP_REGA, 0, 0, RES_FPU, OPRT_FLOOR, 1, 0);
//    V_CEIL_F32        | REGA | xxxx | xxxx |  FPU  |  CEI  | 1  | 0     |
    decode_table[0xA1] = GenerateDecodeSignals(OP_REGA, 0, 0, RES_FPU, OPRT_CEIL, 1, 0);
//    V_ROUND_F32        | REGA | xxxx | xxxx |  FPU  |  ROU  | 1  | 0     |
    decode_table[0xA2] = GenerateDecodeSignals(OP_REGA, 0, 0, RES_FPU, OPRT_ROUND, 1, 0);
//
//
//    V_CVT_I32_F32   | REGA | xxxx | xxxx |  FPU  | CVTIF | 1  | 0     |
    decode_table[0x91] = GenerateDecodeSignals(OP_REGA, 0, 0, RES_FPU, OPRT_CVTIF, 1, 0);
//    V_CVT_U32_F32   | REGA | xxxx | xxxx |  FPU  | CVTUF | 1  | 0     |
    decode_table[0x92] = GenerateDecodeSignals(OP_REGA, 0, 0, RES_FPU, OPRT_CVTUF, 1, 0);
    
//    V_FLOOR_F32_I32 | REGA | xxxx | xxxx |  FPU  | CVTFI_FL | 1  | 0     |
    decode_table[0x93] = GenerateDecodeSignals(OP_REGA, 0, 0, RES_FPU, OPRT_CVTFI_FL, 1, 0);
//    V_CEIL_F32_I32  | REGA | xxxx | xxxx |  FPU  | CVTFI_CE | 1  | 0     |
    decode_table[0x94] = GenerateDecodeSignals(OP_REGA, 0, 0, RES_FPU, OPRT_CVTFI_CE, 1, 0);
//    V_ROUND_F32_I32 | REGA | xxxx | xxxx |  FPU  | CVTFI_RO | 1  | 0     |
    decode_table[0x95] = GenerateDecodeSignals(OP_REGA, 0, 0, RES_FPU, OPRT_CVTFI_RO, 1, 0);
//
//    HALT              | xxxx | xxxx | xxxx |  xxx  |  xxx  | 0  | 0     |
    decode_table[0xF0] = GenerateDecodeSignals(0, 0, 0, 0, 0, 0, 0);
//
//    OUTPUT          | REGD | REGA | REGB |  OPA  |  xxx  | 0  | 0     |
    decode_table[0xFA] = GenerateDecodeSignals(OP_REGC, OP_REGA, 0, RES_OPA, 0, 0, 0);
//    SAMPLE          | xxxx | xxxx | xxxx |  xxx  |  xxx  | 0  | 0     |
    decode_table[0xFB] = GenerateDecodeSignals(0, 0, 0, 0, 0, 0, 0);
//    GATHER          | xxxx | xxxx | xxxx |  xxx  |  xxx  | 0  | 0     |
    decode_table[0xFC] = GenerateDecodeSignals(0, 0, 0, 0, 0, 0, 0);
    
    return decode_table;
}

constexpr std::array<uint64_t, NUM_OPCODES> decode_table = CreateDecodeTable();

}


#endif /* isa_h */

