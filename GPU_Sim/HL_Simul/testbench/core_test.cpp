
#include "core_test.hpp"

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <deque>
#include <iostream>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "../top_level.hpp"
#include "../core.hpp"
#include "../writeback.hpp"
#include "../pipelined_sfu.hpp"
#include "../../FPU/pipelined_fpu.hpp"
#include "../../ISA/Assembler.hpp"
#include "../../Special Functions/sfu_hw.hpp"

static bool Report(const std::string& name, bool pass, const std::string& details = "")
{
    std::cout << (pass ? "[PASS] " : "[FAIL] ") << name;
    if (!details.empty())
        std::cout << " (" << details << ")";
    std::cout << std::endl;
    return pass;
}

// Same bits, or both NaN
static bool SameFloat(float a, float b)
{
    return std::bit_cast<uint32_t>(a) == std::bit_cast<uint32_t>(b) || (std::isnan(a) && std::isnan(b));
}

bool Testbench::TestPipelinedFPU()
{
    std::mt19937 rng(1);
    PipelinedFPU pipelined;
    FPU reference;
    
    struct Expected
    {
        bool valid;
        float res;
    };
    std::deque<Expected> expected(FPU_PIPELINE_STAGES, Expected{ false, 0.0f });
    
    int failures = 0;
    const int num_cycles = 2000000;
    for (int cycle = 0; cycle < num_cycles; ++cycle)
    {
        // Output of this cycle: the operation issued FPU_PIPELINE_STAGES cycles ago
        pipelined.Comb();
        Expected e = expected.front();
        expected.pop_front();
        if (pipelined.__output.valid != e.valid ||
            (e.valid && std::bit_cast<uint32_t>(pipelined.__output.res) != std::bit_cast<uint32_t>(e.res)))
            ++failures;
        
        // Half of the operands have close exponents, so that additions cancel and round
        auto RandomFloat = [&]()
        {
            uint32_t bits = rng();
            if (rng() & 1)
                bits = (bits & 0x807FFFFF) | ((120 + rng() % 16) << 23);
            if (rng() % 16 == 0)
                bits &= 0xFF800000; // Zeros, infinities, powers of 2
            return std::bit_cast<float>(bits);
        };
        PipelinedFPU::Input& input = pipelined.__input;
        input.valid = rng() % 4 != 0;
        input.op = (FPU::FPU_OP)(rng() % 8);
        input.convert = (FPU::FPU_CONVERT)(rng() % 6);
        input.rounding_mode = (FPU::FPU_ROUNDING)(rng() % 5);
        input.a = RandomFloat();
        input.b = RandomFloat();
        input.c = RandomFloat();
        
        reference.rounding_mode = input.rounding_mode;
        expected.push_back({ input.valid, reference.Execute(input.a, input.b, input.op, input.c, input.convert) });
        
        pipelined.Simulate(false); // Must hold its state
        pipelined.Simulate(true);
    }
    
    return Report("Pipelined FPU", failures == 0, std::to_string(failures) + " failures in " + std::to_string(num_cycles) + " cycles");
}

