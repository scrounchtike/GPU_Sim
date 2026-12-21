
#include "test_rast_shader.hpp"

#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iostream>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "../HL_Renderer/tex_morton.hpp"

#include "../Cache/HL_L1cache.hpp"


Cache::HL_L1cache l1cache;
uint32_t tex_offset_addr = 26032;

//std::set<uint32_t> fragpos_samples_inflight;


//#include "../TMU_HL.hpp"
//#include "../TMU_Mem_HL.hpp"

struct QuadSampleInfo
{
    uint32_t uuid;
//    Vec2i frag_pos[4];
    Vec2i quad_pos;
    float depths[4];
    float invwints[4];
    float pvars_quad[4][MAX_PVARS];
    
    float u[4];
    float v[4];
    
    uint8_t coverage_mask;
};
std::vector<QuadSampleInfo> quad_samples_in_flight;

int texwidth, texheight, bpp;
unsigned char* texture_data_stb;
uint32_t* texture_data;

//TMU_HL tmu_sim;
//TMU_MEM_SIM::TMU_MEM_HL tmu_mem_sim;


void load_tex(std::string filename)
{
//    std::cout << TexMorton::GetMortonIndex(0, 0) << std::endl;
//    std::cout << TexMorton::GetMortonIndex(1, 0) << std::endl;
//    std::cout << TexMorton::GetMortonIndex(2, 0) << std::endl;
//    std::cout << TexMorton::GetMortonIndex(3, 0) << std::endl;
//
//    std::cout << TexMorton::GetMortonIndex(0, 1) << std::endl;
//    std::cout << TexMorton::GetMortonIndex(1, 1) << std::endl;
//    std::cout << TexMorton::GetMortonIndex(2, 1) << std::endl;
//    std::cout << TexMorton::GetMortonIndex(3, 1) << std::endl;
    
    texture_data_stb = stbi_load(filename.c_str(), &texwidth, &texheight, &bpp, STBI_rgb_alpha);
    if (texture_data_stb == nullptr) {
        std::cerr << "Error: Could not load PNG image in LoadTexturePNG : " << filename << std::endl;
        return;
    }
    
    // Fix the endianness because STB is a bad, bad, bad library
    // returning an array of char* is just asking for trouble
    uint32_t* texture_data_line = (uint32_t*)malloc(texwidth * texheight * sizeof(uint32_t));
    for (int i = 0; i < texheight*texwidth; ++i)
    {
        // format is RGBA
        // Even though it writes 4 bytes (RGBA), bpp is still set to 3
        // This is so dumb
        uint32_t index_bpp = i * 4;
        uint8_t comp0 = *(texture_data_stb + index_bpp + 0); // R
        uint8_t comp1 = *(texture_data_stb + index_bpp + 1); // G
        uint8_t comp2 = *(texture_data_stb + index_bpp + 2); // B
        uint8_t comp3 = *(texture_data_stb + index_bpp + 3); // A
        
        *(texture_data_line + i) = (comp0 << 24) | (comp1 << 16) | (comp2 << 8) | (comp3 << 0);
    }
    texture_data = texture_data_line;
    
    // Apply morton code to texture
    uint32_t padded_width  = TexMorton::NextPowerOfTwo(texwidth);  // 512
    uint32_t padded_height = TexMorton::NextPowerOfTwo(texheight); // 512
    uint32_t* texture_data_morton = (uint32_t*)malloc(padded_width * padded_height * sizeof(uint32_t));
    //std::fill_with_0(texture_data_morton, texture_data_morton + (padded_width * padded_height), 0);
    for (uint32_t y = 0; y < (uint32_t)texheight; ++y) // Up to 500
    {
        for (uint32_t x = 0; x < (uint32_t)texwidth; ++x) // Up to 500
        {
            // 2. Read from tightly packed 500-wide source array
            uint32_t linear_index = y * texwidth + x;
            uint32_t index_bpp = linear_index * 4;
            
            uint8_t comp0 = *(texture_data_stb + index_bpp + 0);
            uint8_t comp1 = *(texture_data_stb + index_bpp + 1);
            uint8_t comp2 = *(texture_data_stb + index_bpp + 2);
            uint8_t comp3 = *(texture_data_stb + index_bpp + 3);
            
            uint32_t rgba_pixel = (comp0 << 24) | (comp1 << 16) | (comp2 << 8) | (comp3 << 0);
            
            // 3. Morton index is calculated naturally
            uint32_t morton_index = TexMorton::GetMortonIndex(x, y);
            
            // 4. Write to the padded array
            *(texture_data_morton + morton_index) = rgba_pixel;
        }
    }
    texture_data = texture_data_morton;
    
    std::memcpy(Cache::simulram.ram + tex_offset_addr, texture_data, texwidth * texheight * sizeof(uint32_t));
    
    
    // Create our 2x2 tile format (Z-encoding for every 2x2 pixels)
    
//    texture_data = (uint32_t*)malloc(texwidth * texheight * sizeof(uint32_t));
//    uint32_t col_idx = 0;
//    for (int y = 0; y < (texheight/2); ++y)
//    {
//        for (int x = 0; x < (texwidth/2); ++x)
//        {
//            uint32_t tile_pos = x*2 + y*2 * texwidth;
//
//            uint32_t color0 = *(texture_data_line + tile_pos);
//            uint32_t color1 = *(texture_data_line + tile_pos + 1);
//            uint32_t color2 = *(texture_data_line + tile_pos + texwidth);
//            uint32_t color3 = *(texture_data_line + tile_pos + texwidth + 1);
//
//            *(texture_data + col_idx + 0) = color0;
//            *(texture_data + col_idx + 1) = color1;
//            *(texture_data + col_idx + 2) = color2;
//            *(texture_data + col_idx + 3) = color3;
//            col_idx += 4;
//        }
//    }
    
//    tmu_sim.sampler.tex_width = texwidth;
//    tmu_sim.sampler.tex_height = texheight;
//    tmu_sim.sampler.mip_min_filter = NEAREST;
//    tmu_sim.sampler.min_filter = LINEAR;
//    tmu_sim.sampler.mag_filter = LINEAR;
//    tmu_sim.sampler.border_color = 0x808080FF;
//
//    tmu_sim.sampler.texture_wrap = REPEAT;
//
//    tmu_sim.sampler.num_mip_levels = 0;
//    tmu_sim.sampler.tex_addrs[0] = texture_data;
    
//
//    tmu_mem_sim.sampler.tex_width = texwidth;
//    tmu_mem_sim.sampler.tex_height = texheight;
//    tmu_mem_sim.sampler.mip_min_filter = NEAREST;
//    tmu_mem_sim.sampler.min_filter = LINEAR;
//    tmu_mem_sim.sampler.mag_filter = LINEAR;
//    tmu_mem_sim.sampler.border_color = 0x808080FF;
//
//    tmu_mem_sim.sampler.texture_wrap = REPEAT;
//
//    tmu_mem_sim.sampler.num_mip_levels = 0;
//    tmu_mem_sim.sampler.tex_addrs[0] = texture_data;
}


