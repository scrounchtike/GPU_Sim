
#include "Regfile.hpp"
#include "operand_collector.hpp"
#include "oc_controller.hpp"
#include "sfu.hpp"
#include "core.hpp"
#include "decode.hpp"
#include "scheduler.hpp"
#include "rop.hpp"
#include "flagregs.hpp"
#include "dispatcher.hpp"
#include "writeback.hpp"

#include "top_level.hpp"

Regfile regfile;
OC_Controller oc_controller;
Scheduler scheduler;
Core core;
FlagRegs flagregs;
OperandCollector ocs[NUM_OCS];
ROP rop;
SFU sfu;
Dispatcher dispatcher;
Writeback writeback;

namespace HLSimul
{

void Simulate()
{
    /*
    // Scheduler
    scheduler.__input.oc_ready = 0;
    scheduler.__input.sfu_oc_ready = 0;
    scheduler.Comb();
    
//    scheduler.__output.instruction;
//    scheduler.__output.warp_id;
//    scheduler.__output.warp_idx;
//    scheduler.__output.oc_start;
//    scheduler.__output.oc_target;
//    scheduler.__output.sfu_oc_target;
    
    // Regfile
    regfile.__input.bank_read_row = 0;
//    regfile.__input.bank_write_row = 0;
//    regfile.__input.write_data = 0;
//    regfile.__input.write_enable = 0;
    
    //regfile.__output.readdata;
    
    // OC Controller
    oc_controller.__input.request_read_reg = 0;
    oc_controller.__input.request_read_valid = 0;
    oc_controller.__input.request_read_warp = 0;
    oc_controller.Comb();
//    oc_controller.__output.read_valid;
//    oc_controller.__output.regbank_read;
//    oc_controller.__output.bank_read_row;
    
    // Operand Collectors
    for (int oci = 0; oci < NUM_OCS; ++oci)
    {
        ocs[oci].__input.instruction = 0;
        ocs[oci].__input.warp_idx = 0;
        ocs[oci].__input.start = 0;
        ocs[oci].__input.regread = 0;
        ocs[oci].__input.read_valid = 0;
        ocs[oci].__input.dispatched = 0;
        ocs[oci].Comb();
        
//        ocs[oci].__output.opa;
//        ocs[oci].__output.opb;
//        ocs[oci].__output.opc;
//        ocs[oci].__output.ready_for_new_instruction;
//        ocs[oci].__output.ready_to_dispatch;
//        ocs[oci].__output.request_read_valid;
//        ocs[oci].__output.request_read_warp;
//        ocs[oci].__output.request_read_reg;
//        ocs[oci].__output.instruction;
//        ocs[oci].__output.warp_idx;
    }
    
    // Core
    core.__input.opcode = 0;
    core.__input.oprt = 0;
    core.__input.res_sel = 0;
    core.__input.wb = 0;
    core.__input.vccwb = 0;
    core.__input.cond = 0;
    
    core.__input.opa = 0;
    core.__input.opb = 0;
    core.__input.opc = 0;
    
//    core.__output.res;
//    core.__output.cond_res;
//    core.__output.res_vccwb;
//    core.__output.res_wb;
    
    // SFU
    sfu.__input.start = 0;
    sfu.__input.oprt = 0;
    sfu.__input.opa = 0;
    
//    sfu.__output.done;
//    sfu.__output.res;
    */
    
    regfile.Simulate();
    oc_controller.Simulate();
    scheduler.Simulate();
    core.Simulate();
    flagregs.Simulate();
    for (int oci = 0; oci < NUM_OCS; ++oci)
        ocs[oci].Simulate();
    rop.Simulate();
    sfu.Simulate();
    dispatcher.Simulate();
    writeback.Simulate();
    
}

}