bool Testbench::TestPipelinedSFU()
{
    struct Op
    {
        uint8_t oprt;
        SFU_OP op;
    };
    static const Op ops[] =
    {
        { ISA::SFU_OPRT_SIN, SFU_OP::SIN },     { ISA::SFU_OPRT_COS, SFU_OP::COS },
        { ISA::SFU_OPRT_RECIP, SFU_OP::RECIP }, { ISA::SFU_OPRT_RECSQRT, SFU_OP::RECSQRT },
        { ISA::SFU_OPRT_EXP, SFU_OP::EXP2 },    { ISA::SFU_OPRT_LOG, SFU_OP::LOG2 }
    };
    
    struct Expected
    {
        uint8_t warp_idx;
        uint8_t reg_d;
        bool res_wb[NUM_THREADS];
        float res[NUM_THREADS];
        int start_cycle;
    };
    
    std::mt19937 rng(1);
    
    // Random warps against SFU_HW::ExecuteSFU(). Returns the number of warps done, or -1
    auto Run = [&](int num_cycles, bool always_start, bool random_halt, bool check_latency) -> int
    {
        HLSimul::PipelinedSFU sfu;
        std::deque<Expected> expected;
        int num_done = 0;
        for (int cycle = 0; cycle < num_cycles; ++cycle)
        {
            sfu.Comb();
            
            // As the writeback: can only halt a result that is there
            sfu.__input = {};
            sfu.__input.halt = sfu.__output.done && random_halt && rng() % 4 != 0;
            
            if (sfu.__output.done)
            {
                if (expected.empty())
                    return -1;
                const Expected& e = expected.front();
                if (sfu.__output.warp_idx != e.warp_idx || sfu.__output.reg_d != e.reg_d)
                    return -1;
                for (int i = 0; i < NUM_THREADS; ++i)
                {
                    if (sfu.__output.res_wb[i] != e.res_wb[i] || !SameFloat(std::bit_cast<float>(sfu.__output.res[i]), e.res[i]))
                        return -1;
                }
                // Loaded, then the last pass goes through every stage, then the result is gathered
                if (check_latency && cycle - e.start_cycle != SFU_NUM_PASSES + SFU_PIPELINE_STAGES + 1)
                    return -1;
                if (!sfu.__input.halt)
                {
                    expected.pop_front();
                    ++num_done;
                }
            }
            
            sfu.__input.start = sfu.__output.ready && (always_start || rng() % 8 == 0);
            if (sfu.__input.start)
            {
                const Op& op = ops[rng() % 6];
                Expected e = {};
                e.start_cycle = cycle;
                sfu.__input.oprt = op.oprt;
                sfu.__input.wb = rng() % 8 != 0;
                sfu.__input.warp_idx = e.warp_idx = rng() % NUM_WARPS;
                sfu.__input.reg_d = e.reg_d = rng() % NUM_REGS_PER_THREAD;
                for (int i = 0; i < NUM_THREADS; ++i)
                {
                    uint32_t bits = rng();
                    if (rng() & 1)
                        bits = (bits & 0x807FFFFF) | ((115 + rng() % 20) << 23);
                    if (rng() % 16 == 0)
                        bits &= 0xFF800000; // Zeros, infinities, powers of 2
                    sfu.__input.opa[i] = bits;
                    sfu.__input.thread_enable[i] = rng() & 1;
                    e.res_wb[i] = sfu.__input.wb && sfu.__input.thread_enable[i];
                    e.res[i] = SFU_HW::ExecuteSFU(std::bit_cast<float>(bits), op.op);
                }
                expected.push_back(e);
            }
            sfu.Simulate();
        }
        return num_done;
    };
    
    // Full speed: a warp every SFU_NUM_PASSES cycles, without any gap
    const int num_cycles = 400000;
    int full_speed = Run(num_cycles, true, false, true);
    int max_warps = (num_cycles - 1 - (SFU_NUM_PASSES + SFU_PIPELINE_STAGES + 1)) / SFU_NUM_PASSES + 1;
    bool pass = Report("Pipelined SFU, full speed", full_speed == max_warps, std::to_string(full_speed) + " warps in " + std::to_string(num_cycles) + " cycles");
    
    int gaps = Run(num_cycles, false, false, true);
    pass &= Report("Pipelined SFU, random starts", gaps > 0, std::to_string(gaps) + " warps");
    
    int halts = Run(num_cycles, true, true, false);
    pass &= Report("Pipelined SFU, random halts", halts > num_cycles / (2 * SFU_NUM_PASSES), std::to_string(halts) + " warps");
    
    // A halt can now fall on any pass of the next warp
    int gaps_and_halts = Run(num_cycles, false, true, false);
    pass &= Report("Pipelined SFU, random starts and halts", gaps_and_halts > 0, std::to_string(gaps_and_halts) + " warps");
    return pass;
}

// ---- Reference: runs one thread, one instruction at a time, with the host's float operations ----
// Except the special functions: they are approximations, whose accuracy SFU_HW::TestSFUHW() checks

struct ReferenceThread
{
    uint32_t regs[64] = {};
    float color[4] = {};
    bool vcc = false;
    bool written = false;
};

static int32_t ReferenceFloatToInt(float a)
{
    if (std::isnan(a))
        return 0;
    if (a >= 2147483648.0f)
        return INT32_MAX;
    if (a < -2147483648.0f)
        return INT32_MIN;
    return (int32_t)a;
}