void StartShading()
{
    quad_samples_in_flight.clear();
    //tmu_mem_sim.sample_queries.clear();
    
    l1cache.ResetAnalytics();
    
    //fragpos_samples_inflight.clear();
}

void FinishShading()
{
    // Make sure the sampling from cache is done
    while (l1cache.hasOutstanding())
        l1cache.tick(false);
    
//    if (!fragpos_samples_inflight.empty())
//    {
//        assert(false); // Some cache reads have not returned
//    }
}

void DisplayCacheAnalytics()
{
#define DISPLAY_CACHE_ANALYTICS 1
#if DISPLAY_CACHE_ANALYTICS
    static uint32_t frame_counter = 0;
    
    static float avg_hitrate = 0;
    float hitrate = (float)l1cache.cache_analytics.num_hits / (float)l1cache.cache_analytics.num_requests;
    avg_hitrate += hitrate;
    
    static float avg_stalledrate = 0;
    float stalledrate = (float)l1cache.cache_analytics.total_stalled_ticks / (float)l1cache.cache_analytics.total_ticks;
    avg_stalledrate += stalledrate;
    
    static float avg_mshr_utilization[4] = { 0,0,0,0 };
    float mshr_inuse_ticks[4] =
    {
        (float)l1cache.cache_analytics.mshr_inuse_ticks[0] / (float)l1cache.cache_analytics.total_ticks,
        (float)l1cache.cache_analytics.mshr_inuse_ticks[1] / (float)l1cache.cache_analytics.total_ticks,
        (float)l1cache.cache_analytics.mshr_inuse_ticks[2] / (float)l1cache.cache_analytics.total_ticks,
        (float)l1cache.cache_analytics.mshr_inuse_ticks[3] / (float)l1cache.cache_analytics.total_ticks
    };
    avg_mshr_utilization[0] += mshr_inuse_ticks[0];
    avg_mshr_utilization[1] += mshr_inuse_ticks[1];
    avg_mshr_utilization[2] += mshr_inuse_ticks[2];
    avg_mshr_utilization[3] += mshr_inuse_ticks[3];
    
    if (++frame_counter % 60 == 0)
    {
        std::cout << "Hitrate = " << (avg_hitrate/60.0f)*100 << "%" << std::endl;
        std::cout << "Stalled Rate = " << (avg_stalledrate/60.0f)*100 << "%" << std::endl;
        std::cout << "-----------" << std::endl;
        std::cout << "MSHR[0] usage = " << (avg_mshr_utilization[0]/60.0f)*100 << "%" << std::endl;
        std::cout << "MSHR[1] usage = " << (avg_mshr_utilization[1]/60.0f)*100 << "%" << std::endl;
        std::cout << "MSHR[2] usage = " << (avg_mshr_utilization[2]/60.0f)*100 << "%" << std::endl;
        std::cout << "MSHR[3] usage = " << (avg_mshr_utilization[3]/60.0f)*100 << "%" << std::endl;
        std::cout << std::endl;
        
        avg_hitrate = 0;
        avg_stalledrate = 0;
        std::memset(avg_mshr_utilization, 0, sizeof(avg_mshr_utilization));
    }
#endif // DISPLAY_CACHE_ANALYTICS
}


