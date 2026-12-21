

#include "HL_Renderer.hpp"

#include <random>

#include "../Canvas.hpp"
#include "../Rasterizer/HL_Rasterizer.hpp"
#include "../Rasterizer/test_rast_shader.hpp"
#include "Mesh/Mesh3D.hpp"

const std::string TITLE = "Lumax Game Engine";
const unsigned int WIDTH = FRAMEBUFFER_WIDTH;
const unsigned int HEIGHT = FRAMEBUFFER_HEIGHT;
const float ASPECT_RATIO = (float)HEIGHT / (float)WIDTH; // Height over width, as the projection expects

GPU::PrimitiveAssemblyDesc GPU::primitive_assembly;
GPU::ViewportScissorDesc GPU::viewport_scissor;
GPU::RasterizerDesc GPU::rasterizer;
GPU::InterpolationDesc GPU::interpolation;
GPU::BlendDesc GPU::blend;

std::vector<Mesh3D> meshes;

std::vector<Mesh3D> meshes2;

Canvas canvas;

void TestRenderer::Init()
{
    canvas = Canvas(TITLE, WIDTH, HEIGHT);
    
    Mesh3D mesh1 = LoadOBJFile("/Users/beaulieu/res/cube.obj");
    Mesh3D mesh2 = LoadOBJFile("/Users/beaulieu/res/cube.obj");
    
    // Add random vertex colors
    //std::random_device rd;
    std::mt19937 gen(12);
    std::uniform_int_distribution<> distr(0, 255);
    mesh1.colors.resize(mesh1.normals.size());
    for (int i = 0; i < mesh1.normals.size(); ++i)
    {
        //uint32_t color = (distr(gen) << 16) + (distr(gen) << 8) + distr(gen);
        mesh1.colors[i] = Vec3(distr(gen),distr(gen),distr(gen));
    }
    mesh2.colors.resize(mesh2.normals.size());
    for (int i = 0; i < mesh2.normals.size(); ++i)
    {
        //uint32_t color = (distr(gen) << 16) + (distr(gen) << 8) + distr(gen);
        mesh2.colors[i] = Vec3(distr(gen),distr(gen),distr(gen));
    }
    
    meshes.push_back(mesh1);
    meshes.push_back(mesh2);
    
    Mesh3D quad;
    quad.vertices = {
        Vec3(-1.0f, -1.0f, 0.0f),
        Vec3(1.0f, -1.0f, 0.0f),
        Vec3(1.0f, 1.0f, 0.0f),
        Vec3(1.0f, 1.0f, 0.0f),
        Vec3(-1.0f, 1.0f, 0.0f),
        Vec3(-1.0f, -1.0f, 0.0f),
    };
    quad.uvs = {
        Vec2(0.0f, 0.0f),
        Vec2(1.0f, 0.0f),
        Vec2(1.0f, 1.0f),
        Vec2(1.0f, 1.0f),
        Vec2(0.0f, 1.0f),
        Vec2(0.0f, 0.0f)
    };
    quad.normals = {
        Vec3(0.0f, 0.0f, 1.0f),
        Vec3(0.0f, 0.0f, 1.0f),
        Vec3(0.0f, 0.0f, 1.0f),
        Vec3(0.0f, 0.0f, 1.0f),
        Vec3(0.0f, 0.0f, 1.0f),
        Vec3(0.0f, 0.0f, 1.0f)
    };
    quad.colors = {
        Vec3(255, 0, 0),
        Vec3(0, 255, 0),
        Vec3(0, 0, 255),
        Vec3(0, 0, 255),
        Vec3(255, 255, 0),
        Vec3(255, 0, 0)
    };
    
    meshes2.push_back(quad);
    meshes2.push_back(quad);
    
    load_tex("/Users/beaulieu/res/test2.png");
    //load_tex("/Users/beaulieu/res/stone_wall.png");
//    load_tex("/Users/Marc/Downloads/texture_stone.png");
    
    // Setup GPU
    InitHierarchicalZ(WIDTH, HEIGHT);
    
    GPU::viewport_scissor.viewport_x = 0;
    GPU::viewport_scissor.viewport_y = 0;
    GPU::viewport_scissor.viewport_width = WIDTH;
    GPU::viewport_scissor.viewport_height = HEIGHT;
    
    GPU::viewport_scissor.scissor_x = 0;
    GPU::viewport_scissor.scissor_y = 0;
    GPU::viewport_scissor.scissor_width = WIDTH;
    GPU::viewport_scissor.scissor_height = HEIGHT;
}

void TestRenderer::Update()
{
    glfwPollEvents();
    canvas.clear(Vec3(0,0,1));
    ResetHierarchicalZ();
    
    scene1();
    //scene2();
    
    canvas.update();
}