static void ReferenceExecute(uint32_t instruction, const std::array<uint32_t, CONSTANT_BUFFER_SIZE>& constants, ReferenceThread& t)
{
    uint8_t opcode = instruction >> 24;
    bool predicated = (instruction >> 23) & 1;
    bool polarity = (instruction >> 22) & 1;
    if (predicated && t.vcc != polarity)
        return;
    
    auto Source = [&](uint32_t field) { return (field & 32) ? constants[field & 31] : t.regs[field & 31]; };
    uint32_t dest = (instruction >> 17) & 31;
    uint32_t& d = t.regs[dest];
    uint32_t a_bits = Source(instruction >> 11);
    float a = std::bit_cast<float>(a_bits);
    float b = std::bit_cast<float>(Source(instruction >> 5));
    float c = std::bit_cast<float>(t.regs[instruction & 31]);
    float df = std::bit_cast<float>(d);
    float k = (float)std::bit_cast<__fp16>((uint16_t)instruction);
    
    auto Set = [&](float value) { d = std::bit_cast<uint32_t>(value); };
    auto Output = [&](float value) { t.color[dest] = value; t.written = true; };
    
    switch (opcode)
    {
        case 0x00: break;
        case 0x81: Set(std::fabs(a)); break;
        case 0x82: Set(-a); break;
        case 0x83: d = a_bits; break;
        case 0x84: Set(std::floor(a)); break;
        case 0x85: Set(std::ceil(a)); break;
        case 0x86: Set(std::round(a)); break;
        case 0x87: d = (uint32_t)ReferenceFloatToInt(a); break;
        case 0x88: Set((float)(int32_t)a_bits); break;
        case 0x8A: Set(SFU_HW::ExecuteSFU(a, SFU_OP::SIN)); break;
        case 0x8B: Set(SFU_HW::ExecuteSFU(a, SFU_OP::COS)); break;
        case 0x8C: Set(SFU_HW::ExecuteSFU(a, SFU_OP::RECIP)); break;
        case 0x8D: Set(SFU_HW::ExecuteSFU(a, SFU_OP::RECSQRT)); break;
        case 0x8E: Set(SFU_HW::ExecuteSFU(a, SFU_OP::EXP2)); break;
        case 0x8F: Set(SFU_HW::ExecuteSFU(a, SFU_OP::LOG2)); break;
        case 0x91: Set(a + b); break;
        case 0x92: Set(a - b); break;
        case 0x93: Set(a * b); break;
        case 0x94: Set(std::fminf(a, b)); break;
        case 0x95: Set(std::fmaxf(a, b)); break;
        case 0x9A: Output(a); break;
        case 0xA1: Set(std::fmaf(a, b, c)); break;
        case 0xA2: Set(std::fmaxf(b, std::fminf(a, c))); break;
        case 0xD1: Set(df + k); break;
        case 0xD3: Set(df * k); break;
        case 0xD4: Set(std::fminf(df, k)); break;
        case 0xD5: Set(std::fmaxf(df, k)); break;
        case 0xDA: Output(k); break;
        case 0xDF: Set(k); break;
        case 0xB1: t.vcc = a < b; break;
        case 0xB2: t.vcc = a <= b; break;
        case 0xB3: t.vcc = a == b; break;
        case 0xB4: t.vcc = a >= b; break;
        case 0xB5: t.vcc = a > b; break;
        case 0xB6: t.vcc = a != b; break;
        case 0xE1: t.vcc = df < k; break;
        case 0xE2: t.vcc = df <= k; break;
        case 0xE3: t.vcc = df == k; break;
        case 0xE4: t.vcc = df >= k; break;
        case 0xE5: t.vcc = df > k; break;
        case 0xE6: t.vcc = df != k; break;
        default: std::cout << "Reference: unknown opcode " << (int)opcode << std::endl; std::abort();
    };
}

static std::vector<Warp> MakeWarps(int num_warps, std::mt19937& rng, bool random_masks)
{
    std::vector<Warp> warps(num_warps);
    for (int w = 0; w < num_warps; ++w)
    {
        warps[w].warp_id = 100 + w;
        warps[w].exec_mask = random_masks ? rng() : 0xFFFF;
        for (int i = 0; i < NUM_THREADS; ++i)
        {
            WarpData& data = warps[w].warp_data[i];
            data.pos = Vec2i(i, w); // Unique, identifies the thread's fragment
            data.z = (float)(rng() % 1000) / 1000.0f;
            data.w = 1.0f + (float)(rng() % 100) / 50.0f;
        }
    }
    return warps;
}

