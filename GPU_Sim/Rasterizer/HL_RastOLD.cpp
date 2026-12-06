

#include "HL_Rasterizer.hpp"

#define hl_rastold_en 0
#if hl_rastold_en

#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <iostream>
#include <stdint.h>
#include <cassert>
#include <cstdint>
#include <random>

//#include "FragmentShader.hpp"
#include "PipelineConf.hpp"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "../HL_Renderer/VertexProcessor.hpp"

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
float fxp24_to_float(int vi)
{
    int n = ((int)(vi & 0xFF000000) >> 24); // (int) is necessary to force an arithmetic right shift
    int f = (vi & 0x00FFFFFF) >> 0;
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
std::vector<uint32_t> hierarchical_zx; // 0.24 format

void InitHierarchicalZ(int viewport_width, int viewport_height)
{
    num_tiles_x = (viewport_width+1) >> SHFT_BLOCK_SIZE;
    num_tiles_y = (viewport_height+1) >> SHFT_BLOCK_SIZE;
    
    // This memory would be limited on real hardware, probably allocate as much as available
    // But for us, we're assuming we always have the memory
    // 640/8 = 80  => 80*80=6400 "tiles" x 4bytes = 25.6kB which is not too bad
    num_tiles = num_tiles_x * num_tiles_y;
    //hierarchical_z.resize(num_tiles);
    hierarchical_zx.resize(num_tiles);
}

void ResetHierarchicalZ()
{
    //std::memset(hierarchical_z.data(), 0, sizeof(hierarchical_z[0]) * num_tiles);
    std::memset(hierarchical_zx.data(), 0, sizeof(hierarchical_zx[0]) * num_tiles);
}

// Rasterizer setup
// Triangle setup
float e0a, e0b, e0c, e1a, e1b, e1c, e2a, e2b, e2c;
int32_t e0ax, e0bx, e0cx, e1ax, e1bx, e1cx, e2ax, e2bx, e2cx;
bool e0tie, e1tie, e2tie;
float area2;
float factor;
// pvar setup
float za, zb, zc;
int32_t zax, zbx, zcx;
float invwa, invwb, invwc;
float invw0, invw1, invw2;
int64_t invw0x, invw1x, invw2x;
int64_t invwax, invwbx, invwcx;
float pvar_a[MAX_PVARS];
float pvar_b[MAX_PVARS];
float pvar_c[MAX_PVARS];
// Format 8.24
int64_t pvar_ax[MAX_PVARS];
int64_t pvar_bx[MAX_PVARS];
int64_t pvar_cx[MAX_PVARS];
//uint32_t pvar_a_exp[MAX_PVARS];
//uint32_t pvar_b_exp[MAX_PVARS];
//uint32_t pvar_c_exp[MAX_PVARS];
uint32_t pvar_exp[MAX_PVARS];

template <int radix>
int32_t FXPMUL_64PREC(int32_t fxp_a, int32_t fxp_b)
{
    int64_t inbetween = 0;
    if (__builtin_mul_overflow(int64_t(fxp_a), int64_t(fxp_b), &inbetween))
    {
        assert(false);
    }
    return (int32_t)(inbetween >> (int64_t)radix);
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

void RasterizeBlocksSubGrid_TEST(Canvas& canvas, std::vector<VertData>& tri_vertices, int pvar_num, int offset, int width, int height)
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
    
    Vec2i v0 = ptsx[0];
    Vec2i v1 = ptsx[1];
    Vec2i v2 = ptsx[2];
    
    // Compute triangle equations
    e0ax = v1.y - v2.y;
    e0bx = v2.x - v1.x;
    int64_t e0cx_a = (int64_t)((int64_t)e0ax * (v1.x + v2.x)) >> 8;
    int64_t e0cx_b = (int64_t)((int64_t)e0bx * (v1.y + v2.y)) >> 8;
    e0cx = (int32_t)(-(e0cx_a + e0cx_b) >> 1);
    e0tie = e0ax != 0 ? e0ax > 0 : e0bx > 0;
    
    e1ax = v2.y - v0.y;
    e1bx = v0.x - v2.x;
    int64_t e1cx_a = ((int64_t)e1ax * (v2.x + v0.x)) >> 8;
    int64_t e1cx_b = ((int64_t)e1bx * (v2.y + v0.y)) >> 8;
    e1cx = (int32_t)(-(e1cx_a + e1cx_b) >> 1);
    e1tie = e1ax != 0 ? e1ax > 0 : e1bx > 0;
    
    e2ax = v0.y - v1.y;
    e2bx = v1.x - v0.x;
    int64_t e2cx_a = ((int64_t)e2ax * (v0.x + v1.x)) >> 8;
    int64_t e2cx_b = ((int64_t)e2bx * (v0.y + v1.y)) >> 8;
    e2cx = (int32_t)(-(e2cx_a + e2cx_b) >> 1);
    e2tie = e2ax != 0 ? e2ax > 0 : e2bx > 0;
    
    e0a = fxp_to_float(e0ax);
    e0b = fxp_to_float(e0bx);
    e0c = fxp_to_float(e0cx);
    e1a = fxp_to_float(e1ax);
    e1b = fxp_to_float(e1bx);
    e1c = fxp_to_float(e1cx);
    e2a = fxp_to_float(e2ax);
    e2b = fxp_to_float(e2bx);
    e2c = fxp_to_float(e2cx);
    
    area2 = e0c + e1c + e2c;
    if (area2 <= 0.000001f) // Triangle is orthogonal to viewing plane, discard
        return;;
    factor = 1.0f / area2;
    uint32_t area2x = e0cx + e1cx + e2cx;
    uint32_t factorx;
//    {
//        int scalex = 24; // fractional part
//        int64_t factorx_scale = ((int64_t)(1.0f * (float)(1 << 24)));
//        factorx = (int64_t)((int64_t)factorx_scale << scalex) / ((int64_t)area2x << 16);
//        //float test_factor = fxp24_to_float(factorx);
//    }
    
    // Bit of a hacky way of doing it without having to convert area2x into 8.24FXP
    int scalex = 8;
    uint32_t factorx_scaled = ((uint32_t)(1.0f * (float)(1 << 24)));
    factorx = (uint32_t)(((uint64_t)factorx_scaled << (uint64_t)scalex) / ((uint64_t)area2x));
    //float test_factor = fxp24_to_float(factorx);
    
    // Compute pvar equations
    float v0z = 1.0f - fxp24_to_float(vertex_a[2].i);
    float v1z = 1.0f - fxp24_to_float(vertex_b[2].i);
    float v2z = 1.0f - fxp24_to_float(vertex_c[2].i);
    int32_t v0zx = (1.0f * (float)(1 << 24)) - (vertex_a[2].i);
    int32_t v1zx = (1.0f * (float)(1 << 24)) - (vertex_b[2].i);
    int32_t v2zx = (1.0f * (float)(1 << 24)) - (vertex_c[2].i);
//    float test_v0z = fxp24_to_float(v0zx);
//    float test_v1z = fxp24_to_float(v1zx);
//    float test_v2z = fxp24_to_float(v2zx);
    
    // Format 0.24 for v0w (Only the mantissa is carried, the exponent is saved for later reconstitution)
    // Since z could be >255, then it might not be enough with a 32bit format
    float v0w = vertex_a[3].f;
    float v1w = vertex_b[3].f;
    float v2w = vertex_c[3].f;
    //FloatParts v0w_fparts = ExtractFloat(v0w);
    //FloatParts v1w_fparts = ExtractFloat(v1w);
    //FloatParts v2w_fparts = ExtractFloat(v2w);
    
    //int32_t v0wx = (vertex_a[3].f * (float)(1 << 24));
    //int32_t v1wx = (vertex_b[3].f * (float)(1 << 24));
    //int32_t v2wx = (vertex_c[3].f * (float)(1 << 24));
    
    za = factor * (v0z * e0a + v1z * e1a + v2z * e2a);
    zb = factor * (v0z * e0b + v1z * e1b + v2z * e2b);
    zc = factor * (v0z * e0c + v1z * e1c + v2z * e2c);
//    assert(!std::isnan(za));
//    assert(!std::isnan(zb));
//    assert(!std::isnan(zc));
    
    int64_t za_pre = (FXPMUL_128PREC<24>(v0zx, (int64_t)e0ax << 16) + FXPMUL_128PREC<24>(v1zx, (int64_t)e1ax << 16) + FXPMUL_128PREC<24>(v2zx, (int64_t)e2ax << 16));
    int64_t zb_pre = (FXPMUL_128PREC<24>(v0zx, (int64_t)e0bx << 16) + FXPMUL_128PREC<24>(v1zx, (int64_t)e1bx << 16) + FXPMUL_128PREC<24>(v2zx, (int64_t)e2bx << 16));
    int64_t zc_pre = (FXPMUL_128PREC<24>(v0zx, (int64_t)e0cx << 16) + FXPMUL_128PREC<24>(v1zx, (int64_t)e1cx << 16) + FXPMUL_128PREC<24>(v2zx, (int64_t)e2cx << 16));
    zax = FXPMUL_128PREC<24>((int64_t)factorx, za_pre);
    //float zax_test = fxp24_to_float2(zax);
    zbx = FXPMUL_128PREC<24>((int64_t)factorx, zb_pre);
    //float zbx_test = fxp24_to_float2(zbx);
    zcx = FXPMUL_128PREC<24>((int64_t)factorx, zc_pre);
    //float zcx_test = fxp24_to_float2(zcx);

    // TODO: Need to implement reciprocal in FXP format
    invw0 = 1.0f / v0w;
    invw1 = 1.0f / v1w;
    invw2 = 1.0f / v2w;
    invw0x = (int64_t)(invw0 * (float)(1 << 24));
    invw1x = (int64_t)(invw1 * (float)(1 << 24));
    invw2x = (int64_t)(invw2 * (float)(1 << 24));

    invwa = factor * (invw0 * e0a + invw1 * e1a + invw2 * e2a);
    invwb = factor * (invw0 * e0b + invw1 * e1b + invw2 * e2b);
    invwc = factor * (invw0 * e0c + invw1 * e1c + invw2 * e2c);
    
    int64_t invw0x_e0ax = FXPMUL_128PREC<24>(invw0x, (int64_t)e0ax << 16);
    int64_t invw1x_e1ax = FXPMUL_128PREC<24>(invw1x, (int64_t)e1ax << 16);
    int64_t invw2x_e2ax = FXPMUL_128PREC<24>(invw2x, (int64_t)e2ax << 16);
    int64_t invw0x_e0bx = FXPMUL_128PREC<24>(invw0x, (int64_t)e0bx << 16);
    int64_t invw1x_e1bx = FXPMUL_128PREC<24>(invw1x, (int64_t)e1bx << 16);
    int64_t invw2x_e2bx = FXPMUL_128PREC<24>(invw2x, (int64_t)e2bx << 16);
    int64_t invw0x_e0cx = FXPMUL_128PREC<24>(invw0x, (int64_t)e0cx << 16);
    int64_t invw1x_e1cx = FXPMUL_128PREC<24>(invw1x, (int64_t)e1cx << 16);
    int64_t invw2x_e2cx = FXPMUL_128PREC<24>(invw2x, (int64_t)e2cx << 16);
    
    int64_t invwa_pre = (invw0x_e0ax + invw1x_e1ax + invw2x_e2ax);
    int64_t invwb_pre = (invw0x_e0bx + invw1x_e1bx + invw2x_e2bx);
    int64_t invwc_pre = (invw0x_e0cx + invw1x_e1cx + invw2x_e2cx);
    invwax = (int64_t)FXPMUL_128PREC<24>((int64_t)factorx, invwa_pre);
    //float zax_test = fxp24_to_float2(zax);
    invwbx = (int64_t)FXPMUL_128PREC<24>((int64_t)factorx, invwb_pre);
    //float zbx_test = fxp24_to_float2(zbx);
    invwcx = (int64_t)FXPMUL_128PREC<24>((int64_t)factorx, invwc_pre);
    float invwax_test = fxp24_to_float2(invwax);
    float invwbx_test = fxp24_to_float2(invwbx);
    float invwcx_test = fxp24_to_float2(invwcx);
    assert(std::abs(invwax_test - invwa) < std::abs(0.01f*invwa) || std::abs(invwax_test - invwa) < 0.001f);
    assert(std::abs(invwbx_test - invwb) < std::abs(0.01f*invwb) || std::abs(invwbx_test - invwb) < 0.001f);
    assert(std::abs(invwcx_test - invwc) < std::abs(0.01f*invwc) || std::abs(invwcx_test - invwc) < 0.001f);

    for (int pv = 0; pv < pvar_num*4; ++pv)
    {
        pvar_a[pv] = factor * (vertex_a[4+pv].f * invw0 * e0a + vertex_b[4+pv].f * invw1 * e1a + vertex_c[4+pv].f * invw2 * e2a);
        pvar_b[pv] = factor * (vertex_a[4+pv].f * invw0 * e0b + vertex_b[4+pv].f * invw1 * e1b + vertex_c[4+pv].f * invw2 * e2b);
        pvar_c[pv] = factor * (vertex_a[4+pv].f * invw0 * e0c + vertex_b[4+pv].f * invw1 * e1c + vertex_c[4+pv].f * invw2 * e2c);
    }
    //float test1 = ConvertToFloat(0x1000000, 127);
    //float test2 = fxp24_to_float2(0x1000000);
    for (int pv = 0; pv < pvar_num*4; ++pv)
    {
//        float vertex_af = vertex_a[4+pv].f;
//        float vertex_bf = vertex_b[4+pv].f;
//        float vertex_cf = vertex_c[4+pv].f;
        FloatParts pvar_va_fp = ExtractFloat(vertex_a[4+pv].f);
        FloatParts pvar_vb_fp = ExtractFloat(vertex_b[4+pv].f);
        FloatParts pvar_vc_fp = ExtractFloat(vertex_c[4+pv].f);
        //if (vertex_a[4+pv].f == 0.0f) pvar_va_fp.exponent = 127;
        //if (vertex_b[4+pv].f == 0.0f) pvar_vb_fp.exponent = 127;
        //if (vertex_c[4+pv].f == 0.0f) pvar_vc_fp.exponent = 127;
        
        // Convert only mantissa into 8.24 FXP format
        int32_t pvara_mantx = (int32_t)pvar_va_fp.mantissa;
        int32_t pvarb_mantx = (int32_t)pvar_vb_fp.mantissa;
        int32_t pvarc_mantx = (int32_t)pvar_vc_fp.mantissa;
        // 23-bit mantissa to 24-bit mantissa (8.24 format)
        pvara_mantx <<= 1;
        pvarb_mantx <<= 1;
        pvarc_mantx <<= 1;
        // Add the implicit 1 to the mantissa
        if (pvar_va_fp.exponent != 0)
            pvara_mantx |= 0x1000000;
        if (pvar_vb_fp.exponent != 0)
            pvarb_mantx |= 0x1000000;
        if (pvar_vc_fp.exponent != 0)
            pvarc_mantx |= 0x1000000;
        // Format is signed, therefore apply 2s complement if sign is set
        pvara_mantx *= ((int32_t)pvar_va_fp.sign == 1 ? -1 : 1);
        pvarb_mantx *= ((int32_t)pvar_vb_fp.sign == 1 ? -1 : 1);
        pvarc_mantx *= ((int32_t)pvar_vc_fp.sign == 1 ? -1 : 1);
        // Save the exponent for later reconstitution
        int32_t max_exponent = std::max(pvar_va_fp.exponent, std::max(pvar_vb_fp.exponent, pvar_vc_fp.exponent));
        int32_t exp_diffa = pvar_va_fp.exponent - max_exponent;
        int32_t exp_diffb = pvar_vb_fp.exponent - max_exponent;
        int32_t exp_diffc = pvar_vc_fp.exponent - max_exponent;
        pvar_exp[pv] = max_exponent;
        //pvar_b_exp[pv] = pvar_vb_fp.exponent;
        //pvar_c_exp[pv] = pvar_vc_fp.exponent;
        
        // Adjust the mantissas to align with the largest exponent range (so that additions and subtractions work)
        assert(exp_diffa <= 0);
        assert(exp_diffb <= 0);
        assert(exp_diffc <= 0);
        assert(exp_diffa <= 32); // Because otherwise that is apparently undefined behaviour... How hard would it be to mask the number to just 0 in that case ?! Thanks for nothing x86
        // gipitee is saying something like the shift amount is %32 on some hardware.. so we get weird results when the exponent is 0 and therefore the gap between exponents is too large.
        assert(exp_diffb <= 32);
        assert(exp_diffc <= 32);
        if (exp_diffa < 0)
            pvara_mantx >>= (-exp_diffa);
        if (exp_diffb < 0)
            pvarb_mantx >>= (-exp_diffb);
        if (exp_diffc < 0)
            pvarc_mantx >>= (-exp_diffc);
        
        
        
        //float just1 = ConvertToFloat(0x800000, 0);
        float testaf = ConvertToFloat(pvara_mantx, pvar_exp[pv]);
        float testbf = ConvertToFloat(pvarb_mantx, pvar_exp[pv]);
        float testcf = ConvertToFloat(pvarc_mantx, pvar_exp[pv]);
        //float testafgpt = Convert8_24_to_ieee(pvara_mantx, pvar_a_exp[pv]);
        //float testbfgpt = Convert8_24_to_ieee(pvarb_mantx, pvar_b_exp[pv]);
        //float testcfgpt = Convert8_24_to_ieee(pvarc_mantx, pvar_c_exp[pv]);
//        float testaf = fxp24_to_float2(pvara_mantx);
//        float testbf = fxp24_to_float2(pvarb_mantx);
//        float testcf = fxp24_to_float2(pvarc_mantx);
        assert(std::abs(testaf - vertex_a[4+pv].f) < 0.001f);
        assert(std::abs(testbf - vertex_b[4+pv].f) < 0.001f);
        assert(std::abs(testcf - vertex_c[4+pv].f) < 0.001f);
        
        float ax = fxp24_to_float2(invw0x_e0ax);
        float bx = fxp24_to_float2(invw1x_e1ax);
        float cx = fxp24_to_float2(invw2x_e2ax);
        float test1 = invw0*e0a;
        float test2 = invw1*e1a;
        float test3 = invw2*e2a;
        assert(std::abs(ax - test1) < 0.0001f);
        assert(std::abs(bx - test2) < 0.0001f);
        assert(std::abs(cx - test3) < 0.0001f);
        
        int64_t pvara_pre = FXPMUL_128PREC<24>(pvara_mantx, (int64_t)invw0x_e0ax) + FXPMUL_128PREC<24>(pvarb_mantx, (int64_t)invw1x_e1ax) + FXPMUL_128PREC<24>(pvarc_mantx, (int64_t)invw2x_e2ax);
        int64_t pvarb_pre = FXPMUL_128PREC<24>(pvara_mantx, (int64_t)invw0x_e0bx) + FXPMUL_128PREC<24>(pvarb_mantx, (int64_t)invw1x_e1bx) + FXPMUL_128PREC<24>(pvarc_mantx, (int64_t)invw2x_e2bx);
        int64_t pvarc_pre = FXPMUL_128PREC<24>(pvara_mantx, (int64_t)invw0x_e0cx) + FXPMUL_128PREC<24>(pvarb_mantx, (int64_t)invw1x_e1cx) + FXPMUL_128PREC<24>(pvarc_mantx, (int64_t)invw2x_e2cx);
        
//        float pre_test1 = vertex_a[4+pv].f * invw0 * e0a;
//        float pre_test2 = vertex_b[4+pv].f * invw1 * e1a;
//        float pre_test3 = vertex_c[4+pv].f * invw2 * e2a;
//        float testaf1 = ConvertToFloat((int32_t)FXPMUL_128PREC<24>(pvara_mantx, (int64_t)invw0x_e0ax), pvar_exp[pv]);
//        float testaf2 = ConvertToFloat((int32_t)FXPMUL_128PREC<24>(pvarb_mantx, (int64_t)invw1x_e1ax), pvar_exp[pv]);
//        float testaf3 = ConvertToFloat((int32_t)FXPMUL_128PREC<24>(pvarc_mantx, (int64_t)invw2x_e2ax), pvar_exp[pv]);
//        //float testbf2 = ConvertToFloat(pvarb_mantx, pvar_b_exp[pv]);
//        //float testcf2 = ConvertToFloat(pvarc_mantx, pvar_c_exp[pv]);
//
//        float pre_test4 = vertex_a[4+pv].f * invw0 * e0c;
//        float pre_test5 = vertex_b[4+pv].f * invw1 * e1c;
//        float pre_test6 = vertex_c[4+pv].f * invw2 * e2c;
//        float testaf4 = ConvertToFloat((int64_t)FXPMUL_128PREC<24>(pvara_mantx, (int64_t)invw0x_e0cx), pvar_exp[pv]);
//        float testaf5 = ConvertToFloat((int64_t)FXPMUL_128PREC<24>(pvarb_mantx, (int64_t)invw1x_e1cx), pvar_exp[pv]);
//        float testaf6 = ConvertToFloat((int64_t)FXPMUL_128PREC<24>(pvarc_mantx, (int64_t)invw2x_e2cx), pvar_exp[pv]);
        
        pvar_ax[pv] = (int64_t)FXPMUL_128PREC<24>((int64_t)factorx, pvara_pre);
        pvar_bx[pv] = (int64_t)FXPMUL_128PREC<24>((int64_t)factorx, pvarb_pre);
        pvar_cx[pv] = (int64_t)FXPMUL_128PREC<24>((int64_t)factorx, pvarc_pre);
        
        float pvar_ax_test = ConvertToFloat(pvar_ax[pv], pvar_exp[pv]);
        float pvar_bx_test = ConvertToFloat(pvar_bx[pv], pvar_exp[pv]);
        float pvar_cx_test = ConvertToFloat(pvar_cx[pv], pvar_exp[pv]);
        assert(std::abs(pvar_ax_test - pvar_a[pv]) <= std::abs(0.01f*pvar_a[pv]) || std::abs(pvar_ax_test - pvar_a[pv]) <= 0.01f);
        assert(std::abs(pvar_bx_test - pvar_b[pv]) <= std::abs(0.01f*pvar_b[pv]) || std::abs(pvar_bx_test - pvar_b[pv]) <= 0.01f);
        assert(std::abs(pvar_cx_test - pvar_c[pv]) <= std::abs(0.01f*pvar_c[pv]) || std::abs(pvar_cx_test - pvar_c[pv]) <= 0.01f);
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
    bboxmax.x = std::max(scissor_x, std::min(bboxmax.x, scissor_maxx));
    bboxmax.y = std::max(scissor_y, std::min(bboxmax.y, scissor_maxy));
    
    uint32_t minX = bboxmin.x & ~(BLOCK_SIZE - 1);
    uint32_t maxX = bboxmax.x & ~(BLOCK_SIZE - 1);
    uint32_t minY = bboxmin.y & ~(BLOCK_SIZE - 1);
    uint32_t maxY = bboxmax.y & ~(BLOCK_SIZE - 1);
    
    // Because the grid size is a power of 2, this means that when we align with the subgrid, we also align with the quad grid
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
    
    
    uint32_t tile_startX = minX >> SHFT_BLOCK_SIZE; // (minX / BLOCK_SIZE)
    uint32_t tileX = tile_startX;
    uint32_t tileY = minY >> SHFT_BLOCK_SIZE; // (minY / BLOCK_SIZE)
    
    // xfx and yfx are eval points at middle of the pixel
    int32_t xfx = (minX << 8) | (1 << 7);
    int32_t yfx = (minY << 8) | (1 << 7);
    
    int32_t e0ax_s = (e0ax << SHFT_BLOCK_SIZE); // (e0ax * (BLOCK_SIZE << 8))
    int32_t e1ax_s = (e1ax << SHFT_BLOCK_SIZE);
    int32_t e2ax_s = (e2ax << SHFT_BLOCK_SIZE);
    int32_t e0bx_s = (e0bx << SHFT_BLOCK_SIZE);
    int32_t e1bx_s = (e1bx << SHFT_BLOCK_SIZE);
    int32_t e2bx_s = (e2bx << SHFT_BLOCK_SIZE);
    int64_t zax_s = ((int64_t)zax << SHFT_BLOCK_SIZE);
    int64_t zbx_s = ((int64_t)zbx << SHFT_BLOCK_SIZE);
    //int64_t zcx_s = ((int64_t)zcx << SHFT_BLOCK_SIZE);
    int64_t invwax_s = ((int64_t)invwax << SHFT_BLOCK_SIZE);
    int64_t invwbx_s = ((int64_t)invwbx << SHFT_BLOCK_SIZE);
    int64_t pvarax_s[MAX_PVARS];
    int64_t pvarbx_s[MAX_PVARS];
    for (int pv = 0; pv < MAX_PVARS; ++pv)
    {
        pvarax_s[pv] = ((int64_t)pvar_ax[pv] << SHFT_BLOCK_SIZE);
        pvarbx_s[pv] = ((int64_t)pvar_bx[pv] << SHFT_BLOCK_SIZE);
    }
    
    int32_t e0ax_s_m1 = e0ax_s - e0ax;
    int32_t e1ax_s_m1 = e1ax_s - e1ax;
    int32_t e2ax_s_m1 = e2ax_s - e2ax;
    int32_t e0bx_s_m1 = e0bx_s - e0bx;
    int32_t e1bx_s_m1 = e1bx_s - e1bx;
    int32_t e2bx_s_m1 = e2bx_s - e2bx;
    int64_t zax_s_m1 = zax_s - (int64_t)zax;
    int64_t zbx_s_m1 = zbx_s - (int64_t)zbx;
    //int32_t zcx_s_m1 = zcx_s - (int32_t)zcx;
    //int64_t invwax_s_m1 = invwax_s - (int64_t)invwax;
    //int64_t invwbx_s_m1 = invwbx_s - (int64_t)invwbx;
    
    int32_t e00v0x = (int32_t)(((int64_t)e0ax * xfx >> 8) + ((int64_t)e0bx * yfx >> 8)) + e0cx;
    int32_t e00v1x = (int32_t)(((int64_t)e1ax * xfx >> 8) + ((int64_t)e1bx * yfx >> 8)) + e1cx;
    int32_t e00v2x = (int32_t)(((int64_t)e2ax * xfx >> 8) + ((int64_t)e2bx * yfx >> 8)) + e2cx;
    int64_t z00x   = (int64_t)(((int64_t)zax * (int64_t)xfx >> 8) + ((int64_t)zbx * (int64_t)yfx >> 8)) + (int64_t)zcx;
    int64_t invw00x = (int64_t)(((int64_t)invwax * (int64_t)xfx >> 8) + ((int64_t)invwbx * (int64_t)yfx >> 8)) + (int64_t)invwcx;
    
    int64_t pvar00x[MAX_PVARS];
    for (int pv = 0; pv < MAX_PVARS; ++pv)
    {
        pvar00x[pv] = (int64_t)(((int64_t)pvar_ax[pv] * (int64_t)xfx >> 8) + ((int64_t)pvar_bx[pv] * (int64_t)yfx >> 8)) + (int64_t)pvar_cx[pv];
    }
    
    int32_t e01v0x = e00v0x + e0bx_s_m1;
    int32_t e01v1x = e00v1x + e1bx_s_m1;
    int32_t e01v2x = e00v2x + e2bx_s_m1;
    int64_t z01x   = z00x + zbx_s_m1;

    int32_t e10v0x = e00v0x + e0ax_s_m1;
    int32_t e10v1x = e00v1x + e1ax_s_m1;
    int32_t e10v2x = e00v2x + e2ax_s_m1;
    int64_t z10x   = z00x + zax_s_m1;
    
//    int32_t e11v0x = e10v0x + e0ax_s_m1;
//    int32_t e11v1x = e10v1x + e1ax_s_m1;
//    int32_t e11v2x = e10v2x + e2ax_s_m1;
//    int64_t z11x   = z10x + zax_s_m1;
    int32_t e11v0x = e10v0x + e0bx_s_m1;
    int32_t e11v1x = e10v1x + e1bx_s_m1;
    int32_t e11v2x = e10v2x + e2bx_s_m1;
    int64_t z11x   = z10x + zbx_s_m1;
    
    uint32_t stepsX = ((maxX - minX) >> SHFT_BLOCK_SIZE) + 1; // ((maxX - minX) / BLOCK_SIZE + 1)
    uint32_t stepsY = ((maxY - minY) >> SHFT_BLOCK_SIZE) + 1; // ((maxY - minY) / BLOCK_SIZE + 1)
//    stepsX -= 1;
//    stepsY -= 1;
    
    // for (int i = 0; i < stepsX * stepsY; ++i)
    for (uint32_t by = 0; by < stepsY; ++by)
    {
        int32_t e00v0xy = e00v0x;
        int32_t e00v1xy = e00v1x;
        int32_t e00v2xy = e00v2x;
        int64_t z00xy = z00x;
        int64_t invw00xy = invw00x;
        int64_t pvar00xy[MAX_PVARS];
        std::memcpy(pvar00xy, pvar00x, sizeof(pvar00x[0])*MAX_PVARS);
        int64_t pvar00xy_adj[MAX_PVARS];
        std::memcpy(pvar00xy_adj, pvar00x, sizeof(pvar00x[0])*MAX_PVARS);
        
        int32_t e01v0xy = e01v0x;
        int32_t e01v1xy = e01v1x;
        int32_t e01v2xy = e01v2x;
        int64_t z01xy = z01x;

        int32_t e10v0xy = e10v0x;
        int32_t e10v1xy = e10v1x;
        int32_t e10v2xy = e10v2x;
        int64_t z10xy = z10x;

        int32_t e11v0xy = e11v0x;
        int32_t e11v1xy = e11v1x;
        int32_t e11v2xy = e11v2x;
        int64_t z11xy = z11x;
        
        
        
        for(uint32_t bx = 0; bx < stepsX; ++bx)
        {
            int x = minX + (bx << SHFT_BLOCK_SIZE); // (minX + (bx * BLOCK_SIZE))
            int y = minY + (by << SHFT_BLOCK_SIZE);
            
//            float xf = (float)x + 0.5f;
//            float yf = (float)y + 0.5f;
            float xf = (float)std::max(x, bboxmin.x) + 0.5f;
            float yf = (float)std::max(y, bboxmin.y) + 0.5f;
            float xf_woclamp = (float)x + 0.5f;
            float yf_woclamp = (float)y + 0.5f;
            float xf_woclamp_err = xf - xf_woclamp;
            float yf_woclamp_err = yf - yf_woclamp;
            
            // P.X, P.Y format 8.24
            uint32_t tile_startx = std::max<uint32_t>(x, bboxmin.x); // Not aligned with the quad grid !
            uint32_t tile_starty = std::max<uint32_t>(y, bboxmin.y); // This actual pixel value of start of triangle
            
            int64_t xx = (int64_t)((int64_t)tile_startx << 24) + 0x800000;
            int64_t yx = (int64_t)((int64_t)tile_starty << 24) + 0x800000;
//            int64_t xx = ((int64_t)x << 24) + 0x800000;
//            int64_t yx = ((int64_t)y << 24) + 0x800000;
            float xxf = fxp24_to_float2(xx-0x800000);
            float yxf = fxp24_to_float2(yx-0x800000);
            
            int64_t x2 = (int64_t)((int64_t)x << 24);
            int64_t y2 = (int64_t)((int64_t)y << 24);
            float xf2 = fxp24_to_float2(x2);
            float yf2 = fxp24_to_float2(y2);
            int64_t xx_adj = (xx-0x800000) - x2;
            int64_t yx_adj = (yx-0x800000) - y2;
            float xx_adjf = fxp24_to_float2(xx_adj);
            float yx_adjf = fxp24_to_float2(yx_adj);
            
            float tile_xmaxf = (float)std::min((x+BLOCK_SIZE-1), bboxmax.x) + 0.5f;
            float tile_ymaxf = (float)std::min((y+BLOCK_SIZE-1), bboxmax.y) + 0.5f;
            // Format 8.24 fixed point
            int64_t tile_xmaxx = (int64_t)((int64_t)std::min<int64_t>((x+BLOCK_SIZE-1), bboxmax.x) << 24) + 0x800000;
            int64_t tile_ymaxx = (int64_t)((int64_t)std::min<int64_t>((y+BLOCK_SIZE-1), bboxmax.y) << 24) + 0x800000;
            
            
            int64_t tile_xmaxx_adj = (tile_xmaxx-0x800000) - ((int64_t)(x+BLOCK_SIZE-1) << 24);
            int64_t tile_ymaxx_adj = (tile_ymaxx-0x800000) - ((int64_t)(y+BLOCK_SIZE-1) << 24);
            float tile_xmaxx_adjf = fxp24_to_float2(tile_xmaxx_adj);
            float tile_ymaxx_adjf = fxp24_to_float2(tile_ymaxx_adj);
            
//            float test1 = za * xf;
//            int64_t res = FXPMUL_128PREC<24>(zax, xx);
//            float test1x = fxp24_to_float(res);
            
            uint32_t block_startx_adj = tile_startx & 0x1; // Need to go back 1 pixel in x
            uint32_t block_starty_adj = tile_starty & 0x1; // Need to go back 1 pixel in y
            uint32_t block_startx = tile_startx & ~0x1;
            uint32_t block_starty = tile_starty & ~0x1;
            assert((block_startx & 0x1) == 0); // Should always be aligned with the quad grid
            assert((block_starty & 0x1) == 0);
            
            
            float invwint = invwa * xf + invwb * yf + invwc;
            int64_t invwintx = (int64_t)FXPMUL_128PREC<24>(invwax, xx) + (int64_t)FXPMUL_128PREC<24>(invwbx, yx) + (int64_t)invwcx;
            float invwint_xf = fxp24_to_float2(invwintx);
            assert(std::abs(invwint - invwint_xf) < 0.01f);
            
            
            int64_t invw00xy_adj = invw00xy + FXPMUL_128PREC<24>(invwax, xx_adj) + FXPMUL_128PREC<24>(invwbx, yx_adj);
            float invw00xy_adjf = fxp24_to_float2(invw00xy_adj);
            assert(std::abs(invwint - invw00xy_adjf) < 0.01f);
            
            
            
            for (int pv = 0; pv < MAX_PVARS; ++pv)
            {
                float pvar = pvar_a[pv] * xf + pvar_b[pv] * yf + pvar_c[pv];
                int64_t pvarx = (int64_t)FXPMUL_128PREC<24>(pvar_ax[pv], xx) + (int64_t)FXPMUL_128PREC<24>(pvar_bx[pv], yx) + (int64_t)pvar_cx[pv];
                float pvarxf = ConvertToFloat(pvarx, pvar_exp[pv]);
                assert(std::abs(pvar - pvarxf) < std::abs(0.01f*pvar) || std::abs(pvar - pvarxf) < 0.01f);
                
                int64_t pvar00xy_adj_t = pvar00xy[pv] + FXPMUL_128PREC<24>(pvar_ax[pv], xx_adj) + FXPMUL_128PREC<24>(pvar_bx[pv], yx_adj);
                
                pvar00xy_adj[pv] = pvar00xy_adj_t;
                
                float pvar00xf_adjf = ConvertToFloat(pvar00xy_adj_t, pvar_exp[pv]);
                assert(std::abs(pvar - pvar00xf_adjf) < std::abs(0.01f*pvar) || std::abs(pvar - pvar00xf_adjf) < 0.01f);
            }
            
            
            // Test hierarchical Z - Compare against 4 corners of the tile (For convex geometry this is enough)
//            float zint1 = za * xf +             zb * yf +             zc;
//            float zint2 = za * tile_xmaxf +     zb * yf +             zc;
//            float zint3 = za * xf +             zb * tile_ymaxf +     zc;
//            float zint4 = za * tile_xmaxf +     zb * tile_ymaxf +     zc;
            
//            float zint1_woclamp = za * xf_woclamp +     zb * yf_woclamp +     zc;
//            float zint2_woclamp = za * tile_xmaxf +     zb * yf_woclamp +     zc;
//            float zint3_woclamp = za * xf_woclamp +     zb * tile_ymaxf +     zc;
//            float zint4_woclamp = za * tile_xmaxf +     zb * tile_ymaxf +     zc;
            // Fixed-point hierarchical Z values
            // Z00
            
            // Adjust according to minx/miny clipping
            int64_t zint1x = (int64_t)FXPMUL_128PREC<24>(zax, xx) + (int64_t)FXPMUL_128PREC<24>(zbx, yx) + (int64_t)zcx;
            int64_t z00xy_adj = z00xy + FXPMUL_128PREC<24>(zax, xx_adj) + FXPMUL_128PREC<24>(zbx, yx_adj);
            //assert(zint1x == z00xy);
            assert(zint1x == z00xy_adj);
            
            // Z10 - Across y (Across a) - right upper corner
            // Adjust according to tilemax clipping
            int64_t zint2x = (int64_t)FXPMUL_128PREC<24>(zax, tile_xmaxx) + (int64_t)FXPMUL_128PREC<24>(zbx, yx) + (int64_t)zcx;
            int64_t z10xy_adj = z10xy + FXPMUL_128PREC<24>(zax, tile_xmaxx_adj);
            // Adjust according to minx/miny clipping
            z10xy_adj = z10xy_adj + FXPMUL_128PREC<24>(zbx, yx_adj);
            //assert(zint2x == z10xy);
            assert(zint2x == z10xy_adj);
            
            // Z01 - Across x -  left-bottom corner
            // Adjust according to tilemax clipping
            int64_t zint3x = (int64_t)FXPMUL_128PREC<24>(zax, xx) + (int64_t)FXPMUL_128PREC<24>(zbx, tile_ymaxx) + (int64_t)zcx;
            int64_t z01xy_adj = z01xy + FXPMUL_128PREC<24>(zbx, tile_ymaxx_adj);
            // Adjust according to minx/miny clipping
            z01xy_adj = z01xy_adj + FXPMUL_128PREC<24>(zax, xx_adj);
            //assert(zint3x == z01xy);
            assert(zint3x == z01xy_adj);
            
            // Z11
            // Adjust according to tilemax clipping
            int64_t zint4x = (int64_t)FXPMUL_128PREC<24>(zax, tile_xmaxx) + (int64_t)FXPMUL_128PREC<24>(zbx, tile_ymaxx) + (int64_t)zcx;
            int64_t z11xy_adj = z11xy + FXPMUL_128PREC<24>(zbx, tile_ymaxx_adj) + FXPMUL_128PREC<24>(zax, tile_xmaxx_adj);
            //assert(zint4x == z11xy);
            assert(zint4x == z11xy_adj);
            
            
            assert(std::abs(zint1x - z00xy_adj) < 1000000);
            assert(std::abs(zint2x - z10xy_adj) < 1000000);
            assert(std::abs(zint3x - z01xy_adj) < 1000000);
            assert(std::abs(zint4x - z11xy_adj) < 1000000);
            zint1x = z00xy_adj;
            zint2x = z10xy_adj;
            zint3x = z01xy_adj;
            zint4x = z11xy_adj;
            
            // Max depth is closest point in tile
            //float max_depth_of_tile = std::max(std::max(zint1, zint2), std::max(zint3, zint4));
            uint32_t max_depth_of_tilex = (uint32_t)std::max(std::max(zint1x, zint2x), std::max(zint3x, zint4x));
            //float test_max_depth = fxp24_to_float(max_depth_of_tilex);
            //if (!std::isnan(max_depth_of_tile))
            //assert((std::abs(test_max_depth-max_depth_of_tile) < 0.001f));
            
            //float prev_min_depth = hierarchical_z[tileY * num_tiles_x + tileX];
            uint32_t prev_min_depthx = hierarchical_zx[tileY * num_tiles_x + tileX];
            //float prev_min_depthxf = fxp24_to_float2(prev_min_depthx);
            //assert(std::abs(prev_min_depth - prev_min_depthxf) < 0.001f);
            //float prev_min_depth = fxp24_to_float2(prev_min_depthx);
            
            //Vec3i test_color = Vec3i(255,0,255);
//            auto RasterizeTest = [](Canvas& canvas, int pvar_num, int offset, Vec2i blockmin, Vec2i bboxmax, Vec3i test_color)->void
//            {
//                float x_max = std::min(blockmin.x + BLOCK_SIZE, bboxmax.x+1);
//                float y_max = std::min(blockmin.y + BLOCK_SIZE, bboxmax.y+1);
//
//                Vec2i p = { blockmin.x, blockmin.y };
//                for (p.y = blockmin.y; p.y < y_max; p.y++)
//                {
//                    for (p.x = blockmin.x; p.x < x_max; p.x++)
//                    {
//                        canvas.draw(p.x, p.y, test_color);
//                    }
//                }
//            };
            //RasterizeTest(canvas, pvar_num, offset, Vec2i(x,y), Vec2i(bboxmax.x, bboxmax.y),Vec3i(255,255,0));
            
            //if (max_depth_of_tile >= prev_min_depth)
            if (max_depth_of_tilex >= prev_min_depthx)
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
                
                //float tile_min_depth = 0.0f; // z-far
                uint32_t tile_min_depthx = 0; // z-far
                
                if (block_startx_adj)
                {
                    z00xy_adj -= zax;
                    invw00xy_adj -= invwax;
                    for (int pv = 0; pv < MAX_PVARS; ++pv)
                        pvar00xy_adj[pv] -= pvar_ax[pv];
                }
                if (block_starty_adj)
                {
                    z00xy_adj -= zbx;
                    invw00xy_adj -= invwbx;
                    for (int pv = 0; pv < MAX_PVARS; ++pv)
                        pvar00xy_adj[pv] -= pvar_bx[pv];
                }
                
                if (result == 0)
                {
                    // Potentially Outside
                    bool e00Same = e00_0 == e00_1 == e00_2;
                    bool e01Same = e01_0 == e01_1 == e01_2;
                    bool e10Same = e10_0 == e10_1 == e10_2;
                    bool e11Same = e11_0 == e11_1 == e11_2;
                    
                    if (!e00Same || !e01Same || !e10Same || !e11Same)
                    {
                        //RasterizeTest(canvas, pvar_num, offset, Vec2i(x,y), Vec2i(bboxmax.x, bboxmax.y),test_color);
                        RasterizeBlockSubGridQuads<true>(canvas, pvar_num, offset, Vec2i(block_startx,block_starty), Vec2i(bboxmax.x, bboxmax.y), z00xy_adj, invw00xy_adj, pvar00xy_adj, tile_min_depthx);
                    }
                }
                else if (result == 4)
                {
                    // Fully covered
                    //RasterizeTest(canvas, pvar_num, offset, Vec2i(x,y), Vec2i(bboxmax.x, bboxmax.y),test_color);
                    RasterizeBlockSubGridQuads<false>(canvas, pvar_num, offset, Vec2i(block_startx,block_starty), Vec2i(bboxmax.x, bboxmax.y), z00xy_adj, invw00xy_adj, pvar00xy_adj, tile_min_depthx);
                }
                else
                {
                    //RasterizeTest(canvas, pvar_num, offset, Vec2i(x,y), Vec2i(bboxmax.x, bboxmax.y),test_color);
                    RasterizeBlockSubGridQuads<true>(canvas, pvar_num, offset, Vec2i(block_startx,block_starty), Vec2i(bboxmax.x, bboxmax.y), z00xy_adj, invw00xy_adj, pvar00xy_adj, tile_min_depthx);
                }
                //tile_min_depthx = tile_min_depth * (float)(1 << 24);
                
                // Check if new tile_min_depth is lower (closer) than what is in the hierarchical Z buffer
                // Also, if triangle was not fully rasterized on the tile, we cannot use
                // the tile_min_depth computed during rasterization
                //if (result == 4 && tile_min_depth > prev_min_depth)
                if (result == 4 && tile_min_depthx > prev_min_depthx)
                {
                    //hierarchical_z[tileY * num_tiles_x + tileX] = tile_min_depth;
                    //tile_min_depthx = (int32_t)(tile_min_depth * (float)(1 << 24));
                    hierarchical_zx[tileY * num_tiles_x + tileX] = tile_min_depthx;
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
void RasterizeBlockSubGridQuads_TEST(Canvas& canvas, int pvar_num, int offset, Vec2i blockmin, Vec2i bboxmax,
                                int64_t zstart, int64_t invwstart, int64_t pvarstart[MAX_PVARS],
                                uint32_t& tile_min_depth_out)
{
    // Every call to rasterize subgrid is snap aligned with the quad grid !
    // What this means is that blockmin values are never odd !
    // Sanity check
    assert((blockmin.x & 0x1) == 0);
    assert((blockmin.y & 0x1) == 0);
    
    //float tile_min_depth = 2.0f;
    //int32_t tile_min_depthx = 2 << 24;
    uint32_t tile_min_depthx = (2 << 24); // 2.0f
    
    int32_t xfx = (blockmin.x << 8) | (1 << 7);
    int32_t yfx = (blockmin.y << 8) | (1 << 7);
    
    int32_t ev0x;
    int32_t ev1x;
    int32_t ev2x;
    if (test_edges)
    {
        ev0x = (int32_t)(((int64_t)e0ax * xfx >> 8) + ((int64_t)e0bx * yfx >> 8)) + e0cx;
        ev1x = (int32_t)(((int64_t)e1ax * xfx >> 8) + ((int64_t)e1bx * yfx >> 8)) + e1cx;
        ev2x = (int32_t)(((int64_t)e2ax * xfx >> 8) + ((int64_t)e2bx * yfx >> 8)) + e2cx;
    }
    
    float xf = (float)blockmin.x + 0.5f;
    float yf = (float)blockmin.y + 0.5f;
    int64_t xx = ((int64_t)blockmin.x << 24) + 0x800000;
    int64_t yx = ((int64_t)blockmin.y << 24) + 0x800000;
    
    float zint_line = za * xf + zb * yf + zc;
    //int64_t zint_linex = FXPMUL_128PREC<24>(zax, xx) + FXPMUL_128PREC<24>(zbx, yx) + zcx;
    //float test_zint_line = fxp24_to_float2(zint_linex);
    int64_t zint_linex = zstart;
    
    
    
    // TODO: This breaks at some point, z is negative -> need to investigate
    //assert(zint_linex >= 0);
    
    //float invwint_line = invwa * xf + invwb * yf + invwc;
    //int32_t invwint_linex = (int32_t)FXPMUL_128PREC<24>(invwax, xx) + (int32_t)FXPMUL_128PREC<24>(invwbx, yx) + (int32_t)invwcx;
    int32_t invwint_linex = (int32_t)invwstart;
    //float wint_line = 1.0f/invwint_line;

    float pvar_inv_line[MAX_PVARS];
    int64_t pvar_inv_linex[MAX_PVARS];
    //float pvar_line[MAX_PVARS];
    for (int pv = 0; pv < pvar_num*4; ++pv)
    {
        pvar_inv_line[pv] = pvar_a[pv] * xf + pvar_b[pv] * yf + pvar_c[pv];
        //pvar_line[pv] = pvar_inv_line[pv] * wint_line;
        //pvar_inv_linex[pv] = (int64_t)FXPMUL_128PREC<24>(pvar_ax[pv], xx) + (int64_t)FXPMUL_128PREC<24>(pvar_bx[pv], yx) + (int64_t)pvar_cx[pv];
        pvar_inv_linex[pv] = pvarstart[pv];
        
        //float pvar_inv_linexf = ConvertToFloat(pvar_inv_linex[pv], pvar_exp[pv]);
        //assert(std::abs(pvar_inv_line[pv] - pvar_inv_linexf) <= std::abs(0.1f*pvar_inv_line[pv]) || std::abs(pvar_inv_line[pv] - pvar_inv_linexf) <= 0.001f);
    }
    
    uint32_t x_max = std::min(blockmin.x + BLOCK_SIZE, bboxmax.x+1);
    uint32_t y_max = std::min(blockmin.y + BLOCK_SIZE, bboxmax.y+1);
    // Make sure that we consider even the last quad if bboxmax ends in it
    if (x_max & 0x1) x_max++;
    if (y_max & 0x1) y_max++;
    
    // Temp memory for each line
    float pvar_invy[MAX_PVARS];
    int64_t pvar_invyx[MAX_PVARS];
    //float pvary[MAX_PVARS];
    
    Vec2i p = { blockmin.x, blockmin.y };
    
    for (p.y = blockmin.y; p.y < y_max; p.y += 2)
    {
        // Copy all the data for a new line
        int32_t ev0xy = ev0x; int32_t ev1xy = ev1x; int32_t ev2xy = ev2x;
        float zinty = zint_line;
        uint32_t zintyx = (uint32_t)zint_linex;
        //float invwinty = invwint_line;
        int32_t invwintyx = invwint_linex;
        
        //float winty = wint_line;
        std::memcpy(pvar_invy, pvar_inv_line, sizeof(pvar_inv_line[0])*MAX_PVARS);
        std::memcpy(pvar_invyx, pvar_inv_linex, sizeof(pvar_inv_linex[0])*MAX_PVARS);
        //std::memcpy(pvary, pvar_line, sizeof(pvar_line[0])*MAX_PVARS);
        
        for (p.x = blockmin.x; p.x < x_max; p.x += 2)
        {
            // ||-------------------------------------------------
            // QUAD RASTERIZATION
            // ||-------------------------------------------------
            
            // Output of quad rasterization
            //float depths[4];
            //std::memset(depths, 0, sizeof(float)*4);
            uint32_t depthsx[4];
            std::memset(depthsx, 0, sizeof(uint32_t)*4);
            //float quad_invwints[4];
            //std::memset(quad_invwints, 1, sizeof(float)*4);
            int32_t quad_invwintsx[4];
            std::memset(quad_invwintsx, 0, sizeof(int32_t)*4);
            
            //float quad_wints[4];
            //std::memset(quad_wints, 0, sizeof(float)*4);
            float quad_inv_pvars[4][MAX_PVARS];
            std::memset(quad_inv_pvars, 0, sizeof(float)*(MAX_PVARS*4));
            int64_t quad_inv_pvarsx[4][MAX_PVARS];
            std::memset(quad_inv_pvarsx, 0, sizeof(int64_t)*(MAX_PVARS*4));
            
            float pvar_inv_quad_line[MAX_PVARS];
            //float pvar_quad_line[MAX_PVARS];
            int64_t pvar_inv_quad_linex[MAX_PVARS];
            
            float pvar_inv_quad_x[MAX_PVARS];
            //float pvar_quad_x[MAX_PVARS];
            int64_t pvar_inv_quad_xx[MAX_PVARS];
            
            int32_t ev0x_quad_line = ev0xy; int32_t ev1x_quad_line = ev1xy; int32_t ev2x_quad_line = ev2xy;
            float zint_quad_line = zinty;
            uint32_t zint_quad_linex = zintyx;
            //float invwint_quad_line = invwinty;
            int32_t invwint_quad_linex = invwintyx;
            
            //float wint_quad_line = winty;
            std::memcpy(pvar_inv_quad_line, pvar_invy, sizeof(pvar_invy[0])*MAX_PVARS);
            //std::memcpy(pvar_quad_line, pvary, sizeof(pvary[0])*MAX_PVARS);
            std::memcpy(pvar_inv_quad_linex, pvar_invyx, sizeof(pvar_invyx[0])*MAX_PVARS);
            
            // p.x and p.y are position of a quad
            uint8_t coverage_mask = 0;
            for (int qy = 0; qy < 2; ++qy)
            {
                int32_t ev0x_quad_x = ev0x_quad_line; int32_t ev1x_quad_x = ev1x_quad_line; int32_t ev2x_quad_x = ev2x_quad_line;
                float zint_quad_x = zint_quad_line;
                uint32_t zint_quad_xx = zint_quad_linex;
                //float invwint_quad_x = invwint_quad_line;
                int32_t invwint_quad_xx = invwint_quad_linex;
                
                //float wint_quad_x = wint_quad_line;
                std::memcpy(pvar_inv_quad_x, pvar_inv_quad_line, sizeof(pvar_inv_quad_line[0])*MAX_PVARS);
                //std::memcpy(pvar_quad_x, pvar_quad_line, sizeof(pvar_quad_line[0])*MAX_PVARS);
                std::memcpy(pvar_inv_quad_xx, pvar_inv_quad_linex, sizeof(pvar_inv_quad_linex[0])*MAX_PVARS);
                
                for (int qx = 0; qx < 2; ++qx)
                {
                    // Do coverage test
                    //shade_fragment(canvas, p+Vec2i(qx,qy), zint_quad_x, invwint_quad_x, pvar_quad_x);
                    if (!test_edges ||
                        ((ev0x_quad_x > 0 || (ev0x_quad_x == 0 && e0tie)) &&
                         (ev1x_quad_x > 0 || (ev1x_quad_x == 0 && e1tie)) &&
                         (ev2x_quad_x > 0 || (ev2x_quad_x == 0 && e2tie))))
                    {
                        Vec2i frag_pos = p + Vec2i(qx,qy);
                        float fpz_test = fxp24_to_float2(zint_quad_xx);
                        float fpz = zint_quad_x;
                        assert(std::abs(fpz_test - fpz) < 0.001f);
                        uint32_t fpzx = zint_quad_xx;
                        
                        
//                      // Z-clamp
                        //if (fpz < 0.0f) continue;
                        //if (fpz > 1.0f) continue;
                        if (fpzx <= 0) continue;
                        if (fpzx >= 0x1000000) continue;
                        
                        
                        //float cur_depth = canvas.depth_buffer[frag_pos.y][frag_pos.x];
                        uint32_t cur_depthx = canvas.depth_bufferx[frag_pos.y][frag_pos.x];
                        if (cur_depthx < fpzx)
                        {
                            // Fragment is inside edge equations + valid depth
                            // coverage_mask |= cur_mask;
                            coverage_mask |= 1 << (qx + (qy << 1));
                            // Update the depth
                            // Kindof a hack, this should not be updated here - even if the coverage did pass !
                            //canvas.depth_buffer[frag_pos.y][frag_pos.x] = fpz;
                            canvas.depth_bufferx[frag_pos.y][frag_pos.x] = fpzx;
                            
                            //shade_fragment(canvas, frag_pos, fpz, invwint_quad_x, pvar_quad_x);
                            uint8_t index = qx + (qy << 1);
                            depthsx[index] = fpzx;
                            
                            //quad_invwints[index] = invwint_quad_x;
                            quad_invwintsx[index] = invwint_quad_xx;
                            
                            //quad_wints[index] = wint_quad_x;
                            //std::memcpy(quad_inv_pvars[index], pvar_quad_x, sizeof(pvar_quad_x[0])*MAX_PVARS);
                            std::memcpy(quad_inv_pvars[index], pvar_inv_quad_x, sizeof(pvar_inv_quad_x[0])*MAX_PVARS);
                            
                            std::memcpy(quad_inv_pvarsx[index], pvar_inv_quad_xx, sizeof(pvar_inv_quad_xx[0])*MAX_PVARS);
                            
                            //tile_min_depthx = std::min<uint32_t>(tile_min_depthx, fpzx);
//                            tile_min_depth = std::min<uint32_t>(tile_min_depth, fpz);
                            //tile_min_depth = std::min<float>(tile_min_depth, fpz);
                            tile_min_depthx = std::min<uint32_t>(tile_min_depthx, fpzx);
                        }
                        
                    }
                    
                    zint_quad_x += za;
                    zint_quad_xx += zax;
                    
                    //invwint_quad_x += invwa;
                    invwint_quad_xx += invwax;
                    
                    //wint_quad_x = 1.0f/invwint_quad_x;
                    for (int pv = 0; pv < pvar_num*4; ++pv)
                    {
                        pvar_inv_quad_x[pv] = pvar_inv_quad_x[pv] + (pvar_a[pv]);
                        //pvar_quad_x[pv] = pvar_inv_quad_x[pv] * wint_quad_x;
                        pvar_inv_quad_xx[pv] = pvar_inv_quad_xx[pv] + pvar_ax[pv];
                    }
                    if (test_edges)
                    {
                        ev0x_quad_x += e0ax;
                        ev1x_quad_x += e1ax;
                        ev2x_quad_x += e2ax;
                    }
                }
                
                zint_quad_line += zb;
                zint_quad_linex += zbx;
                
                //invwint_quad_line += invwb;
                invwint_quad_linex += invwbx;
                
                //wint_quad_line = 1.0f/invwint_quad_line;
                for (int pv = 0; pv < pvar_num*4; ++pv)
                {
                    pvar_inv_quad_line[pv] = pvar_inv_quad_line[pv] + (pvar_b[pv]);
                    //pvar_quad_line[pv] = pvar_inv_quad_line[pv] * wint_quad_line;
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
                //StartShadeQuad(canvas, p, coverage_mask, depths, quad_invwints, quad_wints, quad_pvars);
                //ShadeWhiteColor(canvas, p, coverage_mask, depthsx, quad_invwints, quad_wints, quad_pvars);
                for (int pv = 0; pv < pvar_num*4; ++pv)
                {
                    float temp_quad_inv1 = ConvertToFloat(quad_inv_pvarsx[0][pv], pvar_exp[pv]);
                    float temp_quad_inv2 = ConvertToFloat(quad_inv_pvarsx[1][pv], pvar_exp[pv]);
                    float temp_quad_inv3 = ConvertToFloat(quad_inv_pvarsx[2][pv], pvar_exp[pv]);
                    float temp_quad_inv4 = ConvertToFloat(quad_inv_pvarsx[3][pv], pvar_exp[pv]);
                    
                    assert(std::abs(temp_quad_inv1 - quad_inv_pvars[0][pv]) < std::abs(0.01f*quad_inv_pvars[0][pv]) || std::abs(temp_quad_inv1 - quad_inv_pvars[0][pv]) < 0.01f);
                    assert(std::abs(temp_quad_inv2 - quad_inv_pvars[1][pv]) < std::abs(0.01f*quad_inv_pvars[1][pv]) || std::abs(temp_quad_inv2 - quad_inv_pvars[1][pv]) < 0.01f);
                    assert(std::abs(temp_quad_inv3 - quad_inv_pvars[2][pv]) < std::abs(0.01f*quad_inv_pvars[2][pv]) || std::abs(temp_quad_inv3 - quad_inv_pvars[2][pv]) < 0.01f);
                    assert(std::abs(temp_quad_inv4 - quad_inv_pvars[3][pv]) < std::abs(0.01f*quad_inv_pvars[3][pv]) || std::abs(temp_quad_inv4 - quad_inv_pvars[3][pv]) < 0.01f);
                    
                    quad_inv_pvars[0][pv] = temp_quad_inv1;
                    quad_inv_pvars[1][pv] = temp_quad_inv2;
                    quad_inv_pvars[2][pv] = temp_quad_inv3;
                    quad_inv_pvars[3][pv] = temp_quad_inv4;
                }
                ShadeTexture(canvas, p, coverage_mask, depthsx, quad_invwintsx, quad_inv_pvars);
            }
            // ||-------------------------------------------------
            // QUAD RASTERIZATION
            // ||-------------------------------------------------
            
            
            zinty += za*2.0f;
            zintyx += (zax << 1);
            
            //invwinty += invwa*2.0f;
            invwintyx += (invwax << 1);
            
            //winty = 1.0f/invwinty;
            for (int pv = 0; pv < pvar_num*4; ++pv)
            {
                pvar_invy[pv] = pvar_invy[pv] + (pvar_a[pv]*2.0f);
                //pvary[pv] = pvar_invy[pv] * winty;
                pvar_invyx[pv] = pvar_invyx[pv] + (pvar_ax[pv] << 1);
            }
            if (test_edges)
            {
                ev0xy += e0ax*2.0f;
                ev1xy += e1ax*2.0f;
                ev2xy += e2ax*2.0f;
            }
        }
        
        zint_line += zb*2.0f;
        zint_linex += (zbx << 1);
        
        //invwint_line += invwb*2.0f;
        invwint_linex += (invwbx << 1);
        
        //wint_line = 1.0f/invwint_line;
        for (int pv = 0; pv < pvar_num*4; ++pv)
        {
            pvar_inv_line[pv] = pvar_inv_line[pv] + (pvar_b[pv]*2.0f);
            //pvar_line[pv] = pvar_inv_line[pv] * wint_line;
            pvar_inv_linex[pv] = pvar_inv_linex[pv] + (pvar_bx[pv] << 1);
        }
        if (test_edges)
        {
            ev0x += e0bx << 1;
            ev1x += e1bx << 1;
            ev2x += e2bx << 1;
        }
    }
    
    if (tile_min_depthx == (2 << 24))
        tile_min_depth_out = 0; // means z-far was our minimum depth
    else
        tile_min_depth_out = tile_min_depthx;
}

#endif
