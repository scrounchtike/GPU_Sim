

#include <iostream>
#include <thread>
#include <chrono>

#include "SM/register_file.hpp"
#include "SM/operand_collector.hpp"
#include "SM/operand_collector_mgr.hpp"
#include "SM/scheduler.hpp"

#include "HL_Renderer/PrimitiveProcessor.hpp"

#include "Rasterizer/HL_Rasterizer.hpp"
#include "Rasterizer/PipelineConf.hpp"

#include "HL_Renderer/HL_Renderer.hpp"

#include "Special Functions/recip.hpp"
#include "FPU/fpu.hpp"
#include "FPU/fputest.hpp"
#include "Special Functions/remez_poly.hpp"
#include "Special Functions/test_remez_poly.hpp"
#include "Special Functions/sfu_hw.hpp"
#include "Special Functions/test_sfu_hw.hpp"

#include "HL_Simul/top_level.hpp"
#include "HL_Simul/simul_renderer.hpp"

#include "HL_Simul/testbench/oc_test.hpp"

#include "HL_Simul/debug/debug_window.hpp"

#define WIDTH 640
#define HEIGHT 640

static float fxp_to_float(int vi)
{
    int n = ((int)(vi & 0xFFFFFF00) >> 8); // (int) is necessary to force an arithmetic right shift
    int f = (vi & 0x000000FF) >> 0;
    float vf = (float)n + (float)f / 256.0f;
    return vf;
}

int main(int argc, const char * argv[])
{
    // Initialize LUTs
    RECIP::ComputeLUT(24);
    
    SFU::ComputeCoefficients();
    SFU::TestCoefficients();
    SFU_HW::LoadLUTs();
    SFU_HW::TestSFUHW();
    
    //FPUTest();
    
    //DebugWindow::SetupWindow();
    //DebugWindow::Run();
    
    
//    Testbench::TestOC();
    
    //HLSimulRenderer::Init();
    //HLSimulRenderer::Run();
    
    //FPUTest();
    
    //TestRenderer::Init();
    //TestRenderer::Run();
}