// Runs the program on the core, and compares every fragment to the reference
static bool RunAndCompare(const std::string& program, const std::vector<Warp>& warps, uint64_t& cycles)
{
    auto [instructions, constants] = Assemble(program);
    
    HLSimul::Reset();
    HLSimul::LoadProgram(instructions);
    HLSimul::LoadConstants(constants);
    for (const Warp& warp : warps)
        HLSimul::PushWarp(warp);
    
    const uint64_t max_cycles = 1000 + 100 * (instructions.size() + 1) * warps.size();
    for (cycles = 0; !HLSimul::IsIdle(); ++cycles)
    {
        if (cycles == max_cycles)
        {
            std::cout << "  The core is stuck" << std::endl;
            return false;
        }
        HLSimul::Simulate();
    }
    
    std::map<std::pair<int, int>, Fragment> fragments;
    for (const Fragment& f : HLSimul::GetFragments())
    {
        if (!fragments.insert({ { f.pos.x, f.pos.y }, f }).second)
        {
            std::cout << "  Duplicate fragment" << std::endl;
            return false;
        }
    }
    
    size_t num_expected = 0;
    for (const Warp& warp : warps)
    {
        for (int i = 0; i < NUM_THREADS; ++i)
        {
            if (!((warp.exec_mask >> i) & 1))
                continue;
            
            WarpData data = warp.warp_data[i];
            ReferenceThread t;
            t.regs[0] = data.pos.x;
            t.regs[1] = data.pos.y;
            t.regs[2] = std::bit_cast<uint32_t>(data.z);
            t.regs[3] = std::bit_cast<uint32_t>(data.w);
            for (uint32_t instruction : instructions)
                ReferenceExecute(instruction, constants, t);
            if (!t.written)
                continue;
            
            ++num_expected;
            auto it = fragments.find({ data.pos.x, data.pos.y });
            if (it == fragments.end())
            {
                std::cout << "  Missing fragment, warp " << warp.warp_id << " thread " << i << std::endl;
                return false;
            }
            const Vec4& color = it->second.color;
            float res[4] = { color.x, color.y, color.z, color.w };
            for (int c = 0; c < 4; ++c)
            {
                if (!SameFloat(res[c], t.color[c]) || it->second.z != data.z)
                {
                    std::cout << "  Warp " << warp.warp_id << " thread " << i << " color[" << c << "] = " << res[c]
                              << ", expected " << t.color[c] << std::endl;
                    return false;
                }
            }
        }
    }
    if (fragments.size() != num_expected)
    {
        std::cout << "  " << fragments.size() << " fragments, expected " << num_expected << std::endl;
        return false;
    }
    return true;
}