void TestRenderer::Render()
{
    canvas.render();
}

void TestRenderer::Run()
{
    // 60 FPS loop
    auto current_time = std::chrono::high_resolution_clock::now();
    auto start_time = std::chrono::high_resolution_clock::now();
    auto timer_time = std::chrono::high_resolution_clock::now();
    const double frame_time = (1.0 / 60.0) * 1000.0;
    unsigned int fps_count = 0, update_count = 0;
    std::string title = "Software Renderer";
    while (!canvas.shouldClose())
    {
        current_time = std::chrono::high_resolution_clock::now();
        if (std::chrono::duration_cast<std::chrono::milliseconds>(current_time - start_time).count() >= frame_time)
        {
            Update();
            ++update_count;
            Render();
            ++fps_count;
            start_time = current_time;
        }
        
        if (std::chrono::duration_cast<std::chrono::milliseconds>(current_time - timer_time).count() >= 1000)
        {
            fps_count = 0;
            update_count = 0;
            timer_time = current_time;
        }
    }
}

void TestRenderer::scene1()
{
    Matrix4f projection = Matrix4f().initProjectionDX11(70.0f, ASPECT_RATIO, 0.5f, 100.0f);
    Matrix4f view = Matrix4f().initCamera(Vec3(0.0f, 0.0f, 1.0f), Vec3(0.0, 1.0f, 0.0f), Vec3(1.0f, 0.0f, 0.0f));
    
    std::array<Matrix4f, 2> transforms;
    std::array<Matrix4f, 2> normal_transforms;
    
    static float angle = 0.0f;
    angle += 0.010f;
//    angle = 0.7f;
    float positionz = sin(angle) * 2.0f - 2.0f;
//    float positionz = -2.0f;
    
    Matrix4f transform = Matrix4f().initTranslation(0.0f, -2.0f, 5.0f).mul(Matrix4f().initRotationY(angle));
    Matrix4f invtransform = Matrix4f().initTranslation(0.0f, 2.0f, -5.0f).mul(Matrix4f().initRotationY(angle).transpose());
    Matrix4f normal_transform = invtransform.transpose();
    transforms[0] = transform;
    normal_transforms[0] = normal_transform;

    Matrix4f transform2 = Matrix4f().initTranslation(-1.5f, positionz, 5.8f).mul(Matrix4f().initRotationY(angle));
    Matrix4f invtransform2 = Matrix4f().initTranslation(1.5f, -positionz, -5.8f).mul(Matrix4f().initRotationY(angle).transpose());
    Matrix4f normal_transform2 = invtransform2.transpose();
    transforms[1] = transform2;
    normal_transforms[1] = normal_transform2;
    
//    Matrix4f transform = Matrix4f().initTranslation(0.0f, 0.0f, -6.0f).mul(Matrix4f().initRotationY(angle));
//    Matrix4f invtransform = Matrix4f().initTranslation(0.0f,02.0f, 6.0f).mul(Matrix4f().initRotationY(angle).transpose());
//    Matrix4f normal_transform = invtransform.transpose();
//    transforms[0] = transform;
//    normal_transforms[0] = normal_transform;
    
//    for (int m = meshes.size()-1; m >= 0; --m)
    
    //TMU_MEM_SIM::l1_cache_sim.ResetAnalytics();
    
    for (int m = 0; m < meshes.size(); ++m)
    {
        Mesh3D& mesh = meshes[m];
        Matrix4f& transform = transforms[m];
        Matrix4f& normal_transform = normal_transforms[m];
        
        Matrix4f fullMatrix = projection.mul(view.mul(transform));
        
        std::vector<VertData> tri_vertices;
        for (int i = 0; i < mesh.vertices.size(); ++i)
        {
            Vec3 vertex = mesh.vertices[i];
            Vec2 uv = mesh.uvs[i];
            Vec3 normal = mesh.normals[i];
            //Vec3 color = Vec3(0.0f, 0.0f, 0.0f);//mesh.colors[i];
            Vec3 color = mesh.colors[i];
            tri_vertices.push_back(vertex.x);
            tri_vertices.push_back(vertex.y);
            tri_vertices.push_back(vertex.z);
            tri_vertices.push_back(0.0f);
            tri_vertices.push_back(uv.x);
            tri_vertices.push_back(uv.y);
            tri_vertices.push_back(0.0f);
            tri_vertices.push_back(0.0f);
            tri_vertices.push_back(normal.x);
            tri_vertices.push_back(normal.y);
            tri_vertices.push_back(normal.z);
            tri_vertices.push_back(0.0f);
            tri_vertices.push_back(color.x);
            tri_vertices.push_back(color.y);
            tri_vertices.push_back(color.z);
            tri_vertices.push_back(0.0f);
        }
        
        RenderLoop(canvas, tri_vertices, 3, 16, fullMatrix, normal_transform);
    }
    
//    static uint32_t num = 0;
//    
//    ++num;
//    
//    static uint32_t total_quads_avg = 0;
//    static uint32_t total_quad_fetches_avg = 0; // Before texcoord coalescing
//    static uint32_t total_fetches_avg = 0; // Before addr cache line coalescing
//    static uint32_t total_cache_line_fetches_avg = 0; // After both types of coalescing -> real fetches to check in cache
//    static uint32_t total_hits_avg = 0;
//    static uint32_t total_misses_avg = 0;
//    
//    total_quads_avg += TMU_MEM_SIM::l1_cache_sim.total_quads;
//    total_quad_fetches_avg += TMU_MEM_SIM::l1_cache_sim.total_quad_fetches;
//    total_fetches_avg += TMU_MEM_SIM::l1_cache_sim.total_fetches;
//    total_cache_line_fetches_avg += TMU_MEM_SIM::l1_cache_sim.total_cache_line_fetches;
//    total_hits_avg += TMU_MEM_SIM::l1_cache_sim.total_hits;
//    total_misses_avg += TMU_MEM_SIM::l1_cache_sim.total_misses;
//    
//    
//    auto current_time = std::chrono::high_resolution_clock::now();
//    static auto start_time = std::chrono::high_resolution_clock::now();
//    auto elapsed_time = std::chrono::duration_cast<std::chrono::milliseconds>(current_time - start_time).count();
//    if (elapsed_time >= 1000)
//    {
//        start_time = current_time;
//        
//        total_quads_avg /= num;
//        total_quad_fetches_avg /= num;
//        total_fetches_avg /= num;
//        total_cache_line_fetches_avg /= num;
//        total_hits_avg /= num;
//        total_misses_avg /= num;
//        // Diagnostics
//        std::cout << "\n\nDIAGNOSTICS" << std::endl;
//        std::cout << "#Quads = " << total_quads_avg << "  with #fetches : " << total_quad_fetches_avg << std::endl;
//        //uint32_t start_fetches_per_quad = total_quad_fetches_avg / total_quads_avg;
//        //std::cout << "Fetches per quad without opti : " << start_fetches_per_quad << std::endl;
//        std::cout << std::endl;
//        std::cout << "After texcoord coalescing : #fetches : " << total_fetches_avg << std::endl;
//        std::cout << "After cache line addr coalescing : #fetches : " << total_cache_line_fetches_avg << std::endl;
//        std::cout << "Hits = " << total_hits_avg << "  Misses = " << total_misses_avg << std::endl;
//        float hitrate_ratio = (float)total_hits_avg / ((float)total_hits_avg + (float)total_misses_avg);
//        
//        std::cout << "Hitrate % = " << hitrate_ratio*100.0f << std::endl;
//        
//        float memory_transactions_4B_per_quad = (float)total_cache_line_fetches_avg / (float)total_quads_avg;
//        std::cout << "\nMem Transactions per quad = " << memory_transactions_4B_per_quad << "/quad" << std::endl;
//        
//        // Reset
//        total_quads_avg = 0;
//        total_quad_fetches_avg = 0; // Before texcoord coalescing
//        total_fetches_avg = 0; // Before addr cache line coalescing
//        total_cache_line_fetches_avg = 0; // After both types of coalescing -> real fetches to check in cache
//        total_hits_avg = 0;
//        total_misses_avg = 0;
//        
//        num = 0;
//    }
}

