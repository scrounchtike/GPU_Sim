
#ifndef OC_CONTROLLER_HPP
#define OC_CONTROLLER_HPP

#include <cstdint>

#include "params.hpp"
#include "Regfile.hpp"

namespace HLSimul
{

// Decides which registers and constants are read: one read per register file bank, and one from the
// constant buffer, per cycle. The constant buffer is arbitrated like one more bank. On a conflict the lowest OC wins, the others ask again.
// Purely combinational: no __internal.
class OC_Controller
{
public:
    
    struct Input
    {
        // From OCs: the next register or constant each OC wants to read
        bool request_read_valid[NUM_OCS];
        bool request_read_constant[NUM_OCS]; // request_read_reg is a constant
        uint8_t request_read_reg[NUM_OCS];
        uint8_t request_read_warp[NUM_OCS];
    }
    __input = {};
    
    struct Output
    {
        // To OCs: the operand will be on readdata[read_bank], or on the constant buffer's
        // readdata, in the next cycle
        bool read_granted[NUM_OCS];
        uint8_t read_bank[NUM_OCS];
        
        // To Regfile
        bool bank_read_enable[REGFILE_NUM_BANKS];
        uint16_t bank_read_row[REGFILE_NUM_BANKS];
        
        // To ConstantBuffer
        bool constant_read_enable;
        uint8_t constant_read_index;
    }
    __output = {};
    
    void Comb()
    {
        __output = {};
        
        for (int oci = 0; oci < NUM_OCS; ++oci)
        {
            if (!__input.request_read_valid[oci])
                continue;
            
            if (__input.request_read_constant[oci])
            {
                if (!__output.constant_read_enable)
                {
                    __output.constant_read_enable = true;
                    __output.constant_read_index = __input.request_read_reg[oci];
                    __output.read_granted[oci] = true;
                }
                continue;
            }
            
            uint8_t bank;
            uint16_t row;
            Regfile::ComputeBankAddr(__input.request_read_reg[oci], __input.request_read_warp[oci], bank, row);
            
            if (__output.bank_read_enable[bank])
                continue;
            
            __output.bank_read_enable[bank] = true;
            __output.bank_read_row[bank] = row;
            __output.read_granted[oci] = true;
            __output.read_bank[oci] = bank;
        }
    }
};

}

#endif // !OC_CONTROLLER_HPP