// Registers must be initialized by the program before use: slots are reused between warps
static std::string RandomProgram(std::mt19937& rng)
{
    const int num_regs = 10;
    static const char* vop1[] = { "V_ABS_F32", "V_NEG_F32", "V_MOV_B32", "V_FLOOR_F32", "V_CEIL_F32", "V_ROUND_F32", "V_CVTFI_F32", "V_CVTIF_F32" };
    static const char* sfu[] = { "V_SIN_F32", "V_COS_F32", "V_RECIP_F32", "V_RECSQRT_F32", "V_EXP_F32", "V_LOG_F32" };
    static const char* vop2[] = { "V_ADD_F32", "V_SUB_F32", "V_MUL_F32", "V_MIN_F32", "V_MAX_F32" };
    static const char* vop3[] = { "V_FMA_F32", "V_CLAMP_F32" };
    static const char* vopk[] = { "V_ADDK_F16", "V_MULK_F16", "V_MINK_F16", "V_MAXK_F16", "V_MOVK_F16" };
    static const char* vopc2[] = { "V_LT_F32", "V_LTE_F32", "V_EQ_F32", "V_GTE_F32", "V_GT_F32", "V_NEQ_F32" };
    static const char* vopck[] = { "V_LTK_F16", "V_LTEK_F16", "V_EQK_F16", "V_GTEK_F16", "V_GTK_F16", "V_NEQK_F16" };
    static const char* immediates[] = { "0.0", "0.5", "1.0", "-2.0", "3.25", "7.0" };
    static const char* constants[] = { "0.0", "-0.0", "1.0", "-1.5", "3.14159274", "1e30", "-1e-40", "inf", "-inf", "nan", "12", "0x80000001" };
    
    std::ostringstream p;
    p << ".constants\n";
    for (int c = 0; c < CONSTANT_BUFFER_SIZE; ++c)
        p << "C" << c << " = " << constants[rng() % 12] << "\n";
    p << ".endconstants\n";
    p << "V_CVTIF_F32 $0 $0\nV_CVTIF_F32 $1 $1\n";
    for (int r = 4; r < num_regs; ++r)
        p << "V_MOVK_F16 $" << r << " " << immediates[rng() % 6] << "\n";
    
    auto Reg = [&]() { return " $" + std::to_string(rng() % num_regs); };
    // Sources A and B can be constants
    auto Src = [&]() { return rng() % 4 == 0 ? " C" + std::to_string(rng() % CONSTANT_BUFFER_SIZE) : Reg(); };
    
    int length = 5 + rng() % 40;
    for (int i = 0; i < length; ++i)
    {
        int type = rng() % 12;
        if (type >= 10) // Comparison
        {
            if (type == 10)
                p << vopc2[rng() % 6] << Src() << Src() << "\n";
            else
                p << vopck[rng() % 6] << Reg() << " " << immediates[rng() % 6] << "\n";
            continue;
        }
        
        static const char* predicates[] = { "", "", "+", "-" };
        p << predicates[rng() % 4];
        if (type < 2)
            p << vop1[rng() % 8] << Reg() << Src();
        else if (type < 5)
            p << sfu[rng() % 6] << Reg() << Src();
        else if (type < 7)
            p << vop2[rng() % 5] << Reg() << Src() << Src();
        else if (type < 8)
            p << vop3[rng() % 2] << Reg() << Src() << Src() << Reg();
        else if (type < 9)
            p << vopk[rng() % 5] << Reg() << " " << immediates[rng() % 6];
        else if (rng() & 1)
            p << "V_OUTPUTK_F16 $" << rng() % 4 << " " << immediates[rng() % 6];
        else
            p << "NOP";
        p << "\n";
    }
    
    // Show every register that fits. Predicated outputs discard some fragments.
    for (int c = 0; c < 4; ++c)
        p << (rng() % 4 == 0 ? "+" : "") << "V_OUTPUT_F32 $" << c << Reg() << "\n";
    return p.str();
}

// The core keeps the SFU's bank busy: the first SFU result is buffered, the second one halts the
// SFU. Programs on the whole core do not reach the halt, the core never blocks a bank that long.
static bool TestWritebackHalt()
{
    HLSimul::Writeback wb;
    bool pass = true;
    
    auto Cycle = [&](bool core_valid, int sfu_warp, bool expect_halt, int expect_sfu_retire)
    {
        wb.__input = {};
        wb.__input.res_core_valid = core_valid;
        wb.__input.res_sfu_valid = sfu_warp >= 0;
        wb.__input.res_sfu_warp_idx = sfu_warp;
        for (int i = 0; i < NUM_THREADS; ++i)
        {
            wb.__input.res_core_wb[i] = wb.__input.res_sfu_wb[i] = true;
            wb.__input.res_sfu[i] = sfu_warp;
        }
        wb.Comb();
        pass &= wb.__output.halt_sfu == expect_halt;
        pass &= wb.__output.sfu_retire_valid == (expect_sfu_retire >= 0);
        if (expect_sfu_retire >= 0)
        {
            pass &= wb.__output.sfu_retire_warp_idx == expect_sfu_retire;
            pass &= wb.__output.write_enable[0][0] && wb.__output.write_data[0][0] == (uint32_t)expect_sfu_retire;
        }
        wb.Simulate();
    };
    
    // Register 0 of warps 0, 4 and 8 is in bank 0
    Cycle(true,   4, false, -1); // Buffered
    Cycle(true,   8, true,  -1); // Buffer full
    Cycle(false,  8, true,   4); // Buffer written
    Cycle(false,  8, false,  8); // Second result written
    Cycle(false, -1, false, -1);
    return Report("Writeback halts the SFU", pass);
}

