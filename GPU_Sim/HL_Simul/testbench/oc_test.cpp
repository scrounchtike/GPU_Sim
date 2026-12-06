
#include "oc_test.hpp"

#include <memory>
#include <algorithm>

#include "../Regfile.hpp"
#include "../operand_collector.hpp"
#include "../oc_controller.hpp"
#include "../../isa/Assembler.hpp"

void Testbench::TestOC()
{
    Regfile regfile;
    OC_Controller oc_controller;
    OperandCollector oc;
    oc.Reset();
    
    uint32_t warp = 11;
    uint32_t data[4][REGFILE_ROW_SIZE];
    for (int i = 0; i < REGFILE_ROW_SIZE; ++i)
    {
        data[0][i] = 0x000 + i;
        data[1][i] = 0x010 + i;
        data[2][i] = 0x100 + i;
        data[3][i] = 0x110 + i;
    }
    
    auto ComputeBankAddr = [](uint8_t reg, uint8_t warp, uint8_t& bank, uint8_t& row)
    {
        bank = (reg + warp) & 3;
        row = (warp << 4) | (reg >> 2);
    };
    for (int i = 0; i < 4; ++i)
    {
        uint8_t bank, row;
        ComputeBankAddr(i, warp, bank, row);
        //regfile.__input.write_data[0];
        regfile.__input.write_enable[bank] = true;
        regfile.__input.bank_write_row[bank] = row;
        std::memcpy(regfile.__input.write_data[bank], data[i], sizeof(uint32_t) * REGFILE_ROW_SIZE);
        regfile.Simulate();
    }
    for (int i = 0; i < 4; ++i)
        regfile.__input.write_enable[i] = false;
    
    uint32_t instruction = 0;
    std::string program = "V_ADD_F32 $0 $3 $1";
    std::pair<std::vector<uint32_t>, std::array<uint32_t, 32>> instructions = Assemble(program);
    instruction = instructions.first[0];
    // 10010001000000000000000100000010
    // 10010001 00000000 00000001 00000010
    
    oc.__input.start = 1;
    oc.__input.instruction = instruction;
    oc.__input.warp_idx = warp;
    oc.Simulate();
    
    while (oc.__output.ready_to_dispatch == 0)
    {
        oc.Comb();
        
        oc.Comb2();
        
        oc_controller.__input.request_read_warp[0] = oc.__output.request_read_warp;
        oc_controller.__input.request_read_reg[0] = oc.__output.request_read_reg;
        oc_controller.__input.request_read_valid[0] = oc.__output.request_read_valid;
        oc_controller.Comb();
        
        oc.__input.read_valid = oc_controller.__output.read_valid[0];
        
        //uint8_t read_bank = oc_controller.__output.regbank_read[0];
        //regfile.__input.bank_read_row[read_bank] = oc_controller.__output.bank_read_row[read_bank];
        regfile.__input.bank_read_row[0] = oc_controller.__output.bank_read_row[0];
        regfile.__input.bank_read_row[1] = oc_controller.__output.bank_read_row[1];
        regfile.__input.bank_read_row[2] = oc_controller.__output.bank_read_row[2];
        regfile.__input.bank_read_row[3] = oc_controller.__output.bank_read_row[3];
        
        uint8_t regread_bank_to_oc_mux = oc_controller.__output.regbank_read[0];
        std::memcpy(oc.__input.regread, regfile.__output.readdata[regread_bank_to_oc_mux], sizeof(uint32_t) * REGFILE_ROW_SIZE);
        
        oc_controller.Simulate();
        oc.Simulate();
        regfile.Simulate();
        //oc.__input.regread;
    }
    
    std::cout << "done" << std::endl;
    
    
}
