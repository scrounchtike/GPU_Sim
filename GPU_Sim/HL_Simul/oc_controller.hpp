
#ifndef OC_CONTROLLER_HPP
#define OC_CONTROLLER_HPP

#include <cstdint>

class OC_Controller
{
public:
    
    struct Input
    {
        // From OCs
        bool request_read_valid[NUM_OCS];
        uint8_t request_read_warp[NUM_OCS];
        uint8_t request_read_reg[NUM_OCS];
    }
    __input;
    
    struct Output
    {
        // To OCs
        uint8_t read_valid[NUM_OCS];
        
        
        uint8_t regbank_read[NUM_OCS];
        
        // To Regfile
        uint8_t bank_read_row[REGFILE_NUM_BANKS];
    }
    __output;
    
    struct Internal
    {
        uint8_t regbank_read[NUM_OCS];
    }
    __internal;
    
    void Comb()
    {
        auto ComputeBankAddr = [](uint8_t reg, uint8_t warp, uint8_t& bank, uint8_t& row)
        {
            bank = (reg + warp) & 3;
            row = (warp << 4) | (reg >> 2);
        };
        
//        uint8_t req_banks[NUM_OCS];
//        for (int i = 0; i < NUM_OCS; ++i)
//            req_banks[i] = (__input.request_read_reg[i] + __input.request_read_warp[i]) & 3;
        for (int oci = 0; oci < NUM_OCS; ++oci)
            __output.read_valid[oci] = false;
        
        for (int bi = 0; bi < REGFILE_NUM_BANKS; ++bi)
        {
            for (int oci = 0; oci < NUM_OCS; ++oci)
            {
                if (!__input.request_read_valid[oci])
                    continue;
                uint8_t req_bank, req_row;
                ComputeBankAddr(__input.request_read_reg[oci], __input.request_read_warp[oci], req_bank, req_row);
                
                if (req_bank == bi)
                {
                    __output.read_valid[oci] = true;
                    __internal.regbank_read[oci] = bi;
                    __output.bank_read_row[bi] = req_row;
                    break;
                }
            }
        }
    }
    
    void Simulate()
    {
        std::memcpy(__output.regbank_read, __internal.regbank_read, sizeof(uint8_t) * NUM_OCS);
    }
    
};

#endif // !OC_CONTROLLER_HPP
