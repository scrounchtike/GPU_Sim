
#include "oc_test.hpp"

#include <bit>
#include <cstring>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "../Regfile.hpp"
#include "../constant_buffer.hpp"
#include "../operand_collector.hpp"
#include "../oc_controller.hpp"
#include "../../ISA/Assembler.hpp"

using namespace HLSimul;

static uint32_t RegisterValue(int warp, int reg, int thread)
{
    return (warp << 16) | (reg << 8) | thread;
}

static uint32_t ConstantValue(int index)
{
    return 0xC0000000 | index;
}

#define CONSTANT(index) (0x100 | (index)) // In expected_regs

struct OCInstruction
{
    std::string assembly;
    uint8_t warp;
    std::vector<uint32_t> expected_regs; // Registers or constants of operands A, B, C
    int expected_cycles; // From receiving the instruction to ready_to_dispatch
};

// Gives instruction i to OC i, all in the same cycle
static bool RunOCs(const std::string& name, const std::vector<OCInstruction>& instructions)
{
    auto regfile = std::make_unique<Regfile>(); // 64KB
    for (int warp = 0; warp < NUM_WARPS; ++warp)
    {
        for (int reg = 0; reg < NUM_REGS_PER_THREAD; ++reg)
        {
            uint8_t bank;
            uint16_t row;
            Regfile::ComputeBankAddr(reg, warp, bank, row);
            for (int i = 0; i < NUM_THREADS; ++i)
                regfile->__internal.banks[bank][row][i] = RegisterValue(warp, reg, i);
        }
    }
    
    ConstantBuffer constant_buffer;
    for (int i = 0; i < CONSTANT_BUFFER_SIZE; ++i)
        constant_buffer.__internal.constants[i] = ConstantValue(i);
    
    OC_Controller oc_controller;
    OperandCollector ocs[NUM_OCS];
    int num_ocs = (int)instructions.size();
    for (int oci = 0; oci < num_ocs; ++oci)
    {
        ocs[oci].__input.start = true;
        ocs[oci].__input.instruction = Assemble(instructions[oci].assembly).first[0];
        ocs[oci].__input.warp_idx = instructions[oci].warp;
        ocs[oci].Simulate();
        ocs[oci].__input.start = false;
    }
    
    // Never dispatched: a ready OC must also hold its operands
    std::vector<int> ready_cycle(num_ocs, -1);
    for (int cycle = 0; cycle < 30; ++cycle)
    {
        regfile->Comb();
        constant_buffer.Comb();
        for (int oci = 0; oci < num_ocs; ++oci)
        {
            const OperandCollector::Output& output = ocs[oci].__output;
            ocs[oci].Comb();
            if (output.ready_to_dispatch && ready_cycle[oci] < 0)
                ready_cycle[oci] = cycle;
            oc_controller.__input.request_read_valid[oci] = output.request_read_valid;
            oc_controller.__input.request_read_constant[oci] = output.request_read_constant;
            oc_controller.__input.request_read_reg[oci] = output.request_read_reg;
            oc_controller.__input.request_read_warp[oci] = output.request_read_warp;
        }
        oc_controller.Comb();
        
        std::memcpy(regfile->__input.bank_read_enable, oc_controller.__output.bank_read_enable, sizeof(regfile->__input.bank_read_enable));
        std::memcpy(regfile->__input.bank_read_row, oc_controller.__output.bank_read_row, sizeof(regfile->__input.bank_read_row));
        constant_buffer.__input.read_enable = oc_controller.__output.constant_read_enable;
        constant_buffer.__input.read_index = oc_controller.__output.constant_read_index;
        for (int oci = 0; oci < num_ocs; ++oci)
        {
            OperandCollector::Input& input = ocs[oci].__input;
            input.read_granted = oc_controller.__output.read_granted[oci];
            input.read_bank = oc_controller.__output.read_bank[oci];
            std::memcpy(input.regread, regfile->__output.readdata, sizeof(input.regread));
            input.constread = constant_buffer.__output.readdata;
        }
        
        regfile->Simulate();
        constant_buffer.Simulate();
        for (int oci = 0; oci < num_ocs; ++oci)
            ocs[oci].Simulate();
    }
    
    bool pass = true;
    std::string cycles;
    for (int oci = 0; oci < num_ocs; ++oci)
    {
        const OCInstruction& inst = instructions[oci];
        cycles += (oci ? ", " : "") + std::to_string(ready_cycle[oci]);
        pass &= ready_cycle[oci] == inst.expected_cycles && ocs[oci].__output.ready_to_dispatch;
        for (size_t op = 0; op < inst.expected_regs.size(); ++op)
        {
            uint32_t reg = inst.expected_regs[op];
            for (int i = 0; i < NUM_THREADS; ++i)
                pass &= ocs[oci].__output.ops[op][i] == ((reg & 0x100) ? ConstantValue(reg & 0xFF) : RegisterValue(inst.warp, reg, i));
        }
    }
    std::cout << (pass ? "[PASS]" : "[FAIL]") << " OC: " << name << " (ready after " << cycles << " cycles)" << std::endl;
    return pass;
}

