
#ifndef DISPATCHER_HPP
#define DISPATCHER_HPP


class Dispatcher
{
public:
    
    struct Input
    {
        // From OCs
        bool oc_ready_to_dispatch[NUM_OCS];
        // From SFU
        bool sfu_ready;
    }
    __input;
    
    struct Output
    {
        // To OCs
        bool oc_dispatched[NUM_OCS];
        // To Core input muxes
        uint8_t oc_select;
        // To SFU to accept new instruction
        bool sfu_start;
    }
    __output;
    
    void Comb()
    {
        if (__input.sfu_ready && __input.oc_ready_to_dispatch[NUM_OCS-1])
        {
            // Dispatch SFU instruction
            __output.oc_dispatched[NUM_OCS-1] = true;
            __output.sfu_start = true;
        }
        
        for (int i = 0; i < NUM_OCS-1; ++i)
        {
            if (__input.oc_ready_to_dispatch[i])
            {
                __output.oc_dispatched[i] = true;
                __output.oc_select = i;
                break;
            }
        }
    }
    
    void Simulate()
    {
        
    }
};


#endif // !DISPATCHER_HPP
