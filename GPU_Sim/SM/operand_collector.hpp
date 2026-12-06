
#ifndef OPERAND_COLLECTOR
#define OPERAND_COLLECTOR

#include <cstdint>

struct OperandCollector
{
    struct input_block
    {
        // From scheduler
        uint64_t instruction;
        uint32_t warp_id;
        bool scheduler_selected;
        
        // From Operand Collector Manager
        bool data_available;
        
        uint32_t data_from_reg;
        
        // From dispatcher
        bool dispatched;
        
    } _input;
    
    struct internal_block
    {
        uint64_t instruction;
        uint32_t warp_id;
        
        uint32_t opa_bank, opa_reg, opa_present;
        uint32_t opb_bank, opb_reg, opb_present;
        uint32_t opc_bank, opc_reg, opc_present;
        
        bool running;
        uint32_t state;
    } _internal;
    
    struct output_block
    {
        // To scheduler
        bool scheduler_available;
        
        // Dispatch info
        uint32_t operand_a, operand_b, operand_c;
        uint64_t instruction;
        uint32_t warp_id;
        bool dispatch_ready;
        
        // To Operand Collector Manager
        uint32_t bank_read_request;
        uint32_t reg_read_request;
        bool request_valid;
        
        
    } _output;
    
    // Comb signals
    uint32_t opa_bank_ld, opa_reg_ld, opa_present_ld;
    uint32_t opb_bank_ld, opb_reg_ld, opb_present_ld;
    uint32_t opc_bank_ld, opc_reg_ld, opc_present_ld;
    
    // State machine
    uint32_t next_state;
    
    //uint32_t state;
    //bool running = false;
    
    void Comb()
    {
        // operand gathering signals
        //opa_bank_ld = GetBankOP(...);
        
        if (_internal.state == 0 && _internal.running) // Gather OPA
        {
            // Ask for OPA
            _output.request_valid = true;
            _output.bank_read_request = _internal.opa_bank;
            _output.reg_read_request = _internal.opa_reg;
        }
        else if (_internal.state == 1 && _internal.running) // Gather OPB
        {
            // Ask for OPB
            _output.request_valid = true;
            _output.bank_read_request = _internal.opb_bank;
            _output.reg_read_request = _internal.opb_reg;
        }
        else if (_internal.state == 2 && _internal.running) // Gather OPC
        {
            // Ask for OPC
            _output.request_valid = true;
            _output.bank_read_request = _internal.opc_bank;
            _output.reg_read_request = _internal.opc_reg;
        }
//        else if (_internal.state == 3 && _internal.running) // Dispatch ready
//        {
//            //_output.dispatch_ready = 1;
//        }
        else
        {
            next_state = _internal.state; // Default to current state
            _output.request_valid = false;
        }
        
        _output.dispatch_ready = (_internal.state == 3 && _internal.running);
        _output.scheduler_available = !_internal.running;
    }
    
    void Run(uint32_t clock_rising_edge)
    {
        if (clock_rising_edge)
        {
            if (_input.scheduler_selected)
            {
                _internal.instruction = _input.instruction;
                _internal.warp_id = _input.warp_id;
                _internal.running = true;
                
                _internal.opa_bank = opa_bank_ld;
                _internal.opa_reg = opa_reg_ld;
                _internal.opa_present = opa_present_ld;
                _internal.opb_bank = opb_bank_ld;
                _internal.opb_reg = opb_reg_ld;
                _internal.opb_present = opb_present_ld;
                _internal.opc_bank = opc_bank_ld;
                _internal.opc_reg = opc_reg_ld;
                _internal.opc_present = opc_present_ld;
                
                if (opa_present_ld)
                    _internal.state = 0; // Start at gather opa
                else
                    _internal.state = 3; // Straight to dispath
            }
            else
            {
                //_internal.state = next_state;
                if (_internal.running)
                {
                    
                    
                    if (_internal.state == 0)
                    {
                        
                    }
                }
                
                _internal.running = _internal.running & !_input.dispatched;
                
            }
        }
    }
};


#endif
