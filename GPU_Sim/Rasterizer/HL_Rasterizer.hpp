
#ifndef HL_RASTERIZER_HPP
#define HL_RASTERIZER_HPP


#include <stdio.h>
#include <cinttypes>
#include <vector>
#include <string>

#include "../math.hpp"

#include "../Canvas.hpp"

struct VertData;

// All of this should be defined somewhere else
// Maybe as a limitation of the architecture in ArchDef.hpp ?
#define MAX_PVARS 16
// BLOCK_SIZE must be a power of 2
#define BLOCK_SIZE 8
constexpr uint32_t SHFT_BLOCK_SIZE = __builtin_ctz(BLOCK_SIZE);


void load_tex(std::string filename);

void InitHierarchicalZ(int viewport_width, int viewport_height);
void ResetHierarchicalZ();

void Rasterize(Canvas& canvas, std::vector<VertData>& tvertices, uint32_t pvar_num, uint32_t offset);
//void RasterizeTriangle(Canvas& canvas, Vec2i pts[3]);

//void RasterizeLine(Canvas& canvas, std::vector<VertData>& line_vertices, int pvar_num, int offset, int width, int height);

void RasterizeBlocksSubGrid(Canvas& canvas, std::vector<VertData>& tri_vertices, int pvar_num, int offset, int width, int height);
//template <bool test_edges>
//void RasterizeBlockSubGrid(Canvas& canvas, int pvar_num, int offset, Vec2i blockmin, Vec2i blockmax, float& tile_min_depth_out);

template <bool test_edges>
void RasterizeBlockSubGridQuads(Canvas& canvas, int pvar_num, int offset, Vec2i blockmin, Vec2i blockmax,
                                int64_t zstart, int64_t invwstart, int64_t pvarstart[MAX_PVARS],
                                uint32_t& tile_min_depth_out);

void RasterizeBlocksSubGridTEST(Canvas& canvas, std::vector<VertData>& tri_vertices, int pvar_num, int offset, int width, int height);
template <bool test_edges>
void RasterizeBlockSubGridQuadsTEST(Canvas& canvas, int pvar_num, int offset, Vec2i blockmin, Vec2i blockmax,
                                int64_t zstart, int64_t invwstart, int64_t pvarstart[MAX_PVARS],
                                uint32_t& tile_min_depth_out);

//void RasterizeBlocksSubGrid(Canvas& canvas, std::vector<VertData>& tri_vertices, int pvar_num, int offset, int width, int height);

void StartShadeQuad(Canvas& canvas, Vec2i quad_pos, uint8_t coverage_mask, float depths[4], float invwints[4], float wints[4], float pvars[4][MAX_PVARS]);
void FinishShadeQuad(Canvas& canvas);

void ShadeWhiteColor(Canvas& canvas, Vec2i quad_pos, uint8_t coverage_mask, uint32_t depthsx[4], float invwints[4], float wints[4], float pvars[4][MAX_PVARS]);
void ShadeTexture(Canvas& canvas, Vec2i quad_pos, uint8_t coverage_mask, uint32_t depthsx[4], int32_t invwints[4], float pvars[4][MAX_PVARS]);
void ShadeTextureCallback();


#endif // !HL_RASTERIZER_HPP

