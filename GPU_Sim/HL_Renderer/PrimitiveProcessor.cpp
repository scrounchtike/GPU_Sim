
#include "PrimitiveProcessor.hpp"

#include "../Rasterizer/HL_Rasterizer.hpp"
#include "PipelineConf.hpp"

//#define WIDTH 640
//#define HEIGHT 640

//#define GUARDX 32768.0f
//#define GUARDY 32768.0f

#define GUARDX 8192.0f
#define GUARDY 8192.0f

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

Vec3 DivideW(Vec4 vertex)
{
    return Vec3(vertex.x/vertex.w, vertex.y/vertex.w, vertex.z/vertex.w);
}


std::vector<VertData> ProcessTrianglesSubGrid(Canvas& canvas, std::vector<VertData>& pvertices, uint32_t pvar_num, uint32_t offset, uint32_t width, uint32_t height)
{
    // Primitive Processor
    //uint32_t tvertex_idx = 0;
    std::vector<VertData> transformed_vertices;
    //transformed_vertices.resize(pvertices.size());
    
    unsigned int tri_offset = offset*3;
    for (int i = 0; i < pvertices.size()/tri_offset; ++i)
    {
        unsigned int tri_offset = offset * 3;
        std::vector<VertData>::const_iterator tri_first = pvertices.begin() + (i*tri_offset);
        std::vector<VertData>::const_iterator tri_last = pvertices.begin() + ((i+1)*tri_offset);
        std::vector<VertData> tri_vertices(tri_first, tri_last);
        
        // Vertex position multiplied by MVP matrix
        Vec4 vertex_ap = Vec4(tri_vertices[0].f,             tri_vertices[1].f,                 tri_vertices[2].f,                tri_vertices[3].f);
        Vec4 vertex_bp = Vec4(tri_vertices[0+offset].f,     tri_vertices[1+offset].f,         tri_vertices[2+offset].f,         tri_vertices[3+offset].f);
        Vec4 vertex_cp = Vec4(tri_vertices[0+offset*2].f,     tri_vertices[1+offset*2].f,     tri_vertices[2+offset*2].f,     tri_vertices[3+offset*2].f);
        
        //Vec2 uv_a = Vec2(tri_vertices[4].f,             tri_vertices[5].f);
        //Vec2 uv_b = Vec2(tri_vertices[4+offset].f,     tri_vertices[5+offset].f);
        //Vec2 uv_c = Vec2(tri_vertices[4+offset*2].f,     tri_vertices[5+offset*2].f);

        // Normals multiplied by normal transform matrix
//        Vec3 normal_ap = Vec3(tri_vertices[8].f,             tri_vertices[9].f,             tri_vertices[10].f);
//        Vec3 normal_bp = Vec3(tri_vertices[8+offset].f,     tri_vertices[9+offset].f,     tri_vertices[10+offset].f);
//        Vec3 normal_cp = Vec3(tri_vertices[8+offset*2].f,    tri_vertices[9+offset*2].f,     tri_vertices[10+offset*2].f);
        
        Vec3 trnVertex1 = DivideW(vertex_ap);
        Vec3 trnVertex2 = DivideW(vertex_bp);
        Vec3 trnVertex3 = DivideW(vertex_cp);
        int32_t depth1x = (int32_t)(trnVertex1.z * (float)(1 << 24));
        int32_t depth2x = (int32_t)(trnVertex2.z * (float)(1 << 24));
        int32_t depth3x = (int32_t)(trnVertex3.z * (float)(1 << 24));
        
        const int vp_width = GPU::viewport_scissor.viewport_width;
        const int vp_height = GPU::viewport_scissor.viewport_height;
        
        // Screen-space transformation
        Vec2 ss_pos1f = Vec2((float)vp_width/2.0f  * trnVertex1.x + (float)vp_width/2.0f,
                             (float)vp_height/2.0f * trnVertex1.y + (float)vp_height/2.0f);
        Vec2 ss_pos2f = Vec2((float)vp_width/2.0f  * trnVertex2.x + (float)vp_width/2.0f,
                             (float)vp_height/2.0f * trnVertex2.y + (float)vp_height/2.0f);
        Vec2 ss_pos3f = Vec2((float)vp_width/2.0f  * trnVertex3.x + (float)vp_width/2.0f,
                             (float)vp_height/2.0f * trnVertex3.y + (float)vp_height/2.0f);
        
        // Guard-band clipping (in floating-point screen-space representation)
        // If any vertex is outside guardband, discard the triangle
//        auto GuardBandTest = [&](Vec2 ss_pos1f, Vec2 ss_pos2f, Vec2 ss_pos3f)->bool
//        {
//            if (ss_pos1f.x >= (GUARDX) || ss_pos1f.x < -GUARDX) return false;
//            if (ss_pos2f.x >= (GUARDX) || ss_pos2f.x < -GUARDX) return false;
//            if (ss_pos3f.x >= (GUARDX) || ss_pos3f.x < -GUARDX) return false;
//            if (ss_pos1f.y >= (GUARDY) || ss_pos1f.y < -GUARDY) return false;
//            if (ss_pos2f.y >= (GUARDY) || ss_pos2f.y < -GUARDY) return false;
//            if (ss_pos3f.y >= (GUARDY) || ss_pos3f.y < -GUARDY) return false;
//            return true;
//        };
//        bool pass_guard_band_test = GuardBandTest(ss_pos1f, ss_pos2f, ss_pos3f);
//        if (!pass_guard_band_test)
//            continue;
        
        auto GuardBandTestFXP = [&](Vec2i ss_pos1x, Vec2i ss_pos2x, Vec2i ss_pos3x)->bool
        {
            if (ss_pos1x.x >= ((int32_t)GUARDX << 8) || ss_pos1x.x < -((int32_t)GUARDX << 8)) return false;
            if (ss_pos2x.x >= ((int32_t)GUARDX << 8) || ss_pos2x.x < -((int32_t)GUARDX << 8)) return false;
            if (ss_pos3x.x >= ((int32_t)GUARDX << 8) || ss_pos3x.x < -((int32_t)GUARDX << 8)) return false;
            if (ss_pos1x.y >= ((int32_t)GUARDY << 8) || ss_pos1x.y < -((int32_t)GUARDY << 8)) return false;
            if (ss_pos2x.y >= ((int32_t)GUARDY << 8) || ss_pos2x.y < -((int32_t)GUARDY << 8)) return false;
            if (ss_pos3x.y >= ((int32_t)GUARDY << 8) || ss_pos3x.y < -((int32_t)GUARDY << 8)) return false;
            return true;
        };
        
        
        
        // Format 16.16
        // 16.16 was needed for higher precision otherwise visual artefacts would appear
        // Conversion to 24.8 is done after the screen-space transformation
        int32_t vpwidthx = vp_width << 16;
        int32_t vpheightx = vp_height << 16;
        int32_t half_vpwidthx = vpwidthx >> 1;
        int32_t half_vpheightx = vpheightx >> 1;
        
        Vec2i trnvertex1x = Vec2i((int32_t)(trnVertex1.x * 65536.0f), (int32_t)(trnVertex1.y * 65536.0f));
        Vec2i trnvertex2x = Vec2i((int32_t)(trnVertex2.x * 65536.0f), (int32_t)(trnVertex2.y * 65536.0f));
        Vec2i trnvertex3x = Vec2i((int32_t)(trnVertex3.x * 65536.0f), (int32_t)(trnVertex3.y * 65536.0f));
        
        Vec2i ss_pos1x = Vec2i((int32_t)FXPMUL_64PREC<16>(half_vpwidthx, trnvertex1x.x) + half_vpwidthx,
                               (int32_t)FXPMUL_64PREC<16>(half_vpheightx, trnvertex1x.y) + half_vpheightx);
        Vec2i ss_pos2x = Vec2i((int32_t)FXPMUL_64PREC<16>(half_vpwidthx, trnvertex2x.x) + half_vpwidthx,
                               (int32_t)FXPMUL_64PREC<16>(half_vpheightx, trnvertex2x.y) + half_vpheightx);
        Vec2i ss_pos3x = Vec2i((int32_t)FXPMUL_64PREC<16>(half_vpwidthx, trnvertex3x.x) + half_vpwidthx,
                               (int32_t)FXPMUL_64PREC<16>(half_vpheightx, trnvertex3x.y) + half_vpheightx);
        
        // Convert from 16.16 to 24.8
        ss_pos1x.x >>= 8;
        ss_pos1x.y >>= 8;
        ss_pos2x.x >>= 8;
        ss_pos2x.y >>= 8;
        ss_pos3x.x >>= 8;
        ss_pos3x.y >>= 8;
        Vec2i ss_pos1x_fromf = Vec2i((int)(ss_pos1f.x * 256.0f), (int)(ss_pos1f.y * 256.0f));
        Vec2i ss_pos2x_fromf = Vec2i((int)(ss_pos2f.x * 256.0f), (int)(ss_pos2f.y * 256.0f));
        Vec2i ss_pos3x_fromf = Vec2i((int)(ss_pos3f.x * 256.0f), (int)(ss_pos3f.y * 256.0f));
        // TODO: Precision investigation. Results are close to what floating-point would be, but not quite
        // Max discrepancy seems to be 3/256
        assert(std::abs(ss_pos1x_fromf.x - ss_pos1x.x) < 3 && std::abs(ss_pos1x_fromf.y - ss_pos1x.y) < 3);
        assert(std::abs(ss_pos2x_fromf.x - ss_pos2x.x) < 3 && std::abs(ss_pos2x_fromf.y - ss_pos2x.y) < 3);
        assert(std::abs(ss_pos3x_fromf.x - ss_pos3x.x) < 3 && std::abs(ss_pos3x_fromf.y - ss_pos3x.y) < 3);
        
        bool pass_guard_band_test = GuardBandTestFXP(ss_pos1x, ss_pos2x, ss_pos3x);
        if (!pass_guard_band_test)
            continue;
        
        // Viewport test in fixed point
        auto ViewportTest = [&](Vec2i vax, Vec2i vbx, Vec2i vcx)->bool
        {
            // Viewport bbox test
            Vec2i bboxmin(GUARDX * 256.0f, GUARDY * 256.0f);
            Vec2i bboxmax(-(GUARDX * 256.0f), -(GUARDY * 256.0f));
            Vec2i clamp(GUARDX * 256.0f, GUARDY * 256.0f);
            Vec2i ptsx[3] = { vax, vbx, vcx };
            for (int i = 0; i < 3; i++)
            {
                bboxmin.x = std::max(0, std::min(bboxmin.x, (int)ptsx[i].x));
                bboxmin.y = std::max(0, std::min(bboxmin.y, (int)ptsx[i].y));
                bboxmax.x = std::min(clamp.x, std::max(bboxmax.x, (int)ptsx[i].x));
                bboxmax.y = std::min(clamp.y, std::max(bboxmax.y, (int)ptsx[i].y));
            }
            
            // Check for overlap on the X-axis
            bool xOverlap = (bboxmin.x < (vp_width << 8)) && (0 < bboxmax.x);
            // Check for overlap on the Y-axis
            bool yOverlap = (bboxmin.y < (vp_height << 8)) && (0 < bboxmax.y);
            // Intersection occurs if there is overlap on both axes
            return xOverlap && yOverlap;
        };
        bool pass_viewport_test = ViewportTest(ss_pos1x, ss_pos2x, ss_pos3x);
        if (!pass_viewport_test)
            continue;
        
        
        // Backface culling
        Vec2i ab = ss_pos2x - ss_pos1x;
        Vec2i ac = ss_pos3x - ss_pos1x;
        int32_t sign = (int32_t)(((int64_t)ab.x * ac.y) >> 8) - (int32_t)(((int64_t)ac.x * ab.y) >> 8);
        if (sign > 0)
            continue;
        
        auto write_vert = [&](unsigned int v_idx, Vec2i ss_pos, int32_t depth)->void
        {
            transformed_vertices.push_back(VertData{ss_pos.x});
            transformed_vertices.push_back(VertData{ss_pos.y});
            transformed_vertices.push_back(VertData{depth});
            transformed_vertices.push_back(VertData{tri_vertices[3+offset*v_idx]}); // We store the w component for later interpolation
            for (uint32_t pv = 0; pv < pvar_num*4; ++pv)
            {
                transformed_vertices.push_back(VertData{tri_vertices[4+pv+offset*v_idx]});
            }
        };
        // TODO: Need to flip winding if using cullMode == CW
        // (Our rasterization algorithm only works if winding is CCW)
        write_vert(0, ss_pos1x, depth1x);
        write_vert(2, ss_pos3x, depth3x);
        write_vert(1, ss_pos2x, depth2x);
    }
    
    return transformed_vertices;
}