void ShadeWhiteColor(Canvas& canvas, Vec2i quad_pos, uint8_t coverage_mask, uint32_t depths_f18[4], float invwints[4], float wints[4], float pvars[4][MAX_PVARS])
{
    Vec2i frag_pos0 = quad_pos+Vec2i(0,0);
    Vec2i frag_pos1 = quad_pos+Vec2i(1,0);
    Vec2i frag_pos2 = quad_pos+Vec2i(0,1);
    Vec2i frag_pos3 = quad_pos+Vec2i(1,1);
    
    Vec3i frag_color = Vec3i(255, 255, 255);
    
    if (coverage_mask & 0x1)
    {
        canvas.draw(frag_pos0.x, frag_pos0.y, frag_color);
    }
    if (coverage_mask & 0x2)
    {
        canvas.draw(frag_pos1.x, frag_pos1.y, frag_color);
    }
    if (coverage_mask & 0x4)
    {
        canvas.draw(frag_pos2.x, frag_pos2.y, frag_color);
    }
    if (coverage_mask & 0x8)
    {
        canvas.draw(frag_pos3.x, frag_pos3.y, frag_color);
    }
}

void ShadeTextureCallback(Canvas& canvas, Vec2i frag_pos, uint32_t frag_color)
{
    // Remove fragpos from the in-flight set
    //uint32_t frag_pos_num = (frag_pos.y * canvas.width + frag_pos.x);
//    if (frag_pos_num == 209)
//    {
//        std::cout << std::endl;
//    }
    //assert(frag_pos_num != 209);
    //fragpos_samples_inflight.erase(frag_pos_num);
    canvas.draw(frag_pos.x, frag_pos.y, frag_color);
}

