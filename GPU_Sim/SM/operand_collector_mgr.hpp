
#ifndef OPERAND_COLLECTOR_MANAGER
#define OPERAND_COLLECTOR_MANAGER

#include <cstdint>

struct OperandCollectorManager
{
    struct input_block
    {
        // From operand collectors
        uint32_t oc_bank_read[4];
        uint32_t oc_reg_read[4];
        bool oc_read_request[4];
        
    } _input;
    
    struct output_block
    {
        // Operand collector muxes
        uint32_t oc_data_sel[4];
        
        // To operand collectors
        bool read_available[4];
        
        // To register file
        uint32_t reg_read_addr[4];
        
    } _output;
    
    
    
    void Comb()
    {
        // Detect and manage bank conflicts
        
        // Bank 0
        //bool oc0_read_bank0 = (_input.oc_bank_read[0] == 0 && _input.oc_read_request[0]);
        int bank_available[4] = { 1,1,1,1 };
        
        // OC0
        uint32_t oc0_bank = _input.oc_bank_read[0];
        bank_available[oc0_bank] = 0;
        _output.read_available[0] = true;
        _output.reg_read_addr[oc0_bank] = _input.oc_reg_read[0];
        
        // OC1
        uint32_t oc1_bank = _input.oc_bank_read[1];
        if (!bank_available[oc1_bank])
        {
            _output.read_available[1] = false;
        }
        else
        {
            _output.read_available[1] = true;
            bank_available[oc1_bank] = 0;
            _output.reg_read_addr[oc1_bank] = _input.oc_reg_read[1];
        }
        
        // OC2
        uint32_t oc2_bank = _input.oc_bank_read[2];
        if (!bank_available[oc2_bank])
        {
            _output.read_available[2] = false;
        }
        else
        {
            _output.read_available[2] = true;
            bank_available[oc2_bank] = 0;
            _output.reg_read_addr[oc2_bank] = _input.oc_reg_read[2];
        }
        
        // OC3
        uint32_t oc3_bank = _input.oc_bank_read[3];
        if (!bank_available[oc3_bank])
        {
            _output.read_available[3] = false;
        }
        else
        {
            _output.read_available[3] = true;
            bank_available[oc3_bank] = 0;
            _output.reg_read_addr[oc3_bank] = _input.oc_reg_read[3];
        }
        
        _output.oc_data_sel[0] = oc0_bank;
        _output.oc_data_sel[1] = oc1_bank;
        _output.oc_data_sel[2] = oc2_bank;
        _output.oc_data_sel[3] = oc3_bank;
        
    }
    
//    void Run(uint32_t clock_rising_edge)
//    {
//        if (clock_rising_edge)
//        {
//            
//        }
//    }
};


#endif
