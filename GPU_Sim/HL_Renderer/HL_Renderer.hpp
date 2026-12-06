
#ifndef HL_RENDERER_HPP
#define HL_RENDERER_HPP

#include <stdio.h>

#include "../math.hpp"

#include "../Rasterizer/HL_Rasterizer.hpp"
#include "../Rasterizer/PipelineConf.hpp"
#include "VertexProcessor.hpp"
#include "PrimitiveProcessor.hpp"

namespace TestRenderer
{
void RenderLoop(Canvas& canvas, std::vector<VertData> vertices, int pvar_num, int offset, Matrix4f& mvp, Matrix4f& normal_transform);

void scene1();
void scene2();

void Update();
void Render();
void Init();
void Run();
}

#endif
