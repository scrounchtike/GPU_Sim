


#include "HL_Rasterizer.hpp"

#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <iostream>
#include <stdint.h>
#include <cassert>
#include <cstdint>
#include <limits>

#include "PipelineConf.hpp"
#include "fp18.hpp"
#include "test_rast_shader.hpp"

#include "../HL_Renderer/VertexProcessor.hpp"

#include "../Special Functions/recip.hpp"


struct FloatParts
{
    uint32_t sign, exponent, mantissa;
};
FloatParts ExtractFloat(float f)
{
    FloatParts res;
    uint32_t bits = *static_cast<uint32_t*>((void*)&f);
    res.sign     = (bits >> 31) & 0x1;
    res.exponent = (bits >> 23) & 0xFF;
    res.mantissa = bits & 0x7FFFFF;
    return res;
}

Vec2i fxp_to_int(int vx, int vy)
{
    int nx = ((int)(vx & 0xFFFFFF00) >> 8); // (int) is necessary to force an arithmetic right shift
    int fx = (vx & 0x000000FF) >> 0;
    float x = (float)nx + (float)fx / 256.0f;
    int ny = ((int)(vy & 0xFFFFFF00) >> 8); // (int) is necessary to force an arithmetic right shift
    int fy = (vy & 0x000000FF) >> 0;
    float y = (float)ny + (float)fy / 256.0f;
    return Vec2i(x,y);
}
float fxp_to_float(int vi)
{
    int n = ((int)(vi & 0xFFFFFF00) >> 8); // (int) is necessary to force an arithmetic right shift
    int f = (vi & 0x000000FF) >> 0;
    float vf = (float)n + (float)f / 256.0f;
    return vf;
}
float fxp24_to_float(int32_t vi)
{
    int32_t n = ((int32_t)(vi & 0xFF000000) >> 24); // (int) is necessary to force an arithmetic right shift
    int32_t f = (vi & 0x00FFFFFF) >> 0;
    float vf = (float)n + (float)f / (float)(1 << 24);
    return vf;
}
float fxp24_to_float2(int64_t vi)
{
    int64_t n = ((int64_t)(vi & 0xFFFFFFFFFF000000) >> 24); // (int) is necessary to force an arithmetic right shift
    int64_t f = (vi & 0x0000000000FFFFFF) >> 0;
    float vf = (float)n + (float)f / (float)(1 << 24);
    return vf;
}
float fxp24_8_to_float(int64_t vi)
{
    int64_t n = ((int64_t)(vi & 0xFFFFFFFFFFFFFF00) >> 8); // (int) is necessary to force an arithmetic right shift
    int64_t f = (vi & 0x00000000000000FF) >> 0;
    float vf = (float)n + (float)f / (float)(1 << 8);
    return vf;
}


float ConvertToFloat(int64_t val, int32_t reconst_exp)
{
    
    FloatParts val_fp;
    if (val == 0)
    {
        return 0.0f;
    }
    
    int64_t pos_val = val;
    val_fp.sign = 0;
    if (val < 0)
    {
        val_fp.sign = 1;
        pos_val = -val;
    }
    //int leading = 31 - __builtin_clz(pos_val) - 1;
    //int msb = 31 - __builtin_clzll(pos_val);
    int msb = 63 - __builtin_clzll(pos_val);
    //int shift = leading - 23;
    int shift = msb - 24;
    
    uint64_t normalized;
    if (shift > 0)
        normalized = pos_val >> (uint64_t)shift;
    else
        normalized = pos_val << (uint64_t)(-shift);
    val_fp.mantissa = (normalized >> 1) & 0x7FFFFF;
    
    // Compute exponent
    //int exp = leading - 24 - shift;
    int exp = msb - 24;
    val_fp.exponent = exp + 127 + (reconst_exp - 127);
    
    uint32_t bits =
            (val_fp.sign << 31) |
            (val_fp.exponent << 23) |
            val_fp.mantissa;
    
    float resf;
    std::memcpy(&resf, &bits, sizeof(float));
    return resf;
}

uint32_t num_tiles_x;
uint32_t num_tiles_y;
uint32_t num_tiles;
//std::vector<float> hierarchical_z;
std::vector<uint32_t> hierarchical_z_f18; // FP18 format, furthest depth of each tile

void InitHierarchicalZ(int viewport_width, int viewport_height)
{
    // Round up, the last tiles can be partly outside of the viewport
    num_tiles_x = (viewport_width + BLOCK_SIZE - 1) >> SHFT_BLOCK_SIZE;
    num_tiles_y = (viewport_height + BLOCK_SIZE - 1) >> SHFT_BLOCK_SIZE;
    
    // This memory would be limited on real hardware, probably allocate as much as available
    // But for us, we're assuming we always have the memory
    // 960/8 = 120 and 540/8 = 67.5  => 120*68=8160 "tiles" x 4bytes = 32.6kB which is not too bad
    num_tiles = num_tiles_x * num_tiles_y;
    //hierarchical_z.resize(num_tiles);
    hierarchical_z_f18.resize(num_tiles);
}

void ResetHierarchicalZ()
{
    //std::memset(hierarchical_z.data(), 0, sizeof(hierarchical_z[0]) * num_tiles);
    std::memset(hierarchical_z_f18.data(), 0, sizeof(hierarchical_z_f18[0]) * num_tiles);
}