// The register file banks behave like BRAMs
static bool TestRegfile()
{
    auto regfile = std::make_unique<Regfile>();
    Regfile::Input& input = regfile->__input;
    const int bank = REGFILE_NUM_BANKS - 1;
    bool pass = true;
    
    auto Cycle = [&](bool read, uint32_t expected_thread0, uint32_t expected_thread1)
    {
        input.bank_read_enable[bank] = read;
        regfile->Simulate();
        regfile->Comb();
        pass &= regfile->__output.readdata[bank][0] == expected_thread0 && regfile->__output.readdata[bank][1] == expected_thread1;
    };
    
    input.bank_read_row[bank] = input.bank_write_row[bank] = REGFILE_NUM_ROWS - 1;
    input.write_enable[bank][0] = input.write_enable[bank][1] = true;
    input.write_data[bank][0] = input.write_data[bank][1] = 5;
    Cycle(true, 0, 0);  // Read during write: old data
    input.write_enable[bank][1] = false;
    input.write_data[bank][0] = input.write_data[bank][1] = 6;
    Cycle(true, 5, 5);
    Cycle(false, 5, 5); // Not enabled: holds its value
    Cycle(true, 6, 5);  // Only thread 0 was written the second time
    
    std::cout << (pass ? "[PASS]" : "[FAIL]") << " Regfile" << std::endl;
    return pass;
}

bool Testbench::TestOC()
{
    bool pass = TestRegfile();
    
    // Each OC reads one register per cycle: n registers take n + 1 cycles without conflicts.
    // Registers r and r + 4 of a warp are in the same bank, r and r + 1 are not (with 2 or 4 banks).
    pass &= RunOCs("3 registers", { { "V_FMA_F32 $9 $0 $1 $2", 11, { 0, 1, 2 }, 4 } });
    pass &= RunOCs("3 registers, 1 bank", { { "V_FMA_F32 $9 $0 $4 $8", 11, { 0, 4, 8 }, 4 } });
    pass &= RunOCs("Same register twice",  { { "V_ADD_F32 $0 $5 $5", 3,  { 5, 5 }, 3 } });
    pass &= RunOCs("Register + immediate", { { "V_ADDK_F16 $6 1.0", 3,   { 6 }, 2 } });
    pass &= RunOCs("Immediate only",       { { "V_MOVK_F16 $6 1.0", 3,   {}, 0 } });
    pass &= RunOCs("2 OCs, no conflict",   { { "V_ADD_F32 $0 $0 $1", 0,  { 0, 1 }, 3 },
                                             { "V_ADD_F32 $0 $1 $2", 0,  { 1, 2 }, 3 } });
    // OC 1 loses bank 0 in the first cycle, then stays one bank behind OC 0
    pass &= RunOCs("2 OCs, 1 conflict",    { { "V_ADD_F32 $0 $0 $1", 0,  { 0, 1 }, 3 },
                                             { "V_ADD_F32 $0 $4 $5", 0,  { 4, 5 }, 4 } });
    // The constant buffer is read like one more bank
    pass &= RunOCs("Register + constant",  { { "V_ADD_F32 $0 $5 C31", 3, { 5, CONSTANT(31) }, 3 } });
    pass &= RunOCs("2 constants",          { { "V_FMA_F32 $0 C1 C2 $7", 3, { CONSTANT(1), CONSTANT(2), 7 }, 4 } });
    pass &= RunOCs("Register and constant, no conflict", { { "V_MOV_B32 $0 $0", 0, { 0 }, 2 },
                                             { "V_MOV_B32 $0 C0", 0,  { CONSTANT(0) }, 2 } });
    pass &= RunOCs("2 OCs, 2 constants",   { { "V_MOV_B32 $0 C3", 0,  { CONSTANT(3) }, 2 },
                                             { "V_MOV_B32 $0 C4", 1,  { CONSTANT(4) }, 3 } });
    pass &= RunOCs("5 OCs, 1 bank",        { { "V_MOV_B32 $0 $0", 0,  { 0 }, 2 },
                                             { "V_MOV_B32 $0 $4", 4,  { 4 }, 3 },
                                             { "V_MOV_B32 $0 $8", 8,  { 8 }, 4 },
                                             { "V_MOV_B32 $0 $3", 13, { 3 }, 5 },
                                             { "V_SIN_F32 $0 $1", 15, { 1 }, 6 } });
    return pass;
}