// Every comparison with NaN, infinities, zeros and denormals, against the C++ operators
static bool TestComparisons()
{
    const float inf = INFINITY, nan = NAN;
    const float values[] = { 0.0f, -0.0f, 1.0f, -1.0f, 1.00000012f, 1e-40f, 2e-40f, -1e-40f, 3e38f, -3e38f, inf, -inf, nan };
    const uint8_t conds[] = { ISA::COND_LT, ISA::COND_LTE, ISA::COND_EQ, ISA::COND_GTE, ISA::COND_GT, ISA::COND_NEQ };
    
    bool pass = true;
    for (float a : values)
    {
        for (float b : values)
        {
            const bool expected[] = { a < b, a <= b, a == b, a >= b, a > b, a != b };
            for (int i = 0; i < 6; ++i)
            {
                const ISA::Decoded& decoded = ISA::decode_table[0xB1 + i]; // V_LT, V_LTE, V_EQ, V_GTE, V_GT, V_NEQ
                pass &= decoded.cond == conds[i] && decoded.vccwb && !decoded.wb && !decoded.is_sfu;
                
                HLSimul::Core core;
                core.__input.start = true;
                core.__input.oprt = decoded.oprt;
                core.__input.res_sel = decoded.res_sel;
                core.__input.vccwb = decoded.vccwb;
                core.__input.cond = decoded.cond;
                core.__input.opa[0] = std::bit_cast<uint32_t>(a);
                core.__input.opb[0] = std::bit_cast<uint32_t>(b);
                core.__input.thread_enable[0] = true;
                for (int c = 0; c < CORE_PIPELINE_CYCLES; ++c)
                {
                    core.Comb();
                    core.Simulate();
                    core.__input.start = false;
                }
                core.Comb();
                pass &= core.__output.res_vccwb[0] && core.__output.cond_res[0] == expected[i];
            }
        }
    }
    return Report("Comparisons", pass);
}

// Bits of each field, and what the assembler accepts
static bool TestAssembler()
{
    bool pass = true;
    auto Expect = [&](const std::string& program, std::vector<uint32_t> expected)
    {
        if (Assemble(program).first != expected)
        {
            pass = false;
            std::cout << "  Wrong encoding: " << program << std::endl;
        }
    };
    
    //                                 opcode        pred         D            A               B              C
    Expect("V_FMA_F32 $1 $2 $3 $4",  { 0xA1u << 24 |              1 << 17 |    2 << 11 |       3 << 5 |       4 });
    Expect("V_FMA_F32 $31 C31 C30 $31", { 0xA1u << 24 |          31 << 17 | (32 | 31) << 11 | (32 | 30) << 5 | 31 });
    Expect("+V_ADD_F32 $1 C0 $3",    { 0x91u << 24 | 3 << 22 |    1 << 17 |   32 << 11 |       3 << 5 });
    Expect("-V_MOV_B32 $31 $31",     { 0x83u << 24 | 2 << 22 |   31 << 17 |   31 << 11 });
    Expect("V_LT_F32 $1 C2",         { 0xB1u << 24 |                           1 << 11 | (32 | 2) << 5 });
    Expect("V_ADDK_F16 $31 -2.0",    { 0xD1u << 24 |             31 << 17 | 0xC000 });
    Expect("V_MOVK_F16 $1 1\nV_MOVK_F16 $1 1.0f\nV_MOVK_F16 $1 0x3C00\nV_MOVK_F16 $1 1e0", std::vector<uint32_t>(4, 0xDFu << 24 | 1 << 17 | 0x3C00));
    Expect("V_MOVK_F16 $1 0x3f",     { 0xDFu << 24 |              1 << 17 | 0x3F });
    // Spaces, tabs, commas and comments
    Expect("\tV_ADD_F32  $1, $2,\t$3 ; note: a comment\r\n\n  ; only a comment\nloop:\n  NOP;x", { 0x91u << 24 | 1 << 17 | 2 << 11 | 3 << 5, 0 });
    pass &= label_map.size() == 1 && label_map.at("loop") == 1;
    
    auto constants = Assemble(".constants\nC0 = 1.5\nC1=-1\nC2 = 0xFFFFFFFF\nC3 = 0x3f ; hex\nC31 = 2\n.endconstants").second;
    pass &= constants[0] == 0x3FC00000 && constants[1] == 0xFFFFFFFF && constants[2] == 0xFFFFFFFF && constants[3] == 0x3F;
    pass &= constants[4] == 0 && constants[31] == 2;
    pass &= label_map.empty();
    return Report("Assembler", pass);
}