void Rasterize(Canvas& canvas, std::vector<VertData>& tvertices, uint32_t pvar_num, uint32_t offset)
{
    StartShading();
    
    switch (GPU::primitive_assembly.topology)
    {
//        case PRIM_TOPOLOGY::POINT_LIST:
//            break;
//
//        case PRIM_TOPOLOGY::LINE_LIST:
//            for (int i = 0; i < tvertices.size()/(offset*2); ++i)
//            {
//                unsigned int line_offset = offset * 2;
//                std::vector<VertData>::const_iterator line_first = tvertices.begin() + (i*line_offset);
//                std::vector<VertData>::const_iterator line_last = tvertices.begin() + ((i+1)*line_offset);
//                std::vector<VertData> line_vertices(line_first, line_last);
//
//                std::vector<VertData> vertex_a(line_vertices.begin() + offset*0, line_vertices.begin() + offset*1);
//                std::vector<VertData> vertex_b(line_vertices.begin() + offset*1, line_vertices.begin() + offset*2);
//
//                const int vp_width = GPU::viewport_scissor.viewport_width;
//                const int vp_height = GPU::viewport_scissor.viewport_height;
//                RasterizeLine(canvas, line_vertices, pvar_num, offset, vp_width, vp_height);
//            }
//            break;
//
//        case PRIM_TOPOLOGY::LINE_STRIP:
//            break;
        
        case PRIM_TOPOLOGY::TRIANGLE_LIST:
        default:
            for (int i = 0; i < tvertices.size()/(offset*3); ++i)
            {
                unsigned int tri_offset = offset * 3;
                std::vector<VertData>::const_iterator tri_first = tvertices.begin() + (i*tri_offset);
                std::vector<VertData>::const_iterator tri_last = tvertices.begin() + ((i+1)*tri_offset);
                std::vector<VertData> tri_vertices(tri_first, tri_last);
                
                std::vector<VertData> vertex_a(tri_vertices.begin() + offset*0, tri_vertices.begin() + offset*1);
                std::vector<VertData> vertex_b(tri_vertices.begin() + offset*1, tri_vertices.begin() + offset*2);
                std::vector<VertData> vertex_c(tri_vertices.begin() + offset*2, tri_vertices.begin() + offset*3);
                
                const int vp_width = GPU::viewport_scissor.viewport_width;
                const int vp_height = GPU::viewport_scissor.viewport_height;
                RasterizeBlocksSubGrid(canvas, tri_vertices, pvar_num, offset, vp_width, vp_height);
                
//                if (GPU::rasterizer.wireframe)
//                {
//                    canvas.drawLine(fxp_to_int(vertex_a[0].i, vertex_a[1].i), fxp_to_int(vertex_b[0].i, vertex_b[1].i), Vec3i(0,255,0));
//                    canvas.drawLine(fxp_to_int(vertex_b[0].i, vertex_b[1].i), fxp_to_int(vertex_c[0].i, vertex_c[1].i), Vec3i(0,255,0));
//                    canvas.drawLine(fxp_to_int(vertex_c[0].i, vertex_c[1].i), fxp_to_int(vertex_a[0].i, vertex_a[1].i), Vec3i(0,255,0));
//                }
            }
            break;
    };
    
    // Wait for the last fragments before drawing the wireframe, otherwise they are drawn over the lines
    FinishShading();
    
    for (int i = 0; i < tvertices.size()/(offset*3); ++i)
    {
        unsigned int tri_offset = offset * 3;
        std::vector<VertData>::const_iterator tri_first = tvertices.begin() + (i*tri_offset);
        std::vector<VertData>::const_iterator tri_last = tvertices.begin() + ((i+1)*tri_offset);
        std::vector<VertData> tri_vertices(tri_first, tri_last);
        
        std::vector<VertData> vertex_a(tri_vertices.begin() + offset*0, tri_vertices.begin() + offset*1);
        std::vector<VertData> vertex_b(tri_vertices.begin() + offset*1, tri_vertices.begin() + offset*2);
        std::vector<VertData> vertex_c(tri_vertices.begin() + offset*2, tri_vertices.begin() + offset*3);
        
//        const int vp_width = GPU::viewport_scissor.viewport_width;
//        const int vp_height = GPU::viewport_scissor.viewport_height;
//        RasterizeBlocksSubGrid(canvas, tri_vertices, pvar_num, offset, vp_width, vp_height);
        
        if (GPU::rasterizer.wireframe)
        {
            canvas.drawLine(fxp_to_int(vertex_a[0].i, vertex_a[1].i), fxp_to_int(vertex_b[0].i, vertex_b[1].i), Vec3i(0,255,0));
            canvas.drawLine(fxp_to_int(vertex_b[0].i, vertex_b[1].i), fxp_to_int(vertex_c[0].i, vertex_c[1].i), Vec3i(0,255,0));
            canvas.drawLine(fxp_to_int(vertex_c[0].i, vertex_c[1].i), fxp_to_int(vertex_a[0].i, vertex_a[1].i), Vec3i(0,255,0));
        }
    }
    
    
    // Display the Hi-Z
#define DISPLAY_HZ 0
#if DISPLAY_HZ
    Vec3i test_color = Vec3i(255,0,255);
    auto RasterizeTest = [](Canvas& canvas, int pvar_num, int offset, Vec2i blockmin, Vec2i bboxmax, Vec3i test_color)->void
    {
        float x_max = std::min(blockmin.x + BLOCK_SIZE, bboxmax.x+1);
        float y_max = std::min(blockmin.y + BLOCK_SIZE, bboxmax.y+1);

        Vec2i p = { blockmin.x, blockmin.y };
        for (p.y = blockmin.y; p.y < y_max; p.y++)
        {
            for (p.x = blockmin.x; p.x < x_max; p.x++)
            {
                canvas.draw(p.x, p.y, test_color);
            }
        }
    };
    for (int i = 0; i < num_tiles_y; ++i)
    {
        for (int j = 0; j < num_tiles_x; ++j)
        {
            //float prev_min_depth = hierarchical_z[i * num_tiles_x + j];
            uint32_t prev_min_depth_f18 = hierarchical_z_f18[i * num_tiles_x + j];
            float prev_min_depth = FP18::ToFloat(prev_min_depth_f18);
            //assert(std::abs(prev_min_depth - prev_min_depthxf) < 0.001f);
            int depth = (int)(prev_min_depth * 255.0f);
            RasterizeTest(canvas, 0, 0, Vec2i(j*BLOCK_SIZE, i*BLOCK_SIZE), Vec2i((j+1)*BLOCK_SIZE-1, (i+1)*BLOCK_SIZE-1), Vec3i(depth,depth,depth));
        }
    }
#endif // DISPLAY_HZ
    
    DisplayCacheAnalytics();
}

template <int Width, int Radix>
int64_t FXPMUL_SGN(int64_t fxp_a, int64_t fxp_b)
{
    static_assert(Width >= 2 && Width <= 63, "Signed port width must be in [2, 63]");
    static_assert(Radix >= 0 && Radix < (2 * Width), "Radix out of range for multiplier output width");

    // 1. Signed input bounds for a Width-bit two's complement port: [-2^(Width-1), 2^(Width-1) - 1]
    constexpr int64_t IN_MIN = -(int64_t{1} << (Width - 1));
    constexpr int64_t IN_MAX =  (int64_t{1} << (Width - 1)) - 1;
    assert(fxp_a >= IN_MIN && fxp_a <= IN_MAX && "fxp_a overflows signed multiplier input!");
    assert(fxp_b >= IN_MIN && fxp_b <= IN_MAX && "fxp_b overflows signed multiplier input!");

    // 2. Exact multiplication in 128-bit
    __int128 inbetween = static_cast<__int128>(fxp_a) * static_cast<__int128>(fxp_b);

    // 3. Exact product bounds: [-2^(2W-2) + 2^(W-1), +2^(2W-2)] (fits in 2*Width signed bits)
    constexpr __int128 PROD_MIN = static_cast<__int128>(IN_MIN) * static_cast<__int128>(IN_MAX);
    constexpr __int128 PROD_MAX = static_cast<__int128>(IN_MIN) * static_cast<__int128>(IN_MIN);
    assert(inbetween >= PROD_MIN && inbetween <= PROD_MAX && "Product overflows signed multiplier!");

    // 4. Arithmetic shift right
    __int128 res = inbetween >> Radix;

    // 5. Verify post-shift result fits in int64_t
    assert(res >= std::numeric_limits<int64_t>::min() &&
           res <= std::numeric_limits<int64_t>::max() &&
           "Post-shift result overflows int64_t return type!");

    return static_cast<int64_t>(res);
}

