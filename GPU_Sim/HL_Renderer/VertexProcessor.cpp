
#include "VertexProcessor.hpp"


// Vertex Processor
// Process each vertex individually by executing custom vertex shader code
// Input : XYZ0 mandatory position attribute + Variable number of attributes (groups of 4 floats)
// Output: XYZW mandatory position attribute + Variable number of attributes (groups of 4 floats)
std::vector<VertData> ProcessVertices(std::vector<VertData> vertices, int pvar_num, int offset, Matrix4f& mvp, Matrix4f& normal_transform)
{
    // Vertex Processor
    std::vector<VertData> pvertices;
    pvertices.resize(vertices.size());
    for (int i = 0; i < vertices.size()/offset; ++i)
    {
        // Vertex position multiplied by MVP matrix
        Vec3 vertex_a = Vec3(vertices[i*offset+0].f, vertices[i*offset+1].f, vertices[i*offset+2].f);
        Vec4 vertex = Matrix4f::mulPoint(mvp, Vec4(vertex_a.x, vertex_a.y, vertex_a.z, 1.0f));
        
        Vec2 uv_a = Vec2(vertices[i*offset+4].f, vertices[i*offset+5].f);
        
        // Normals multiplied by normal transform matrix
        Vec3 normal_a = Vec3(vertices[i*offset+8].f, vertices[i*offset+9].f, vertices[i*offset+10].f);
        Vec3 normal = Matrix4f::mulPoint(normal_transform, normal_a);
        // Vec3fxp16 normal1x1 = Vec3fxp16(fxp16{normalf.x}, fxp16{normalf.y}, fxp16{normalf.z});
        // Vec3_x16 normal1x = Vec3_x16(normal1x1.x.raw_value(), normal1x1.y.raw_value(), normal1x1.z.raw_value());
        
        Vec3 color_a = Vec3(vertices[i*offset+12].f, vertices[i*offset+13].f, vertices[i*offset+14].f);
        //Vec3i color_a = Vec3i(vertices[i*offset+12].i, vertices[i*offset+13].i, vertices[i*offset+14].i);
        
        // This is hardcoded - Vertex shader must output atleast 1 vec4 for position
        pvertices[i*offset+0] = vertex.x;
        pvertices[i*offset+1] = vertex.y;
        pvertices[i*offset+2] = vertex.z;
        pvertices[i*offset+3] = vertex.w;
        
        // Variable number of pvar can be outputed
        pvertices[i*offset+4] = uv_a.x;
        pvertices[i*offset+5] = uv_a.y;
        pvertices[i*offset+6] = 0.0f;
        pvertices[i*offset+7] = 0.0f;

        pvertices[i*offset+8] = normal.x;
        pvertices[i*offset+9] = normal.y;
        pvertices[i*offset+10] = normal.z;
        pvertices[i*offset+11] = 0.0f;

        pvertices[i*offset+12] = color_a.x;
        pvertices[i*offset+13] = color_a.y;
        pvertices[i*offset+14] = color_a.z;
        pvertices[i*offset+15] = 0.0f;
    }
    
    return pvertices;
}