void TestRenderer::scene2()
{
    Matrix4f projection = Matrix4f().initProjectionDX11(70.0f, ASPECT_RATIO, 0.5f, 100.0f);
    Matrix4f view = Matrix4f().initCamera(Vec3(0.0f, 0.0f, 1.0f), Vec3(0.0, 1.0f, 0.0f), Vec3(1.0f, 0.0f, 0.0f));
    
    std::array<Matrix4f, 2> transforms;
    std::array<Matrix4f, 2> normal_transforms;
    
//    static float angle = 0.0f;
//    angle += 0.010f;
////    angle = 0.7f;
//    float positionz = sin(angle) * 2.0f - 2.0f;
//    float positionz = -2.0f;
    
    float angle = M_PI / 2.0f;
    
    Matrix4f transform = Matrix4f().initTranslation(0.0f, -1.1f, 4.0f).mul(Matrix4f().initRotation(Vec3(0,M_PI,angle)));
    Matrix4f invtransform = Matrix4f().initTranslation(0.0f, 1.1f, -4.0f).mul(Matrix4f().initRotation(Vec3(0,M_PI,angle)).transpose());
    Matrix4f normal_transform = invtransform.transpose();
    transforms[0] = transform;
    normal_transforms[0] = normal_transform;
    
    Matrix4f transform2 = Matrix4f().initTranslation(0.0f, 1.1f, 4.0f).mul(Matrix4f().initRotation(Vec3(0,M_PI,angle)));
    Matrix4f invtransform2 = Matrix4f().initTranslation(0.0f, -1.1f, -4.0f).mul(Matrix4f().initRotation(Vec3(0,M_PI,angle)).transpose());
    Matrix4f normal_transform2 = invtransform2.transpose();
    transforms[1] = transform2;
    normal_transforms[1] = normal_transform2;

//    Matrix4f transform2 = Matrix4f().initTranslation(-1.5f, positionz, 5.8f).mul(Matrix4f().initRotationY(angle));
//    Matrix4f invtransform2 = Matrix4f().initTranslation(1.5f, -positionz, -5.8f).mul(Matrix4f().initRotationY(angle).transpose());
//    Matrix4f normal_transform2 = invtransform2.transpose();
//    transforms[1] = transform2;
//    normal_transforms[1] = normal_transform2;
    
//    Matrix4f transform = Matrix4f().initTranslation(0.0f, 0.0f, -6.0f).mul(Matrix4f().initRotationY(angle));
//    Matrix4f invtransform = Matrix4f().initTranslation(0.0f,02.0f, 6.0f).mul(Matrix4f().initRotationY(angle).transpose());
//    Matrix4f normal_transform = invtransform.transpose();
//    transforms[0] = transform;
//    normal_transforms[0] = normal_transform;
    
//    for (int m = meshes.size()-1; m >= 0; --m)
    
    //TMU_MEM_SIM::l1_cache_sim.ResetAnalytics();
    
    for (int m = 0; m < meshes2.size(); ++m)
    {
        Mesh3D& mesh = meshes2[m];
        Matrix4f& transform = transforms[m];
        Matrix4f& normal_transform = normal_transforms[m];
        
        Matrix4f fullMatrix = projection.mul(view.mul(transform));
        
        std::vector<VertData> tri_vertices;
        for (int i = 0; i < mesh.vertices.size(); ++i)
        {
            Vec3 vertex = mesh.vertices[i];
            Vec2 uv = mesh.uvs[i];
            Vec3 normal = mesh.normals[i];
            //Vec3 color = Vec3(0.0f, 0.0f, 0.0f);//mesh.colors[i];
            Vec3 color = mesh.colors[i];
            tri_vertices.push_back(vertex.x);
            tri_vertices.push_back(vertex.y);
            tri_vertices.push_back(vertex.z);
            tri_vertices.push_back(0.0f);
            tri_vertices.push_back(uv.x);
            tri_vertices.push_back(uv.y);
            tri_vertices.push_back(0.0f);
            tri_vertices.push_back(0.0f);
            tri_vertices.push_back(normal.x);
            tri_vertices.push_back(normal.y);
            tri_vertices.push_back(normal.z);
            tri_vertices.push_back(0.0f);
            tri_vertices.push_back(color.x);
            tri_vertices.push_back(color.y);
            tri_vertices.push_back(color.z);
            tri_vertices.push_back(0.0f);
        }
        
        RenderLoop(canvas, tri_vertices, 3, 16, fullMatrix, normal_transform);
    }
}


