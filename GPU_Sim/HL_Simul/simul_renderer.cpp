

#include <string>
#include <iostream>
#include <cstdint>
#include <thread>

#include "simul_renderer.hpp"

#include "warp_data.hpp"

#include "../Canvas.hpp"

const std::string TITLE = "Lumax Game Engine";
const unsigned int WIDTH = FRAMEBUFFER_WIDTH;
const unsigned int HEIGHT = FRAMEBUFFER_HEIGHT;

Canvas hlcanvas;

void HLSimulRenderer::Init()
{
    hlcanvas = Canvas(TITLE, WIDTH, HEIGHT);
}

void HLSimulRenderer::scene_quad()
{
    // Create warps for rendering our quad
    uint32_t rect_width = 256;
    uint32_t rect_height = 256;
    uint32_t num_quads_width = rect_width / 2;
    uint32_t num_quads_height = rect_height / 2;
    float z = -1.0f;
    float w = 1.0f;
    
    uint8_t warp_thread_idx = 0;
    Warp warp;
    
    uint32_t warp_id = 10;
    WarpMemory warpmem;
    warpmem.warps.push_back(Warp());
    uint8_t warp_idx = 0;
    warpmem.warps[0].warp_id = warp_id;
    
    for (int i = 0; i < num_quads_height; ++i)
    {
        for (int j = 0; j < num_quads_width; ++j)
        {
            Vec2i pos1 = Vec2i(j * 2, i * 2);
            Vec2i pos2 = Vec2i((j * 2) + 1, i * 2);
            Vec2i pos3 = Vec2i(i * 2, (j * 2) + 1);
            Vec2i pos4 = Vec2i((j * 2) + 1, (i * 2) + 1);
            if (warp_thread_idx >= 16)
            {
                ++warp_idx;
                ++warp_id;
                warpmem.warps.push_back(Warp());
                warpmem.warps[warp_idx].warp_id = warp_id;
                warp_thread_idx = 0;
            }
            warpmem.warps[warp_idx].warp_data[warp_thread_idx++] = WarpData{ pos1, z, w };
            warpmem.warps[warp_idx].warp_data[warp_thread_idx++] = WarpData{ pos2, z, w };
            warpmem.warps[warp_idx].warp_data[warp_thread_idx++] = WarpData{ pos3, z, w };
            warpmem.warps[warp_idx].warp_data[warp_thread_idx++] = WarpData{ pos4, z, w };
        }
    }
}

void HLSimulRenderer::Update()
{
    glfwPollEvents();
    hlcanvas.clear(Vec3(0,0,1));
    //ResetHierarchicalZ();
    
    scene_quad();
    
    hlcanvas.update();
}

void HLSimulRenderer::Render()
{
    hlcanvas.render();
}

void HLSimulRenderer::Run()
{
    Update();
    Render();
    
    while (!hlcanvas.shouldClose())
    {
        hlcanvas.update();
        std::this_thread::sleep_for(std::chrono::milliseconds(16)); // ~60 FPS
    }
    
    // 60 FPS loop
//    auto current_time = std::chrono::high_resolution_clock::now();
//    auto start_time = std::chrono::high_resolution_clock::now();
//    auto timer_time = std::chrono::high_resolution_clock::now();
//    const double frame_time = (1.0 / 60.0) * 1000.0;
//    unsigned int fps_count = 0, update_count = 0;
//    std::string title = "Software Renderer";
//    while (!canvas.shouldClose())
//    {
//        current_time = std::chrono::high_resolution_clock::now();
//        if (std::chrono::duration_cast<std::chrono::milliseconds>(current_time - start_time).count() >= frame_time)
//        {
//            Update();
//            ++update_count;
//            Render();
//            ++fps_count;
//            start_time = current_time;
//        }
//        
//        if (std::chrono::duration_cast<std::chrono::milliseconds>(current_time - timer_time).count() >= 1000)
//        {
//            fps_count = 0;
//            update_count = 0;
//            timer_time = current_time;
//        }
//    }
}