// Optional convenience aliases matching your existing naming
template <int Radix>
int64_t FXPMUL_18PREC_SGN(int64_t a, int64_t b) { return FXPMUL_SGN<18, Radix>(a, b); }

template <int Radix>
int64_t FXPMUL_27PREC_SGN(int64_t a, int64_t b) { return FXPMUL_SGN<27, Radix>(a, b); }

template <int Radix>
int64_t FXPMUL_35PREC_SGN(int64_t a, int64_t b) { return FXPMUL_SGN<35, Radix>(a, b); }

template <int Radix>
int64_t FXPMUL_44PREC_SGN(int64_t a, int64_t b) { return FXPMUL_SGN<44, Radix>(a, b); }

// Keep the low 40 bits (signed), the width of the 8.32 gradient registers
int64_t ToFXP8_32(int64_t val) { return (int64_t)((uint64_t)val << 24) >> 24; }



template <int radix>
int32_t FXPMUL_64PREC(int32_t fxp_a, int32_t fxp_b)
{
    int64_t inbetween = 0;
    if (__builtin_mul_overflow(int64_t(fxp_a), int64_t(fxp_b), &inbetween))
    {
        assert(false);
    }
    int64_t res = inbetween >> (int64_t)radix;
    assert(res <= std::numeric_limits<int32_t>::max());
    return (int32_t)(res);
}

template <int radix>
int64_t FXPMUL_128PREC(int64_t fxp_a, int64_t fxp_b)
{
    __int128 inbetween = 0;
    if (__builtin_mul_overflow(__int128(fxp_a), __int128(fxp_b), &inbetween))
    {
        assert(false);
    }
    return (int64_t)(inbetween >> (__int128)radix);
}


// Rasterizer setup
// Triangle setup
float e0a, e0b, e0c, e1a, e1b, e1c, e2a, e2b, e2c;
int32_t e0ax, e0bx, e1ax, e1bx, e2ax, e2bx;
int64_t e0cx, e1cx, e2cx;
bool e0tie, e1tie, e2tie;
float area2;
float factor;
// pvar setup
float za, zb, zc;
int32_t zax, zbx, zcx;
float invwa, invwb, invwc;
float invw0, invw1, invw2;
int32_t invw0x, invw1x, invw2x;
// Format 8.32 (40-bits) : 8.24 plus 8 guard bits, so that the rounding of the gradients does not build up when stepping
#define GUARD_BITS 8
int64_t invwax, invwbx, invwcx;
float pvar_a[MAX_PVARS];
float pvar_b[MAX_PVARS];
float pvar_c[MAX_PVARS];
// Format 8.32 (40-bits)
int64_t pvar_ax[MAX_PVARS];
int64_t pvar_bx[MAX_PVARS];
int64_t pvar_cx[MAX_PVARS];
//uint32_t pvar_a_exp[MAX_PVARS];
//uint32_t pvar_b_exp[MAX_PVARS];
//uint32_t pvar_c_exp[MAX_PVARS];
uint32_t pvar_exp[MAX_PVARS];
// Raw bits of the FLAT attributes
uint32_t pvar_flat[MAX_PVARS];
static_assert(MAX_PVARS <= 16, "GPU::interpolation only has the modes of 16 attributes");



Vec2i v0t;