void TestRenderer::RenderLoop(Canvas& canvas, std::vector<VertData> vertices, int pvar_num, int offset, Matrix4f& mvp, Matrix4f& normal_transform)
{
    std::vector<VertData> vvertices;
    vvertices.resize(vertices.size());
    for (int i = 0; i < vertices.size(); ++i)
        vvertices[i] = VertData{vertices[i]};
    
    // const bool DO_GS = true;
    
    std::vector<VertData> pvertices = ProcessVertices(vvertices, pvar_num, offset, mvp, normal_transform);
    
//    std::vector<VertData> gvertices;
//    if (DO_GS)
//        gvertices = ProcessGeometryShader(canvas, pvertices, pvar_num, offset);
//    else
//        gvertices = pvertices;
    
    //std::vector<VertData> tvertices = ProcessTrianglesSubGrid(canvas, gvertices, pvar_num, offset, WIDTH, HEIGHT);
    //std::vector<VertData> tvertices = ProcessTriangles(canvas, gvertices, pvar_num, offset, WIDTH, HEIGHT);
    std::vector<VertData> tvertices = ProcessTrianglesSubGrid(canvas, pvertices, pvar_num, offset,
                                                              GPU::viewport_scissor.viewport_width,
                                                              GPU::viewport_scissor.viewport_height);
    
    Rasterize(canvas, tvertices, pvar_num, offset);
}

