
#ifndef TEST_RAST_SHADER_HPP
#define TEST_RAST_SHADER_HPP

// Texture loading and fragment shading used to test the rasterizer (not part of the rasterizer itself).
// Texels are read through the simulated L1 cache, so a fragment can be drawn later than its ShadeTexture call.

#include <cstdint>
#include <string>

#include "HL_Rasterizer.hpp"

void load_tex(std::string filename);

// Call before shading the first quad and after the last one. FinishShading waits for every fragment to be drawn
void StartShading();
void FinishShading();

void ShadeWhiteColor(Canvas& canvas, Vec2i quad_pos, uint8_t coverage_mask, uint32_t depths_f18[4], float invwints[4], float wints[4], float pvars[4][MAX_PVARS]);
void ShadeTexture(Canvas& canvas, Vec2i quad_pos, uint8_t coverage_mask, uint32_t depths_f18[4], int32_t invwints[4], float pvars[4][MAX_PVARS]);

void DisplayCacheAnalytics();


#endif // !TEST_RAST_SHADER_HPP