void RasterizeBlocksSubGrid(Canvas& canvas, std::vector<VertData>& tri_vertices, int pvar_num, int offset, int width, int height)
{
    std::vector<VertData> vertex_a(tri_vertices.begin() + offset*0, tri_vertices.begin() + offset*1);
    std::vector<VertData> vertex_b(tri_vertices.begin() + offset*1, tri_vertices.begin() + offset*2);
    std::vector<VertData> vertex_c(tri_vertices.begin() + offset*2, tri_vertices.begin() + offset*3);
    Vec2i ptsx[3] =
    {
        Vec2i(vertex_a[0].i, vertex_a[1].i),
        Vec2i(vertex_b[0].i, vertex_b[1].i),
        Vec2i(vertex_c[0].i, vertex_c[1].i)
    };
    
    // Format is 24.8
    // Max values are [-8192.0, +8191.99609375] given the guard-band of 8192
    // Bits required: 14bits + 8bits = 22bits
    Vec2i v0 = ptsx[0]; // 22-bits precision
    Vec2i v1 = ptsx[1];
    Vec2i v2 = ptsx[2];
    
    v1 = v1 - v0;
    v2 = v2 - v0;
    v0t = v0;
    
    // Compute triangle equations
    e0ax = v1.y - v2.y; // 24-bits precision
    e0bx = v2.x - v1.x; // 24-bits precision
    int64_t e0cx_a = FXPMUL_27PREC_SGN<8>(e0ax, (v1.x + v2.x)); // 37-bits
    int64_t e0cx_b = FXPMUL_27PREC_SGN<8>(e0bx, (v1.y + v2.y)); // 37-bits
    e0cx = (int64_t)(-(e0cx_a + e0cx_b) >> 1); // 36-bits
    e0tie = e0ax != 0 ? e0ax > 0 : e0bx > 0;
    
    e1ax = v2.y; // 23-bits precision
    e1bx = -v2.x; // 23-bits precision
    e1cx = 0;
    e1tie = e1ax != 0 ? e1ax > 0 : e1bx > 0;
    
    e2ax = -v1.y; // 23-bits precision
    e2bx = v1.x; // 23-bits precision
    e2cx = 0;
    e2tie = e2ax != 0 ? e2ax > 0 : e2bx > 0;
    
    
    // Z is in FXP format 1.24
    uint32_t v0zx = (1 << 24) - (vertex_a[2].i); // 25-bits unsigned
    uint32_t v1zx = (1 << 24) - (vertex_b[2].i); // 25-bits unsigned
    uint32_t v2zx = (1 << 24) - (vertex_c[2].i); // 25-bits unsigned
    
    // W needs to be start in 24.8 format because large z values (like z-far = 10000)
    assert(vertex_a[3].f <= pow(2,23)-1);
    assert(vertex_b[3].f <= pow(2,23)-1);
    assert(vertex_c[3].f <= pow(2,23)-1);
    int32_t v0wx = (vertex_a[3].f * (float)(1 << 8)); // 24.8 FXP
    int32_t v1wx = (vertex_b[3].f * (float)(1 << 8));
    int32_t v2wx = (vertex_c[3].f * (float)(1 << 8));
    uint64_t invw0x_44 = RECIP::ComputeRecip8_44((uint64_t)v0wx); // 8.44 format
    uint64_t invw1x_44 = RECIP::ComputeRecip8_44((uint64_t)v1wx);
    uint64_t invw2x_44 = RECIP::ComputeRecip8_44((uint64_t)v2wx);
    
    // Adjust the radix of 1/w for this triangle, so that the largest of the three uses all 24 bits ([2^23, 2^24 - 1]).
    // With a fixed 8.24 format, a triangle at w = 1000 only has 14 useful bits.
    // Every 1/w and attribute/w of the triangle is then scaled by the same 2^(20 - invw_shift). This scale does not
    // have to be removed: RECIP gives w / scale, so it cancels when the shader does (attribute/w) * w.
    // (But the w computed by the shader is not the real w)
    int invw_msb = 63 - __builtin_clzll(invw0x_44 | invw1x_44 | invw2x_44);
    int invw_shift = invw_msb - 23; // 20 would be the 8.24 format
    assert(invw_shift >= 0 && "w is too large");
    invw0x = (int32_t)(invw0x_44 >> invw_shift);
    invw1x = (int32_t)(invw1x_44 >> invw_shift);
    invw2x = (int32_t)(invw2x_44 >> invw_shift);
    
    
    int64_t area2x = e0cx;// + e1cx + e2cx; // 37-bits
    // At this point, no triangle should have negative area since back-face culling has been done
    // 1. Make sure area is positive and not zero
    if (area2x <= 0)
        return;
    // Sub-pixel triangles are culled
    // (256 because the area is doubled, meaning the 9th bit (256) indicates actual 0.5px area)
    if (area2x <= 256)
        return;
    
    uint64_t factorx_44 = RECIP::ComputeRecip8_44(area2x); // 8.44 format
    uint32_t factorx_32 = static_cast<uint32_t>(factorx_44 >> 12); // 0.32 format
    
    
    
    // 8.24 * 24.8  => 32.32
    // Then when computing z?x, make sure to shift >> 8 bits less (16 versus 24)
    // z?_pre need 34-bits precision
    int64_t dz1 = (int64_t)v1zx - (int64_t)v0zx; // 26-bits signed
    int64_t dz2 = (int64_t)v2zx - (int64_t)v0zx; // 26-bits signed
    int64_t za_pre = FXPMUL_27PREC_SGN<16>(dz1, e1ax)
                   + FXPMUL_27PREC_SGN<16>(dz2, e2ax);
    int64_t zb_pre = FXPMUL_27PREC_SGN<16>(dz1, e1bx)
                   + FXPMUL_27PREC_SGN<16>(dz2, e2bx);
    
    // 8.32 x 16.16 => 24.48, then shift >> 24 to get 8.24
    // Multiplier needs 35 bits of precision, but result fits in 8.24 (int32_t)
    zax = (int32_t)FXPMUL_35PREC_SGN<24>(factorx_32, za_pre);
    zbx = (int32_t)FXPMUL_35PREC_SGN<24>(factorx_32, zb_pre);
    zcx = (int32_t)v0zx;
    
    // Q8.24 * Q24.8  => Q32.32 Only need shifting result by 8, but we shift by 16 to fit in 8.24 format !
    // Then when using invw..x_e..x variables, we make sure to shift the result >> one less time to account for this
    // (See for instance invwax = ... only shifting with radix=16 even though format is Q8.24)
    int64_t invwa_pre = FXPMUL_35PREC_SGN<16>((int64_t)invw1x - (int64_t)invw0x, e1ax) +
                        FXPMUL_35PREC_SGN<16>((int64_t)invw2x - (int64_t)invw0x, e2ax); // <= 35-bit signed
    int64_t invwb_pre = FXPMUL_35PREC_SGN<16>((int64_t)invw1x - (int64_t)invw0x, e1bx) +
                        FXPMUL_35PREC_SGN<16>((int64_t)invw2x - (int64_t)invw0x, e2bx); // <= 35-bit signed
    
    invwax = ToFXP8_32(FXPMUL_35PREC_SGN<24 - GUARD_BITS>((int64_t)factorx_32, invwa_pre)); // 8.32
    invwbx = ToFXP8_32(FXPMUL_35PREC_SGN<24 - GUARD_BITS>((int64_t)factorx_32, invwb_pre)); // 8.32
    invwcx = (int64_t)invw0x << GUARD_BITS;
        
    
    for (int pv = 0; pv < pvar_num*4; ++pv)
    {
        INTERP_MODE interp_mode = GPU::interpolation.GetMode(pv);
        
        if (interp_mode == INTERP_MODE::FLAT)
        {
            // Nothing to interpolate, vertex_a is always the first vertex of the triangle
            pvar_flat[pv] = (uint32_t)vertex_a[4+pv].i;
            pvar_ax[pv] = 0;
            pvar_bx[pv] = 0;
            pvar_cx[pv] = 0;
            continue;
        }
        
        // LINEAR attributes are not divided by w (multiply by 1.0 instead of 1/w).
        // They also don't have the scale of 1/w, which is only removed by the multiply by w in the shader
        bool linear = interp_mode == INTERP_MODE::LINEAR;
        int32_t pvar_mul0x = linear ? (1 << 24) : invw0x;
        int32_t pvar_mul1x = linear ? (1 << 24) : invw1x;
        int32_t pvar_mul2x = linear ? (1 << 24) : invw2x;
        
        FloatParts pvar_v0_fp = ExtractFloat(vertex_a[4+pv].f);
        FloatParts pvar_v1_fp = ExtractFloat(vertex_b[4+pv].f);
        FloatParts pvar_v2_fp = ExtractFloat(vertex_c[4+pv].f);
        
        // Convert only mantissa into 8.24 FXP format
        int32_t pvar0_mantx = (int32_t)pvar_v0_fp.mantissa;
        int32_t pvar1_mantx = (int32_t)pvar_v1_fp.mantissa;
        int32_t pvar2_mantx = (int32_t)pvar_v2_fp.mantissa;
        // 23-bit mantissa to 24-bit mantissa (8.24 format)
        pvar0_mantx <<= 1;
        pvar1_mantx <<= 1;
        pvar2_mantx <<= 1;
        // Add the implicit 1 to the mantissa
        if (pvar_v0_fp.exponent != 0)
            pvar0_mantx |= 0x1000000;
        if (pvar_v1_fp.exponent != 0)
            pvar1_mantx |= 0x1000000;
        if (pvar_v2_fp.exponent != 0)
            pvar2_mantx |= 0x1000000;
        // Format is signed, therefore apply 2s complement if sign is set
        pvar0_mantx *= ((int32_t)pvar_v0_fp.sign == 1 ? -1 : 1);
        pvar1_mantx *= ((int32_t)pvar_v1_fp.sign == 1 ? -1 : 1);
        pvar2_mantx *= ((int32_t)pvar_v2_fp.sign == 1 ? -1 : 1);
        // Save the exponent for later reconstitution
        int32_t max_exponent = std::max(pvar_v0_fp.exponent, std::max(pvar_v1_fp.exponent, pvar_v2_fp.exponent));
        int32_t exp_diff0 = pvar_v0_fp.exponent - max_exponent;
        int32_t exp_diff1 = pvar_v1_fp.exponent - max_exponent;
        int32_t exp_diff2 = pvar_v2_fp.exponent - max_exponent;
        pvar_exp[pv] = max_exponent;
        
        // Adjust the mantissas to align with the largest exponent range (so that additions and subtractions work)
        assert(exp_diff0 <= 0);
        assert(exp_diff1 <= 0);
        assert(exp_diff2 <= 0);
        assert(exp_diff0 <= 32); // Because otherwise that is apparently undefined behaviour... How hard would it be to mask the number to just 0 in that case ?! Thanks for nothing x86
        // gipitee is saying something like the shift amount is %32 on some hardware.. so we get weird results when the exponent is 0 and therefore when the gap between exponents is too large.
        assert(exp_diff1 <= 32);
        assert(exp_diff2 <= 32);
        if (exp_diff0 < 0)
            pvar0_mantx >>= (-exp_diff0);
        if (exp_diff1 < 0)
            pvar1_mantx >>= (-exp_diff1);
        if (exp_diff2 < 0)
            pvar2_mantx >>= (-exp_diff2);
        
        int64_t q0 = FXPMUL_35PREC_SGN<24>(pvar0_mantx, pvar_mul0x); // (attr * invw) or attr at v0 (anchor!)
        int64_t q1 = FXPMUL_35PREC_SGN<24>(pvar1_mantx, pvar_mul1x); // (attr * invw) or attr at v1
        int64_t q2 = FXPMUL_35PREC_SGN<24>(pvar2_mantx, pvar_mul2x); // (attr * invw) or attr at v2
        
        int64_t pvara_pre = FXPMUL_35PREC_SGN<16>(q1 - q0, e1ax) +
                            FXPMUL_35PREC_SGN<16>(q2 - q0, e2ax);
        int64_t pvarb_pre = FXPMUL_35PREC_SGN<16>(q1 - q0, e1bx) +
                            FXPMUL_35PREC_SGN<16>(q2 - q0, e2bx);
        
        // <= 35-bit signed, keep every bit of the pre-gradient
        pvar_ax[pv] = ToFXP8_32(FXPMUL_35PREC_SGN<24 - GUARD_BITS>(static_cast<int64_t>(factorx_32), pvara_pre)); // 8.32
        pvar_bx[pv] = ToFXP8_32(FXPMUL_35PREC_SGN<24 - GUARD_BITS>(static_cast<int64_t>(factorx_32), pvarb_pre)); // 8.32
        pvar_cx[pv] = q0 << GUARD_BITS;
    }
    
    const int scissor_x = GPU::viewport_scissor.scissor_x;
    const int scissor_y = GPU::viewport_scissor.scissor_y;
    const int scissor_maxx = scissor_x + GPU::viewport_scissor.scissor_width;
    const int scissor_maxy = scissor_y + GPU::viewport_scissor.scissor_height;
    
    
    Vec2i bboxmin(width << 8, height << 8);
    Vec2i bboxmax(0, 0);
    Vec2i clamp(width << 8, height << 8);
    
    for (int i = 0; i < 3; i++)
    {
        bboxmin.x = std::max(0, std::min(bboxmin.x, (int)ptsx[i].x));
        bboxmin.y = std::max(0, std::min(bboxmin.y, (int)ptsx[i].y));
        bboxmax.x = std::min(clamp.x, std::max(bboxmax.x, (int)ptsx[i].x));
        bboxmax.y = std::min(clamp.y, std::max(bboxmax.y, (int)ptsx[i].y));
    }
    
    // Round to block grid.
    bboxmin = fxp_to_int(bboxmin.x, bboxmin.y);
    bboxmax = fxp_to_int(bboxmax.x, bboxmax.y);
    
    // Scissor Test
    bboxmin.x = std::max(scissor_x, std::min(bboxmin.x, scissor_maxx));
    bboxmin.y = std::max(scissor_y, std::min(bboxmin.y, scissor_maxy));
    // bboxmax is inclusive, so stop at the last pixel inside of the scissor
    bboxmax.x = std::max(scissor_x, std::min(bboxmax.x, scissor_maxx - 1));
    bboxmax.y = std::max(scissor_y, std::min(bboxmax.y, scissor_maxy - 1));
    if (bboxmin.x > bboxmax.x || bboxmin.y > bboxmax.y)
        return;
    
    uint32_t minX = bboxmin.x & ~(BLOCK_SIZE - 1);
    uint32_t maxX = bboxmax.x & ~(BLOCK_SIZE - 1);
    uint32_t minY = bboxmin.y & ~(BLOCK_SIZE - 1);
    uint32_t maxY = bboxmax.y & ~(BLOCK_SIZE - 1);
    
    // Because the grid size is a power of 2, this means that when we align with the tilegrid, we also align with the quadgrid
    // 2x2 pixels -> meaning no pixel pos X or Y can be odd
    // Unless subgrid size is 1, this is not possible -> to be sure, we still snap the grid to atleast the quad grid
    minX = minX & 0xFFFFFFFE;
    maxX = maxX & 0xFFFFFFFE;
    minY = minY & 0xFFFFFFFE;
    maxY = maxY & 0xFFFFFFFE;
    assert((minX & 0x1) == 0);
    assert((minY & 0x1) == 0);
    assert((maxX & 0x1) == 0);
    assert((maxY & 0x1) == 0);
    
    
    const uint32_t tile_startX = minX >> SHFT_BLOCK_SIZE; // (minX / BLOCK_SIZE)
    uint32_t tileX = tile_startX;
    uint32_t tileY = minY >> SHFT_BLOCK_SIZE; // (minY / BLOCK_SIZE)
    
    // xfx and yfx are eval points at middle of the pixel
    const int64_t x_init_24_8 = (static_cast<int64_t>(minX) << 8) | (1 << 7);
    const int64_t y_init_24_8 = (static_cast<int64_t>(minY) << 8) | (1 << 7);
    const int64_t xfx = x_init_24_8 - static_cast<int64_t>(ptsx[0].x);
    const int64_t yfx = y_init_24_8 - static_cast<int64_t>(ptsx[0].y);
    
    // Amount to move each attribute by a full tile (_s)
    int32_t e0ax_s = (e0ax << SHFT_BLOCK_SIZE); // (e0ax * (BLOCK_SIZE << 8))
    int32_t e1ax_s = (e1ax << SHFT_BLOCK_SIZE);
    int32_t e2ax_s = (e2ax << SHFT_BLOCK_SIZE);
    int32_t e0bx_s = (e0bx << SHFT_BLOCK_SIZE);
    int32_t e1bx_s = (e1bx << SHFT_BLOCK_SIZE);
    int32_t e2bx_s = (e2bx << SHFT_BLOCK_SIZE);
    int32_t zax_s  = (zax << SHFT_BLOCK_SIZE);
    int32_t zbx_s  = (zbx << SHFT_BLOCK_SIZE);
    //int64_t zcx_s = ((int64_t)zcx << SHFT_BLOCK_SIZE);
    int64_t invwax_s = (invwax << SHFT_BLOCK_SIZE);
    int64_t invwbx_s = (invwbx << SHFT_BLOCK_SIZE);
    int64_t pvarax_s[MAX_PVARS];
    int64_t pvarbx_s[MAX_PVARS];
    for (int pv = 0; pv < MAX_PVARS; ++pv)
    {
        pvarax_s[pv] = (pvar_ax[pv] << SHFT_BLOCK_SIZE);
        pvarbx_s[pv] = (pvar_bx[pv] << SHFT_BLOCK_SIZE);
    }
    
    // Amount to move every attribute by full tile - 1 (_s_m1)
    int32_t e0ax_s_m1 = e0ax_s - e0ax;
    int32_t e1ax_s_m1 = e1ax_s - e1ax;
    int32_t e2ax_s_m1 = e2ax_s - e2ax;
    int32_t e0bx_s_m1 = e0bx_s - e0bx;
    int32_t e1bx_s_m1 = e1bx_s - e1bx;
    int32_t e2bx_s_m1 = e2bx_s - e2bx;
    int32_t zax_s_m1  = zax_s  - zax;
    int32_t zbx_s_m1  = zbx_s  - zbx;
    
    // Starting values for all attributes
    int32_t e00v0x  = (int32_t)(((int64_t)e0ax * xfx >> 8) + ((int64_t)e0bx * yfx >> 8) + e0cx);
    int32_t e00v1x  = (int32_t)(((int64_t)e1ax * xfx >> 8) + ((int64_t)e1bx * yfx >> 8));
    int32_t e00v2x  = (int32_t)(((int64_t)e2ax * xfx >> 8) + ((int64_t)e2bx * yfx >> 8));
    int32_t z00x    = (int32_t)(((int64_t)zax * (int64_t)xfx >> 8) + ((int64_t)zbx * (int64_t)yfx >> 8)) + zcx;
    // 8.32 x 24.8, the 40-bits gradients need a 44-bits multiplier (only for 1/w and the pvars)
    int64_t invw00x = FXPMUL_44PREC_SGN<8>(invwax, xfx) + FXPMUL_44PREC_SGN<8>(invwbx, yfx) + invwcx;
    
    int64_t pvar00x[MAX_PVARS];
    for (int pv = 0; pv < MAX_PVARS; ++pv)
    {
        int64_t pvar_fullprec = FXPMUL_44PREC_SGN<8>(pvar_ax[pv], xfx) + FXPMUL_44PREC_SGN<8>(pvar_bx[pv], yfx) + pvar_cx[pv];
//        if (pvar_fullprec > (int64_t)std::numeric_limits<int32_t>::max())
//        {
//            float val = ConvertToFloat(pvar_fullprec, pvar_exp[pv]);
//            std::cout << "";
//        }
        pvar00x[pv] = pvar_fullprec;
    }
    
    int32_t e01v0x = e00v0x + e0bx_s_m1;
    int32_t e01v1x = e00v1x + e1bx_s_m1;
    int32_t e01v2x = e00v2x + e2bx_s_m1;
    int32_t z01x   = z00x   + zbx_s_m1;

    int32_t e10v0x = e00v0x + e0ax_s_m1;
    int32_t e10v1x = e00v1x + e1ax_s_m1;
    int32_t e10v2x = e00v2x + e2ax_s_m1;
    int32_t z10x   = z00x   + zax_s_m1;
    
    int32_t e11v0x = e10v0x + e0bx_s_m1;
    int32_t e11v1x = e10v1x + e1bx_s_m1;
    int32_t e11v2x = e10v2x + e2bx_s_m1;
    int32_t z11x   = z10x   + zbx_s_m1;
    
    uint32_t stepsX = ((maxX - minX) >> SHFT_BLOCK_SIZE) + 1; // ((maxX - minX) / BLOCK_SIZE + 1)
    uint32_t stepsY = ((maxY - minY) >> SHFT_BLOCK_SIZE) + 1; // ((maxY - minY) / BLOCK_SIZE + 1)
    
    for (uint32_t by = 0; by < stepsY; ++by)
    {
        int32_t e00v0xy = e00v0x;
        int32_t e00v1xy = e00v1x;
        int32_t e00v2xy = e00v2x;
        int32_t z00xy = z00x;
        int64_t invw00xy = invw00x;
        int64_t pvar00xy[MAX_PVARS];
        std::memcpy(pvar00xy, pvar00x, sizeof(pvar00x[0])*MAX_PVARS);
        
        int32_t e01v0xy = e01v0x;
        int32_t e01v1xy = e01v1x;
        int32_t e01v2xy = e01v2x;
        int32_t z01xy = z01x;

        int32_t e10v0xy = e10v0x;
        int32_t e10v1xy = e10v1x;
        int32_t e10v2xy = e10v2x;
        int32_t z10xy = z10x;

        int32_t e11v0xy = e11v0x;
        int32_t e11v1xy = e11v1x;
        int32_t e11v2xy = e11v2x;
        int32_t z11xy = z11x;
        
        int32_t y = minY + (by << SHFT_BLOCK_SIZE);
        int32_t block_starty = y;
        
        for(uint32_t bx = 0; bx < stepsX; ++bx)
        {
            int32_t x = minX + (bx << SHFT_BLOCK_SIZE);
            int32_t block_startx = x;
            
            // Test hierarchical Z - Compare against 4 corners of the tile (For convex geometry this is enough)
            // Fixed-point hierarchical Z values
            
            // Max depth is closest point in tile
            int32_t max_z_signed = std::max(std::max(z00xy, z10xy), std::max(z01xy, z11xy));
            // Same conversion as the fragments (rounds down), so no fragment of the tile can be above it
            uint32_t max_depth_of_tile_f18 = (max_z_signed > 0) ? FP18::FromFXP24(static_cast<uint32_t>(max_z_signed)) : 0u;
            
            uint32_t prev_min_depth_f18 = hierarchical_z_f18[tileY * num_tiles_x + tileX];
            
            if (max_depth_of_tile_f18 >= prev_min_depth_f18)
            {
                bool e00_0 = e00v0xy > 0 || (e00v0xy == 0 && e0tie);
                bool e00_1 = e00v1xy > 0 || (e00v1xy == 0 && e1tie);
                bool e00_2 = e00v2xy > 0 || (e00v2xy == 0 && e2tie);
                bool e00_all = e00_0 && e00_1 && e00_2;
                bool e01_0 = e01v0xy > 0 || (e01v0xy == 0 && e0tie);
                bool e01_1 = e01v1xy > 0 || (e01v1xy == 0 && e1tie);
                bool e01_2 = e01v2xy > 0 || (e01v2xy == 0 && e2tie);
                bool e01_all = e01_0 && e01_1 && e01_2;
                bool e10_0 = e10v0xy > 0 || (e10v0xy == 0 && e0tie);
                bool e10_1 = e10v1xy > 0 || (e10v1xy == 0 && e1tie);
                bool e10_2 = e10v2xy > 0 || (e10v2xy == 0 && e2tie);
                bool e10_all = e10_0 && e10_1 && e10_2;
                bool e11_0 = e11v0xy > 0 || (e11v0xy == 0 && e0tie);
                bool e11_1 = e11v1xy > 0 || (e11v1xy == 0 && e1tie);
                bool e11_2 = e11v2xy > 0 || (e11v2xy == 0 && e2tie);
                bool e11_all = e11_0 && e11_1 && e11_2;
                
                int result = e00_all + e01_all + e10_all + e11_all;
                
                uint32_t tile_min_depth_f18 = 0; // z-far
                
                if (result == 0)
                {
                    // Potentially Outside
                    bool e00Same = (e00_0 == e00_1) && (e00_1 == e00_2);
                    bool e01Same = (e01_0 == e01_1) && (e01_1 == e01_2);
                    bool e10Same = (e10_0 == e10_1) && (e10_1 == e10_2);
                    bool e11Same = (e11_0 == e11_1) && (e11_1 == e11_2);
                    
                    if (!e00Same || !e01Same || !e10Same || !e11Same)
                    {
                        RasterizeBlockSubGridQuads<true>(canvas, pvar_num, offset, Vec2i(block_startx,block_starty), Vec2i(bboxmax.x, bboxmax.y), z00xy, invw00xy, pvar00xy, tile_min_depth_f18);
                    }
                }
                else if (result == 4)
                {
                    // Fully covered
                    RasterizeBlockSubGridQuads<false>(canvas, pvar_num, offset, Vec2i(block_startx,block_starty), Vec2i(bboxmax.x, bboxmax.y), z00xy, invw00xy, pvar00xy, tile_min_depth_f18);
                }
                else
                {
                    RasterizeBlockSubGridQuads<true>(canvas, pvar_num, offset, Vec2i(block_startx,block_starty), Vec2i(bboxmax.x, bboxmax.y), z00xy, invw00xy, pvar00xy, tile_min_depth_f18);
                }
                
                // Check if new tile_min_depth is higher (closer) than what is in the hierarchical Z buffer
                // Also, if triangle was not fully rasterized on the tile, we cannot use
                // the tile_min_depth computed during rasterization
                if (result == 4 && tile_min_depth_f18 > prev_min_depth_f18)
                {
                    hierarchical_z_f18[tileY * num_tiles_x + tileX] = tile_min_depth_f18;
                }
            }
            
            e00v0xy = e00v0xy + e0ax_s;
            e00v1xy = e00v1xy + e1ax_s;
            e00v2xy = e00v2xy + e2ax_s;
            z00xy += zax_s;
            invw00xy += invwax_s;
            for (int pv = 0; pv < MAX_PVARS; ++pv)
                pvar00xy[pv] += pvarax_s[pv];

            e01v0xy = e01v0xy + e0ax_s;
            e01v1xy = e01v1xy + e1ax_s;
            e01v2xy = e01v2xy + e2ax_s;
            z01xy += zax_s;

            e10v0xy = e10v0xy + e0ax_s;
            e10v1xy = e10v1xy + e1ax_s;
            e10v2xy = e10v2xy + e2ax_s;
            z10xy += zax_s;

            e11v0xy = e11v0xy + e0ax_s;
            e11v1xy = e11v1xy + e1ax_s;
            e11v2xy = e11v2xy + e2ax_s;
            z11xy += zax_s;
            
            tileX += 1;
        }
        
        e00v0x = e00v0x + e0bx_s;
        e00v1x = e00v1x + e1bx_s;
        e00v2x = e00v2x + e2bx_s;
        z00x += zbx_s;
        invw00x += invwbx_s;
        for (int pv = 0; pv < MAX_PVARS; ++pv)
            pvar00x[pv] += pvarbx_s[pv];

        e01v0x = e01v0x + e0bx_s;
        e01v1x = e01v1x + e1bx_s;
        e01v2x = e01v2x + e2bx_s;
        z01x += zbx_s;

        e10v0x = e10v0x + e0bx_s;
        e10v1x = e10v1x + e1bx_s;
        e10v2x = e10v2x + e2bx_s;
        z10x += zbx_s;

        e11v0x = e11v0x + e0bx_s;
        e11v1x = e11v1x + e1bx_s;
        e11v2x = e11v2x + e2bx_s;
        z11x += zbx_s;
        
        tileX = tile_startX;
        tileY += 1;
    }
}