void ShadeTexture(Canvas& canvas, Vec2i quad_pos, uint8_t coverage_mask, uint32_t depths_f18[4], int32_t invwints[4], float pvars[4][MAX_PVARS])
{
//    Vec2i frag_pos0 = quad_pos+Vec2i(0,0);
//    Vec2i frag_pos1 = quad_pos+Vec2i(1,0);
//    Vec2i frag_pos2 = quad_pos+Vec2i(0,1);
//    Vec2i frag_pos3 = quad_pos+Vec2i(1,1);
    
    //Vec3i frag_color = Vec3i(255, 255, 255);
    
    struct TexUnit
    {
        float u[4];
        float v[4];
        uint32_t sampled_res[4]; // Technically would be in registers of thread upon thread return to the core
    };
    TexUnit tex_unit;
    
//    auto ComputeAddr = [&](uint32_t tex_x, uint32_t tex_y, uint8_t mip_level)->uint32_t
//    {
//        // Sanity check
//        assert(tex_x < texwidth);
//        assert(tex_y < texheight);
//
//        // Convert our tex_x and tex_y coords into our texture image formatting of 2x2 tiles
//        uint32_t tile_x = tex_x >> 1;
//        uint32_t tile_y = tex_y >> 1;
//
//        uint32_t tile_y_pos = tile_y << (30 - __builtin_clz(texwidth >> mip_level)); // Equivalent to 31-clz(texwidth>>1)
//        uint32_t tile_idx = tile_y_pos | tile_x;
//
//        uint32_t sub_x = tex_x & 1;
//        uint32_t sub_y = tex_y & 1;
//
//        uint32_t address = (tile_idx << 2) + (sub_y << 1) + sub_x;
//        return address;
//    };
    
    auto Sample = [&](float u, float v, const std::function<void(uint32_t)>& callback)//->uint32_t
    {
        uint32_t s = (uint32_t)(u*(float)texwidth);
        uint32_t t = (uint32_t)(v*(float)texheight);
        if (s >= texwidth) s = texwidth-1;
        if (t >= texheight) t = texheight-1;
        
        //uint32_t sample_loc = s + t * texwidth;
        uint32_t sample_loc = TexMorton::GetMortonIndex(s, t);
        
        //uint32_t sample_loc = ComputeAddr(s, t, 1);
        //return texture_data[sample_loc];
        //return Cache::simulram.ram[tex_offset_addr + sample_loc];
        
        uint32_t address = tex_offset_addr + sample_loc;
        
        //uint32_t data;
        uint8_t mshr_set_stalled = -1;
        bool nstall = l1cache.Read(address, callback, mshr_set_stalled);
        //assert(nstall);
        if (!nstall) // stalled
        {
            // Wait (Stall) until MSHR set is free for our request
            while (!l1cache.isMSHRFree(mshr_set_stalled))
                l1cache.tick(true);
            nstall = l1cache.Read(address, callback, mshr_set_stalled);
            assert(nstall);
        }
        
        // Redo until its a hit
//        if (!l1cache.last_read_hit)
//        {
//            uint32_t mshr_set_id = (address >> WORDID_NBITS) & MSHR_SET_MASK;
//            while (!l1cache.isMSHRFree(mshr_set_id))
//                l1cache.tick();
//        }
        //return data;
    };
    
    auto FragShaderPass1 = [&](uint8_t index, Vec2i frag_pos, uint32_t depth, int32_t invwint, float pvars[MAX_PVARS])//->uint32_t
    {
        float invwintf = fxp24_to_float2(invwint);
        float wintf = 1.0f / invwintf;
        
        // This shader expects uv (attributes 0 and 1) in INTERP_MODE::PERSPECTIVE
        // A LINEAR or FLAT attribute would be used directly, without * wintf
        Vec2 uv = Vec2(pvars[0]*wintf, pvars[1]*wintf);
        //Vec2 uv = Vec2(pvars[0], pvars[1]);
        tex_unit.u[index] = uv.x;
        tex_unit.v[index] = uv.y;
        
        auto preloadedCallback = [&canvas, frag_pos](uint32_t frag_color)
        {
            ShadeTextureCallback(canvas, frag_pos, frag_color);
        };
        
        for (int i = 0; i < 10; ++i)
            l1cache.tick(false);
        
        // Add fragpos to the in-flight set
        //uint32_t frag_pos_num = (frag_pos.y * canvas.width + frag_pos.x);
        //fragpos_samples_inflight.insert(frag_pos_num);
        
//        if (frag_pos.x == 209 && frag_pos.y == 0)
//        {
//            std::cout << std::endl;
//        }
        
        Sample(tex_unit.u[index], tex_unit.v[index], preloadedCallback);
        
        //uint32_t frag_color = Sample(tex_unit.u[index], tex_unit.v[index]);
//        uint32_t fcr = (frag_color & 0xFF000000) >> 24;
//        uint32_t fcg = (frag_color & 0x00FF0000) >> 16;
//        uint32_t fcb = (frag_color & 0x0000FF00) >> 8;
        
        //Vec3i color = Vec3i((int)(pvars[8]*wintf), (int)(pvars[9]*wintf), (int)(pvars[10]*wintf));
        
        // mix
        //uint32_t finalr = fcr/2 + color.x/2;
        //uint32_t finalg = fcg/2 + color.y/2;
        //uint32_t finalb = fcb/2 + color.z/2;
        
        //uint32_t final_frag_color = ((finalr & 0xFF) << 24) + ((finalg & 0xFF) << 16) + ((finalb & 0xFF) << 8);
        //uint32_t final_frag_color = ((colorr & 0xFF) << 24) + ((colorg & 0xFF) << 16) + ((colorb & 0xFF) << 8);
        //return final_frag_color;
        //return frag_color;
    };
    
    

    
    if (coverage_mask & 0x1)
    {
        Vec2i frag_pos0 = quad_pos+Vec2i(0,0);
//        uint32_t frag_color0 = FragShaderPass1(0, frag_pos0, depths_f18[0], invwints[0], pvars[0]);
        FragShaderPass1(0, frag_pos0, depths_f18[0], invwints[0], pvars[0]);
        
        //canvas.draw(frag_pos0.x, frag_pos0.y, frag_color0);
    }
    if (coverage_mask & 0x2)
    {
        Vec2i frag_pos1 = quad_pos+Vec2i(1,0);
//        uint32_t frag_color1 = FragShaderPass1(1, frag_pos1, depths_f18[1], invwints[1], pvars[1]);
        FragShaderPass1(1, frag_pos1, depths_f18[1], invwints[1], pvars[1]);
        
        //canvas.draw(frag_pos1.x, frag_pos1.y, frag_color1);
    }
    if (coverage_mask & 0x4)
    {
        Vec2i frag_pos2 = quad_pos+Vec2i(0,1);
//        uint32_t frag_color2 = FragShaderPass1(2, frag_pos2, depths_f18[2], invwints[2], pvars[2]);
        FragShaderPass1(2, frag_pos2, depths_f18[2], invwints[2], pvars[2]);
        
        //canvas.draw(frag_pos2.x, frag_pos2.y, frag_color2);
    }
    if (coverage_mask & 0x8)
    {
        Vec2i frag_pos3 = quad_pos+Vec2i(1,1);
//        uint32_t frag_color3 = FragShaderPass1(3, frag_pos3, depths_f18[3], invwints[3], pvars[3]);
        FragShaderPass1(3, frag_pos3, depths_f18[3], invwints[3], pvars[3]);
        
        //canvas.draw(frag_pos3.x, frag_pos3.y, frag_color3);
    }
}
