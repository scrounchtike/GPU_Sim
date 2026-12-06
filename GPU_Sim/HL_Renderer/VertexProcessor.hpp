
#ifndef VertexProcessor_hpp
#define VertexProcessor_hpp

#include <stdio.h>

#include <vector>
#include <cinttypes>
#include "../math.hpp"

struct VertData
{
    VertData() {}
    VertData(int ii) : i(ii) {}
    //VertData(unsigned int uii) : ui(uii) {}
    VertData(float fi) : f(fi) {}
    union
    {
        float f;
        //unsigned int ui;
        int i;
    };
    unsigned int data;
};

std::vector<VertData> ProcessVertices(std::vector<VertData> vertices, int pvar_num, int offset, Matrix4f& mvp, Matrix4f& normal_transform);

#endif /* VertexProcessor_hpp */