bool Testbench::TestCore()
{
    std::mt19937 rng(1);
    uint64_t cycles = 0;
    bool pass = TestAssembler();
    pass &= TestComparisons();
    pass &= TestWritebackHalt();
    
    auto Directed = [&](const std::string& name, const std::string& program, int num_warps, bool random_masks = false)
    {
        bool ok = RunAndCompare(program, MakeWarps(num_warps, rng, random_masks), cycles);
        pass &= Report(name, ok, std::to_string(cycles) + " cycles");
    };
    
    Directed("Warp data",        "V_CVTIF_F32 $4 $0\nV_CVTIF_F32 $5 $1\nV_OUTPUT_F32 $0 $4\nV_OUTPUT_F32 $1 $5\nV_OUTPUT_F32 $2 $2\nV_OUTPUT_F32 $3 $3", NUM_WARPS);
    Directed("Empty program",    "", 3);
    Directed("SFU",              "V_RECIP_F32 $4 $3\nV_EXP_F32 $5 $2\nV_OUTPUT_F32 $0 $4\nV_OUTPUT_F32 $1 $5", 40);
    Directed("Predication",      "V_LTK_F16 $2 0.5\n+V_MOVK_F16 $4 1.0\n-V_MOVK_F16 $4 2.0\nV_OUTPUT_F32 $0 $4\n+V_OUTPUTK_F16 $1 3.0", 40);
    Directed("Exec mask",        "V_OUTPUT_F32 $0 $2", 100, true);
    
    Directed("Clamp",            "V_MOVK_F16 $5 0.75\nV_CLAMP_F32 $4 $2 C0 $5\nV_OUTPUT_F32 $0 $4\nV_OUTPUT_F32 $1 $5\n.constants\nC0 = 0.25\n.endconstants", 40);
    
    // The 32 constants, as operand A and operand B
    std::string all_constants = ".constants\n";
    for (int c = 0; c < CONSTANT_BUFFER_SIZE; ++c)
        all_constants += "C" + std::to_string(c) + " = " + std::to_string(c * c) + ".5\n";
    all_constants += ".endconstants\nV_MOV_B32 $4 $2\nV_MOV_B32 $5 $3\n";
    for (int c = 0; c < CONSTANT_BUFFER_SIZE; ++c)
        all_constants += "V_ADD_F32 $4 $4 C" + std::to_string(c) + "\nV_FMA_F32 $5 C" + std::to_string(c) + " $2 $5\n";
    all_constants += "V_OUTPUT_F32 $0 $4\nV_OUTPUT_F32 $1 $5\nV_OUTPUT_F32 $2 C31";
    Directed("All constants", all_constants, 2 * NUM_WARPS);
    
    // Every register of every warp slot: each one must keep its own value
    std::string all_registers;
    for (int r = 4; r < NUM_REGS_PER_THREAD; ++r)
    {
        std::string reg = " $" + std::to_string(r);
        all_registers += "V_MOV_B32" + reg + " $2\nV_ADDK_F16" + reg + " " + std::to_string(r) + ".0\n";
    }
    for (int r = 5; r < NUM_REGS_PER_THREAD; ++r)
        all_registers += "V_MULK_F16 $4 0.75\nV_ADD_F32 $4 $4 $" + std::to_string(r) + "\n";
    // The launch data must still be there
    all_registers += "V_CVTIF_F32 $5 $0\nV_CVTIF_F32 $6 $1\nV_OUTPUT_F32 $2 $5\nV_OUTPUT_F32 $3 $6\n";
    all_registers += "V_OUTPUT_F32 $0 $4\nV_OUTPUT_F32 $1 $" + std::to_string(NUM_REGS_PER_THREAD - 1);
    Directed("All registers", all_registers, 2 * NUM_WARPS);
    
    int failures = 0;
    const int num_programs = 400;
    uint64_t total_cycles = 0;
    for (int i = 0; i < num_programs && failures < 3; ++i)
    {
        std::string program = RandomProgram(rng);
        if (!RunAndCompare(program, MakeWarps(1 + rng() % 80, rng, rng() & 1), cycles))
        {
            ++failures;
            std::cout << "  in program " << i << std::endl;
        }
        total_cycles += cycles;
    }
    pass &= Report("Random programs", failures == 0, std::to_string(num_programs) + " programs, " + std::to_string(total_cycles) + " cycles");
    return pass;
}
