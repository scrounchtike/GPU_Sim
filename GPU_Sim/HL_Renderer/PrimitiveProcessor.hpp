

#ifndef PrimitiveProcessor_hpp
#define PrimitiveProcessor_hpp

#include <stdio.h>

#include <vector>
#include <cinttypes>
#include "../math.hpp"

#include "Canvas.hpp"

#include "VertexProcessor.hpp"

//std::vector<VertData> ProcessTriangles(Canvas& canvas, std::vector<VertData>& pvertices, uint32_t pvar_num, uint32_t offset, uint32_t width, uint32_t height);
std::vector<VertData> ProcessTrianglesSubGrid(Canvas& canvas, std::vector<VertData>& pvertices, uint32_t pvar_num, uint32_t offset, uint32_t width, uint32_t height);

//std::vector<VertData> ProcessGeometryShader(Canvas& canvas, std::vector<VertData>& pvertices, uint32_t pvar_num, uint32_t offset);

#endif /* PrimitiveProcessor_hpp */
