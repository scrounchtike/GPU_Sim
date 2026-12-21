
#include <bit>
#include <cassert>
#include <cstring>
#include <deque>

#include "Regfile.hpp"
#include "constant_buffer.hpp"
#include "operand_collector.hpp"
#include "oc_controller.hpp"
#include "pipelined_sfu.hpp"
#include "core.hpp"
#include "decode.hpp"
#include "scheduler.hpp"
#include "rop.hpp"
#include "flagregs.hpp"
#include "dispatcher.hpp"
#include "writeback.hpp"

#include "top_level.hpp"

namespace HLSimul
{

static Regfile regfile;
static ConstantBuffer constant_buffer;
static OC_Controller oc_controller;
static Scheduler scheduler;
static Core core;
static FlagRegs flagregs;
static OperandCollector ocs[NUM_OCS];
static ROP rop;
static PipelinedSFU sfu;
static Dispatcher dispatcher;
static Writeback writeback;

// Outside of the core: the source of warps and the destination of fragments
static std::deque<Warp> warp_queue;
static std::vector<Fragment> fragments;

// The wires settle in dependency order: each module's inputs are connected, then its Comb() runs.
// A module whose outputs only depend on its registers runs first, and gets its inputs later.
static void Comb()
{
    // ---- Outputs that only depend on registers ----
    regfile.Comb();
    constant_buffer.Comb();
    core.Comb();
    sfu.Comb();
    for (int oci = 0; oci < NUM_OCS; ++oci)
        ocs[oci].Comb();
    
    // ---- OC Controller: OC read requests -> regfile and constant buffer read ports ----
    for (int oci = 0; oci < NUM_OCS; ++oci)
    {
        const OperandCollector::Output& oc_output = ocs[oci].__output;
        oc_controller.__input.request_read_valid[oci] = oc_output.request_read_valid;
        oc_controller.__input.request_read_constant[oci] = oc_output.request_read_constant;
        oc_controller.__input.request_read_reg[oci] = oc_output.request_read_reg;
        oc_controller.__input.request_read_warp[oci] = oc_output.request_read_warp;
    }
    oc_controller.Comb();
    std::memcpy(regfile.__input.bank_read_enable, oc_controller.__output.bank_read_enable, sizeof(regfile.__input.bank_read_enable));
    std::memcpy(regfile.__input.bank_read_row, oc_controller.__output.bank_read_row, sizeof(regfile.__input.bank_read_row));
    constant_buffer.__input.read_enable = oc_controller.__output.constant_read_enable;
    constant_buffer.__input.read_index = oc_controller.__output.constant_read_index;
    
    // ---- Dispatcher ----
    for (int oci = 0; oci < NUM_OCS; ++oci)
        dispatcher.__input.oc_ready_to_dispatch[oci] = ocs[oci].__output.ready_to_dispatch;
    dispatcher.__input.sfu_ready = sfu.__output.ready;
    dispatcher.Comb();
    
    const OperandCollector::Output& core_oc = ocs[dispatcher.__output.oc_select].__output;
    const OperandCollector::Output& sfu_oc = ocs[SFU_OC].__output;
    
    // ---- Scheduler ----
    for (int oci = 0; oci < NUM_OCS; ++oci)
        scheduler.__input.oc_ready[oci] = ocs[oci].__output.ready_for_new_instruction;
    scheduler.Comb();
    
    // ---- Writeback ----
    writeback.__input.res_core_valid = core.__output.valid;
    writeback.__input.res_core_regd = core.__output.reg_d;
    writeback.__input.res_core_warp_idx = core.__output.warp_idx;
    std::memcpy(writeback.__input.res_core, core.__output.res, sizeof(writeback.__input.res_core));
    std::memcpy(writeback.__input.res_core_wb, core.__output.res_wb, sizeof(writeback.__input.res_core_wb));
    
    writeback.__input.res_sfu_valid = sfu.__output.done;
    writeback.__input.res_sfu_regd = sfu.__output.reg_d;
    writeback.__input.res_sfu_warp_idx = sfu.__output.warp_idx;
    std::memcpy(writeback.__input.res_sfu, sfu.__output.res, sizeof(writeback.__input.res_sfu));
    std::memcpy(writeback.__input.res_sfu_wb, sfu.__output.res_wb, sizeof(writeback.__input.res_sfu_wb));
    
    writeback.__input.load_valid = scheduler.__output.launch_ready && !warp_queue.empty();
    if (writeback.__input.load_valid)
    {
        const Warp& warp = warp_queue.front();
        writeback.__input.load_warp_idx = scheduler.__output.launch_warp_idx;
        writeback.__input.load_regd = warp.reg_warp_write;
        writeback.__input.load_count = warp.thread_data_size;
        for (int i = 0; i < NUM_THREADS; ++i)
        {
            writeback.__input.load_data[0][i] = warp.warp_data[i].pos.x;
            writeback.__input.load_data[1][i] = warp.warp_data[i].pos.y;
            writeback.__input.load_data[2][i] = std::bit_cast<uint32_t>(warp.warp_data[i].z);
            writeback.__input.load_data[3][i] = std::bit_cast<uint32_t>(warp.warp_data[i].w);
        }
    }
    writeback.Comb();
    
    std::memcpy(regfile.__input.write_enable, writeback.__output.write_enable, sizeof(regfile.__input.write_enable));
    std::memcpy(regfile.__input.bank_write_row, writeback.__output.bank_write_row, sizeof(regfile.__input.bank_write_row));
    std::memcpy(regfile.__input.write_data, writeback.__output.write_data, sizeof(regfile.__input.write_data));
    
    scheduler.__input.core_retire_valid = writeback.__output.core_retire_valid;
    scheduler.__input.core_retire_warp_idx = writeback.__output.core_retire_warp_idx;
    scheduler.__input.sfu_retire_valid = writeback.__output.sfu_retire_valid;
    scheduler.__input.sfu_retire_warp_idx = writeback.__output.sfu_retire_warp_idx;
    
    // ---- Warp launch: the slot's registers, flags and fragment data are written together ----
    bool launch = writeback.__output.load_ready;
    scheduler.__input.launch_valid = launch;
    flagregs.__input.launch_valid = launch;
    rop.__input.launch_valid = launch;
    if (launch)
    {
        const Warp& warp = warp_queue.front();
        scheduler.__input.launch_warp_id = warp.warp_id;
        flagregs.__input.launch_warp_idx = scheduler.__output.launch_warp_idx;
        flagregs.__input.launch_exec_mask = warp.exec_mask;
        rop.__input.launch_warp_idx = scheduler.__output.launch_warp_idx;
        for (int i = 0; i < NUM_THREADS; ++i)
        {
            rop.__input.fragpos[i] = warp.warp_data[i].pos;
            rop.__input.fragz[i] = warp.warp_data[i].z;
        }
    }
    
    // ---- FlagRegs ----
    flagregs.__input.read_warp_idx[FLAG_PORT_CORE] = core_oc.warp_idx;
    flagregs.__input.read_predicated[FLAG_PORT_CORE] = core_oc.inst_decoded.predicated;
    flagregs.__input.read_pred_polarity[FLAG_PORT_CORE] = core_oc.inst_decoded.pred_polarity;
    flagregs.__input.read_warp_idx[FLAG_PORT_SFU] = sfu_oc.warp_idx;
    flagregs.__input.read_predicated[FLAG_PORT_SFU] = sfu_oc.inst_decoded.predicated;
    flagregs.__input.read_pred_polarity[FLAG_PORT_SFU] = sfu_oc.inst_decoded.pred_polarity;
    flagregs.__input.write_warp_idx = core.__output.warp_idx;
    std::memcpy(flagregs.__input.write_enable, core.__output.res_vccwb, sizeof(flagregs.__input.write_enable));
    std::memcpy(flagregs.__input.write_vcc, core.__output.cond_res, sizeof(flagregs.__input.write_vcc));
    flagregs.Comb();
    
    // ---- ROP ----
    rop.__input.output_warp_idx = core.__output.warp_idx;
    rop.__input.output_target = core.__output.reg_d;
    std::memcpy(rop.__input.output_enable, core.__output.res_output, sizeof(rop.__input.output_enable));
    std::memcpy(rop.__input.output_data, core.__output.res, sizeof(rop.__input.output_data));
    rop.__input.finish_valid = scheduler.__output.finish_valid;
    rop.__input.finish_warp_idx = scheduler.__output.finish_warp_idx;
    rop.Comb();
    
    // ---- Core inputs ----
    core.__input.start = dispatcher.__output.core_start;
    core.__input.warp_idx = core_oc.warp_idx;
    core.__input.reg_d = core_oc.inst_decoded.reg_d;
    core.__input.oprt = core_oc.inst_decoded.oprt;
    core.__input.res_sel = core_oc.inst_decoded.res_sel;
    core.__input.wb = core_oc.inst_decoded.wb;
    core.__input.vccwb = core_oc.inst_decoded.vcc_wb;
    core.__input.is_output = core_oc.inst_decoded.is_output;
    core.__input.cond = core_oc.inst_decoded.cond;
    std::memcpy(core.__input.opa, core_oc.ops[0], sizeof(core.__input.opa));
    std::memcpy(core.__input.opb, core_oc.ops[1], sizeof(core.__input.opb));
    std::memcpy(core.__input.opc, core_oc.ops[2], sizeof(core.__input.opc));
    std::memcpy(core.__input.thread_enable, flagregs.__output.thread_enable[FLAG_PORT_CORE], sizeof(core.__input.thread_enable));
    
    // ---- SFU inputs ----
    sfu.__input.start = dispatcher.__output.sfu_start;
    sfu.__input.halt = writeback.__output.halt_sfu;
    sfu.__input.warp_idx = sfu_oc.warp_idx;
    sfu.__input.reg_d = sfu_oc.inst_decoded.reg_d;
    sfu.__input.oprt = sfu_oc.inst_decoded.oprt;
    sfu.__input.wb = sfu_oc.inst_decoded.wb;
    std::memcpy(sfu.__input.opa, sfu_oc.ops[0], sizeof(sfu.__input.opa));
    std::memcpy(sfu.__input.thread_enable, flagregs.__output.thread_enable[FLAG_PORT_SFU], sizeof(sfu.__input.thread_enable));
    
    // ---- OC inputs ----
    for (int oci = 0; oci < NUM_OCS; ++oci)
    {
        OperandCollector::Input& oc_input = ocs[oci].__input;
        oc_input.start = scheduler.__output.oc_start && scheduler.__output.oc_target == oci;
        oc_input.instruction = scheduler.__output.instruction;
        oc_input.warp_idx = scheduler.__output.warp_idx;
        oc_input.read_granted = oc_controller.__output.read_granted[oci];
        oc_input.read_bank = oc_controller.__output.read_bank[oci];
        std::memcpy(oc_input.regread, regfile.__output.readdata, sizeof(oc_input.regread));
        oc_input.constread = constant_buffer.__output.readdata;
        oc_input.dispatched = dispatcher.__output.oc_dispatched[oci];
    }
}

void Simulate()
{
    Comb();
    
    // Rising clock edge. The wires have settled, so the order of the modules does not matter.
    regfile.Simulate();
    constant_buffer.Simulate();
    scheduler.Simulate();
    core.Simulate();
    flagregs.Simulate();
    for (int oci = 0; oci < NUM_OCS; ++oci)
        ocs[oci].Simulate();
    rop.Simulate();
    sfu.Simulate();
    writeback.Simulate();
    
    if (writeback.__output.load_ready)
        warp_queue.pop_front();
    for (int i = 0; i < NUM_THREADS; ++i)
    {
        if (rop.__output.frag_valid[i])
            fragments.push_back(rop.__output.frag[i]);
    }
}

void Reset()
{
    regfile.Reset();
    constant_buffer.Reset();
    scheduler.Reset();
    core.Reset();
    flagregs.Reset();
    for (int oci = 0; oci < NUM_OCS; ++oci)
        ocs[oci].Reset();
    rop.Reset();
    sfu.Reset();
    writeback.Reset();
    
    warp_queue.clear();
    fragments.clear();
}

void LoadProgram(const std::vector<uint32_t>& instructions)
{
    assert(IsIdle());
    assert(instructions.size() <= MAX_NUM_INSTRUCTIONS);
    
    InstructionBuffer& inst_buffer = scheduler.__internal.inst_buffer;
    std::copy(instructions.begin(), instructions.end(), inst_buffer.instructions);
    inst_buffer.num_instructions = (uint32_t)instructions.size();
}

void LoadConstants(const std::array<uint32_t, CONSTANT_BUFFER_SIZE>& constants)
{
    assert(IsIdle());
    
    // The host writes one constant per cycle. Nothing else is running.
    constant_buffer.__input = {};
    constant_buffer.__input.write_enable = true;
    for (int i = 0; i < CONSTANT_BUFFER_SIZE; ++i)
    {
        constant_buffer.__input.write_index = i;
        constant_buffer.__input.write_data = constants[i];
        constant_buffer.Simulate();
    }
    constant_buffer.__input.write_enable = false;
}

void PushWarp(const Warp& warp)
{
    assert(warp.thread_data_size <= WARP_MAX_DATA_SIZE);
    warp_queue.push_back(warp);
}

bool IsIdle()
{
    for (int i = 0; i < NUM_WARPS; ++i)
    {
        if (scheduler.__internal.warp_valid[i])
            return false;
    }
    return warp_queue.empty();
}

const std::vector<Fragment>& GetFragments()
{
    return fragments;
}

}
