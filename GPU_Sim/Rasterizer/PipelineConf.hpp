
#ifndef PipelineConf_h
#define PipelineConf_h

// Shader stages
enum class SHADER_STAGE
{
    VERTEX,
    GEOMETRY,
    FRAGMENT,
    
    NUM_SHADER_STAGES
};

// Vertex Input
enum class VERT_INPUT_FORMAT
{
    INT,
    UINT,
    FLOAT,
    VEC2,
    VEC3,
    VEC4,
    
    NUM_VERT_INPUT_FORMATS
};

// Primitive Assembly
enum class PRIM_TOPOLOGY
{
    POINT_LIST,
    LINE_LIST,
    LINE_STRIP,
    TRIANGLE_LIST,
    
    NUM_PRIM_TOPOLOGIES
};

// Rasterizer
enum class FACE_ORI
{
    CW,
    CCW,
    
    NUM_FACE_ORIS
};
enum class BACKFACE_CULL_MODE
{
    NONE,
    BACK,
    FRONT,
    
    NUM_BACKFACE_CULL_MODES
};
enum class DEPTH_CMP_OP
{
    LESS,
    LESS_EQUAL,
    GREATER,
    GREATER_EQUAL,
    
    NUM_DEPTH_CMP_OPS
};

// Blend State
enum class BLEND_FACTOR
{
    ZERO,
    ONE,
    
    SRC_ALPHA,
    ONE_MINUS_SRC_ALPHA,
    
    NUM_BLEND_FACTORS
};
enum class BLEND_OP
{
    ADD,
    SUB,
    
    NUM_BLEND_OPS
};

namespace GPU
{

// Primitive Assembly
struct PrimitiveAssemblyDesc
{
    PRIM_TOPOLOGY topology = PRIM_TOPOLOGY::TRIANGLE_LIST;
};
extern PrimitiveAssemblyDesc primitive_assembly;

// Viewport and Scissor
struct ViewportScissorDesc
{
    uint32_t viewport_x = 0;
    uint32_t viewport_y = 0;
    uint32_t viewport_width = 640;
    uint32_t viewport_height = 640;
    float viewport_min_depth = 1.0f;
    float viewport_max_depth = 0.0f;
    
    uint32_t scissor_x = 0;
    uint32_t scissor_y = 0;
    uint32_t scissor_width = viewport_width;
    uint32_t scissor_height = viewport_height;
};
extern ViewportScissorDesc viewport_scissor;

// Rasterizer
struct RasterizerDesc
{
    bool wireframe = true;
    
    bool depth_clamp_enable = false;
    bool depth_test_enable = true;
    DEPTH_CMP_OP depth_compare_op = DEPTH_CMP_OP::LESS;
    float min_depth_bounds = 0.0f;
    float max_depth_bounds = 1.0f;
    
    bool stencil_test_enable = false;
    
    FACE_ORI frontface = FACE_ORI::CCW;
    BACKFACE_CULL_MODE cull_mode = BACKFACE_CULL_MODE::BACK;
};
extern RasterizerDesc rasterizer;

// Blend State
struct BlendDesc
{
    bool blend_enable = false;
    
    BLEND_FACTOR src_color_blend_factor = BLEND_FACTOR::SRC_ALPHA;
    BLEND_FACTOR dst_color_blend_factor = BLEND_FACTOR::ONE_MINUS_SRC_ALPHA;
    BLEND_OP color_blend_op = BLEND_OP::ADD;
    BLEND_FACTOR src_alpha_blend_factor = BLEND_FACTOR::ONE;
    BLEND_FACTOR dst_alpha_blend_factor = BLEND_FACTOR::ZERO;
    BLEND_OP alpha_blend_op = BLEND_OP::ADD;
};
extern BlendDesc blend;


} // namespace GPU


#endif /* PipelineConf_h */