template <bool test_edges>
void RasterizeBlockSubGridQuads(Canvas& canvas, int pvar_num, int offset, Vec2i blockmin, Vec2i bboxmax,
                                int64_t zstart, int64_t invwstart, int64_t pvarstart[MAX_PVARS],
                                uint32_t& tile_min_depth_out_f18)
{
    // Every call to rasterize subgrid is snap aligned with the quad grid
    assert((blockmin.x & 0x1) == 0);
    assert((blockmin.y & 0x1) == 0);
    
    // Furthest depth left in the depth buffer after this tile (FP18)
    uint32_t tile_min_depth_f18 = FP18::MAX;
    
    int32_t ev0x;
    int32_t ev1x;
    int32_t ev2x;
    if (test_edges)
    {
        int32_t x_init_24_8 = (blockmin.x << 8) | (1 << 7);
        int32_t y_init_24_8 = (blockmin.y << 8) | (1 << 7);
        const int64_t xfx = x_init_24_8 - static_cast<int64_t>(v0t.x);
        const int64_t yfx = y_init_24_8 - static_cast<int64_t>(v0t.y);
        
        ev0x = (int32_t)(((int64_t)e0ax * xfx >> 8) + ((int64_t)e0bx * yfx >> 8) + e0cx);
        ev1x = (int32_t)(((int64_t)e1ax * xfx >> 8) + ((int64_t)e1bx * yfx >> 8));
        ev2x = (int32_t)(((int64_t)e2ax * xfx >> 8) + ((int64_t)e2bx * yfx >> 8));
    }
    
    // Start parameter data of the block (coming from coarse rasterizer)
    int32_t zint_linex = (int32_t)zstart;
    int64_t invwint_linex = invwstart;
    int64_t pvar_inv_linex[MAX_PVARS];
    std::memcpy(pvar_inv_linex, pvarstart, sizeof(pvarstart[0])*MAX_PVARS);
    
    uint32_t x_max = std::min(blockmin.x + BLOCK_SIZE, bboxmax.x+1);
    uint32_t y_max = std::min(blockmin.y + BLOCK_SIZE, bboxmax.y+1);
    // Make sure that we consider even the last quad if bboxmax ends in it
    if (x_max & 0x1) x_max++;
    if (y_max & 0x1) y_max++;
    
    Vec2i p = { blockmin.x, blockmin.y };
    
    for (p.y = blockmin.y; p.y < y_max; p.y += 2)
    {
        // Copy all the data for a new line
        int64_t pvar_invyx[MAX_PVARS];
        int32_t ev0xy = ev0x; int32_t ev1xy = ev1x; int32_t ev2xy = ev2x;
        uint32_t zintyx = (uint32_t)zint_linex;
        int64_t invwintyx = invwint_linex;
        std::memcpy(pvar_invyx, pvar_inv_linex, sizeof(pvar_inv_linex[0])*MAX_PVARS);
        
        for (p.x = blockmin.x; p.x < x_max; p.x += 2)
        {
            // ||-------------------------------------------------
            //    QUAD RASTERIZATION
            // ||-------------------------------------------------
            
            // Output of quad rasterization
            uint32_t depths_f18[4];
            std::memset(depths_f18, 0, sizeof(uint32_t)*4);
            int32_t quad_invwintsx[4];
            std::memset(quad_invwintsx, 0, sizeof(int32_t)*4);
            int64_t quad_inv_pvarsx[4][MAX_PVARS];
            std::memset(quad_inv_pvarsx, 0, sizeof(int64_t)*(MAX_PVARS*4));
            
            // Quad line data
            int64_t pvar_inv_quad_linex[MAX_PVARS];
            int32_t ev0x_quad_line = ev0xy; int32_t ev1x_quad_line = ev1xy; int32_t ev2x_quad_line = ev2xy;
            uint32_t zint_quad_linex = zintyx;
            int64_t invwint_quad_linex = invwintyx;
            std::memcpy(pvar_inv_quad_linex, pvar_invyx, sizeof(pvar_invyx[0])*MAX_PVARS);
            
            // p.x and p.y are position of a quad
            uint8_t coverage_mask = 0;
            for (int qy = 0; qy < 2; ++qy)
            {
                // Quad pixel data
                int64_t pvar_inv_quad_xx[MAX_PVARS];
                int32_t ev0x_quad_x = ev0x_quad_line; int32_t ev1x_quad_x = ev1x_quad_line; int32_t ev2x_quad_x = ev2x_quad_line;
                uint32_t zint_quad_xx = zint_quad_linex;
                int64_t invwint_quad_xx = invwint_quad_linex;
                std::memcpy(pvar_inv_quad_xx, pvar_inv_quad_linex, sizeof(pvar_inv_quad_linex[0])*MAX_PVARS);
                
                for (int qx = 0; qx < 2; ++qx)
                {
                    // Do coverage test
                    if (!test_edges ||
                        ((ev0x_quad_x > 0 || (ev0x_quad_x == 0 && e0tie)) &&
                         (ev1x_quad_x > 0 || (ev1x_quad_x == 0 && e1tie)) &&
                         (ev2x_quad_x > 0 || (ev2x_quad_x == 0 && e2tie))))
                    {
                        Vec2i frag_pos = p + Vec2i(qx,qy);
                        // Z-clamp
                        bool z_in_range = zint_quad_xx > 0 && zint_quad_xx < 0x1000000;
                        uint32_t fpz_f18 = z_in_range ? FP18::FromFXP24(zint_quad_xx) : 0u;
                        
                        uint32_t cur_depth_f18 = canvas.depth_buffer_f18[frag_pos.y][frag_pos.x];
                        if (cur_depth_f18 < fpz_f18)
                        {
                            // Fragment is inside edge equations + valid depth
                            coverage_mask |= 1 << (qx + (qy << 1));
                            // Update the depth
                            // Kindof a hack, this should not be updated here - even if the coverage did pass !
                            canvas.depth_buffer_f18[frag_pos.y][frag_pos.x] = fpz_f18;
                            
                            uint8_t index = qx | (qy << 1);
                            depths_f18[index] = fpz_f18;
                            
                            quad_invwintsx[index] = (int32_t)(invwint_quad_xx >> GUARD_BITS); // Back to 8.24
                            std::memcpy(quad_inv_pvarsx[index], pvar_inv_quad_xx, sizeof(pvar_inv_quad_xx[0])*MAX_PVARS);
                        }
                        
                        // Also count the fragments that failed the test, the depth they leave in the
                        // buffer can be further than every fragment that passed
                        tile_min_depth_f18 = std::min(tile_min_depth_f18, std::max(cur_depth_f18, fpz_f18));
                    }
                    
                    zint_quad_xx += zax;
                    invwint_quad_xx += invwax;
                    for (int pv = 0; pv < pvar_num*4; ++pv)
                    {
                        pvar_inv_quad_xx[pv] = pvar_inv_quad_xx[pv] + pvar_ax[pv];
                    }
                    if (test_edges)
                    {
                        ev0x_quad_x += e0ax;
                        ev1x_quad_x += e1ax;
                        ev2x_quad_x += e2ax;
                    }
                }
                
                zint_quad_linex += zbx;
                invwint_quad_linex += invwbx;
                for (int pv = 0; pv < pvar_num*4; ++pv)
                {
                    pvar_inv_quad_linex[pv] = pvar_inv_quad_linex[pv] + pvar_bx[pv];
                }
                if (test_edges)
                {
                    ev0x_quad_line += e0bx;
                    ev1x_quad_line += e1bx;
                    ev2x_quad_line += e2bx;
                }
            }
            
            
            // If any pixel in the quad passed coverage test, then shade all of the quad !
            if (coverage_mask)
            {
                // Convert pvar fxp data into proper floats to send to shader stage (drop the guard bits, back to 8.24)
                float quad_inv_pvars[4][MAX_PVARS];
                for (int pv = 0; pv < pvar_num*4; ++pv)
                {
                    if (GPU::interpolation.GetMode(pv) == INTERP_MODE::FLAT)
                    {
                        for (int i = 0; i < 4; ++i)
                            std::memcpy(&quad_inv_pvars[i][pv], &pvar_flat[pv], sizeof(float));
                        continue;
                    }
                    
                    float temp_quad_inv1 = ConvertToFloat(quad_inv_pvarsx[0][pv] >> GUARD_BITS, pvar_exp[pv]);
                    float temp_quad_inv2 = ConvertToFloat(quad_inv_pvarsx[1][pv] >> GUARD_BITS, pvar_exp[pv]);
                    float temp_quad_inv3 = ConvertToFloat(quad_inv_pvarsx[2][pv] >> GUARD_BITS, pvar_exp[pv]);
                    float temp_quad_inv4 = ConvertToFloat(quad_inv_pvarsx[3][pv] >> GUARD_BITS, pvar_exp[pv]);
                    
                    quad_inv_pvars[0][pv] = temp_quad_inv1;
                    quad_inv_pvars[1][pv] = temp_quad_inv2;
                    quad_inv_pvars[2][pv] = temp_quad_inv3;
                    quad_inv_pvars[3][pv] = temp_quad_inv4;
                }
                ShadeTexture(canvas, p, coverage_mask, depths_f18, quad_invwintsx, quad_inv_pvars);
            }
            // ||-------------------------------------------------
            //    QUAD RASTERIZATION
            // ||-------------------------------------------------
            
            
            zintyx += (zax << 1);
            invwintyx += (invwax << 1);
            for (int pv = 0; pv < pvar_num*4; ++pv)
            {
                pvar_invyx[pv] = pvar_invyx[pv] + (pvar_ax[pv] << 1);
            }
            if (test_edges)
            {
                ev0xy += e0ax << 1;
                ev1xy += e1ax << 1;
                ev2xy += e2ax << 1;
            }
        }
        
        zint_linex += (zbx << 1);
        invwint_linex += (invwbx << 1);
        for (int pv = 0; pv < pvar_num*4; ++pv)
        {
            pvar_inv_linex[pv] = pvar_inv_linex[pv] + (pvar_bx[pv] << 1);
        }
        if (test_edges)
        {
            ev0x += e0bx << 1;
            ev1x += e1bx << 1;
            ev2x += e2bx << 1;
        }
    }
    
    tile_min_depth_out_f18 = tile_min_depth_f18;
}
