
#ifndef REGISTER_FILE
#define REGISTER_FILE


#include <cstdint>

// Memory layout
// 2x BRAMs subdivided in 36k x 32b
// 4 Banks of 16kb or 2kB

struct RegisterFile
{
    uint32_t banks[4][512];
    
    struct input_block
    {
        uint32_t bank_read_addr[4];
        uint32_t bank_write_addr[4];
        
        bool bank_write_back[4];
        
        uint32_t bank_write_data[4];
    } _input;
    
    struct output_block
    {
        uint32_t bank_read_result[4];
    } _output;
    
    
    void Comb()
    {
        _output.bank_read_result[0] = banks[0][_input.bank_read_addr[0]];
        _output.bank_read_result[1] = banks[1][_input.bank_read_addr[1]];
        _output.bank_read_result[2] = banks[2][_input.bank_read_addr[2]];
        _output.bank_read_result[3] = banks[3][_input.bank_read_addr[3]];
    }
    
    void Run(uint32_t clock_rising_edge)
    {
        if (clock_rising_edge)
        {
            if (_input.bank_write_back[0])
                banks[0][_input.bank_write_addr[0]] = _input.bank_write_data[0];
            if (_input.bank_write_back[1])
                banks[1][_input.bank_write_addr[1]] = _input.bank_write_data[1];
            if (_input.bank_write_back[2])
                banks[2][_input.bank_write_addr[2]] = _input.bank_write_data[2];
            if (_input.bank_write_back[3])
                banks[3][_input.bank_write_addr[3]] = _input.bank_write_data[3];
        }
    }
};


#endif

