
#include "Canvas.hpp"

#include <cassert>

void CreateWindowShader()
{
    // Load our 2D shader
    const char* vertex_shader_str = R"glsl(
        #version 410

        layout (location = 0) in vec2 position;
        layout (location = 1) in vec2 texCoord;
    
        out vec2 texCoord0;

        void main(){
            gl_Position = vec4(position.x, position.y, 0, 1);
            texCoord0 = texCoord;
        }
    )glsl";

    const char* fragment_shader_str = R"glsl(
        #version 410

        uniform sampler2D tex;

        in vec2 texCoord0;
        out vec4 FragColor;

        void main()
        {
            FragColor = texture(tex, texCoord0);
            //FragColor = vec4(1,0,1,1);
        }
    )glsl";

    const GLchar* vertex_shaders[1] = { vertex_shader_str };
    const GLchar* fragment_shaders[1] = { fragment_shader_str };

    GLuint vertex_shader = glCreateShader(GL_VERTEX_SHADER);
    GLuint fragment_shader = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(vertex_shader, 1, vertex_shaders, nullptr);
    glShaderSource(fragment_shader, 1, fragment_shaders, nullptr);
    glCompileShader(vertex_shader);
    glCompileShader(fragment_shader);

    // Get shader errors lambda
    auto GetError = [](bool shader_mode, GLuint input)
    {
        GLint max_length = 0;
        GLint length = 0;
        std::vector<GLchar> error_log;
        if (shader_mode)
        {
            glGetShaderiv(input, GL_INFO_LOG_LENGTH, &max_length);
            error_log.resize(max_length);
            glGetShaderInfoLog(input, max_length, &length, error_log.data());
        }
        else
        {
            glGetProgramiv(input, GL_INFO_LOG_LENGTH, &max_length);
            error_log.resize(max_length);
            glGetProgramInfoLog(input, max_length, &length, error_log.data());
        }
        for (int i = 0; i < length; ++i)
        {
            std::cout << error_log[i];
        }
    };

    GLint success = 0;
    glGetShaderiv(vertex_shader, GL_COMPILE_STATUS, &success);
    std::cout << success << std::endl;
    if (!success)
    {
        GetError(true, vertex_shader);
    }

    success = 0;
    glGetShaderiv(fragment_shader, GL_COMPILE_STATUS, &success);
    std::cout << success << std::endl;
    if (!success)
    {
        GetError(true, fragment_shader);
    }

    GLuint program = glCreateProgram();
    glAttachShader(program, vertex_shader);
    glAttachShader(program, fragment_shader);
    glLinkProgram(program);

    success = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &success);
    std::cout << success << std::endl;
    if (!success)
    {
        GetError(false, program);
    }
    
    glUseProgram(program);

}

Canvas::Canvas(const std::string& title, unsigned width, unsigned height)
    : title(title), width(width), height(height)
{
    // The buffers have a fixed size
    assert(width == FRAMEBUFFER_WIDTH && height == FRAMEBUFFER_HEIGHT);
    Init();
}

Canvas::~Canvas()
{
    
}

void Canvas::Init()
{
    if (!glfwInit()) {
        // Log::println("Error: could not initialize GLFW window");
        assert(false);
        return;
    }

    // GLFW hints
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, true);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    window = glfwCreateWindow(width, height, title.c_str(), NULL, NULL);
    if (!window)
    {
        glfwTerminate();
        assert(false);
        return;
    }

    // Window user pointer
    glfwSetWindowUserPointer(window, this);
    
    // Making the context current
    glfwMakeContextCurrent(window);
    // Vsync
    glfwSwapInterval(1); // FPS locks at 57-59 with it...
    
    // Have been bugs where if this is not included weird stuff happens.
    glfwPollEvents();
    
    glEnable(GL_TEXTURE_2D);
    glClearColor(1,1,1,0);
    
    CreateWindowShader();
    
    
    // Create 800x600 texture to render onto the screen

    memset(screen, 0, sizeof(screen));
    
    /*
    int texwidth, texheight, bpp;
    unsigned char* raw_data = stbi_load("/Users/Marc/Downloads/SFML-2.5.1-macos-clang/examples/opengl/resources/texture.jpg", &texwidth, &texheight, &bpp, STBI_rgb);
    if (raw_data == nullptr) {
        std::cerr << "Error: Could not load PNG image in LoadTexturePNG : " << "test.png" << std::endl;
        return;
    }
    */
    
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    
    for (int i = 0; i < width; ++i)
    {
        for (int j = 0; j < height; ++j)
        {
            screen[j][i][0] = 0;
            screen[j][i][1] = 0;
            screen[j][i][2] = 0;
        }
    }

    // glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, texwidth, texheight, 0, GL_RGB, GL_UNSIGNED_BYTE, raw_data);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, width, height, 0, GL_RGB, GL_UNSIGNED_BYTE, screen);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    
    // Create geometry
    Vec2 positions[6] = {
        Vec2(-1,-1),
        Vec2(-1,1),
        Vec2(1,1),
        Vec2(1,1),
        Vec2(1,-1),
        Vec2(-1,-1)
    };
    Vec2 texCoords[6] = {
        Vec2(0,0),
        Vec2(0,1),
        Vec2(1,1),
        Vec2(1,1),
        Vec2(1,0),
        Vec2(0,0)
    };
    
    glGenVertexArrays(1, &vaoID);
    glBindVertexArray(vaoID);
    
    glGenBuffers(1, &vboID);
    glBindBuffer(GL_ARRAY_BUFFER, vboID);
    glBufferData(GL_ARRAY_BUFFER, sizeof(float)*6*2, positions, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, false, 0, 0);
    
    glGenBuffers(1, &vbotID);
    glBindBuffer(GL_ARRAY_BUFFER, vbotID);
    glBufferData(GL_ARRAY_BUFFER, sizeof(float)*6*2, texCoords, GL_STATIC_DRAW);
    glVertexAttribPointer(1, 2, GL_FLOAT, false, 0, 0);
    
    glBindVertexArray(vaoID);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
}

void Canvas::clear(Vec3 color)
{
    for (int i = 0; i < FRAMEBUFFER_HEIGHT; ++i)
    {
        for (int j = 0; j < FRAMEBUFFER_WIDTH; ++j)
        {
            screen[i][j][0] = 0;
            screen[i][j][1] = 0;
            screen[i][j][2] = 255;
            // screen[i][j][3] = 255;
            
            depth_buffer[i][j] = 0.0f;
            depth_buffer_f18[i][j] = 0;
        }
    }
}

void Canvas::normalize()
{
    unsigned int cmp_min = 1.0f;
    unsigned int cmp_max = 0.0f;
    for (int i = 0; i < FRAMEBUFFER_HEIGHT; ++i)
    {
        for (int j = 0; j < FRAMEBUFFER_WIDTH; ++j)
        {
            unsigned int a = screen[i][j][0];
//            unsigned int b = screen[i][j][1];
//            unsigned int c = screen[i][j][2];
            cmp_max = std::max(cmp_max, a);
            cmp_min = std::min(cmp_min, a);
            
            // depth_buffer[i][j] = std::numeric_limits<float>::max();
//            depth_buffer[i][j] = std::numeric_limits<float>::max();
            // depth_buffer[i][j] = 2.0f;
        }
    }
    
    for (int i = 0; i < FRAMEBUFFER_HEIGHT; ++i)
    {
        for (int j = 0; j < FRAMEBUFFER_WIDTH; ++j)
        {
            unsigned int a = screen[i][j][0];
            a -= cmp_min;
            a *= 255.0f/(cmp_max - cmp_min);
            screen[i][j][0] = a;
            screen[i][j][1] = a;
            screen[i][j][2] = a;
        }
    }
}

void Canvas::draw(unsigned int x, unsigned int y, Vec3i color)
{
    screen[y][x][0] = color.x;
    screen[y][x][1] = color.y;
    screen[y][x][2] = color.z;
}

void Canvas::draw(uint32_t x, uint32_t y, uint32_t frag_color)
{
    uint8_t r = (frag_color & 0xFF000000) >> 24;
    uint8_t g = (frag_color & 0x00FF0000) >> 16;
    uint8_t b = (frag_color & 0x0000FF00) >> 8;
    screen[y][x][0] = r;
    screen[y][x][1] = g;
    screen[y][x][2] = b;
}

void Canvas::draw(uint32_t x, uint32_t y, Vec4 color)
{
    uint8_t r = (uint8_t)(color.x * 255.0f);
    uint8_t g = (uint8_t)(color.y * 255.0f);
    uint8_t b = (uint8_t)(color.z * 255.0f);
//    uint8_t a = (uint8_t)(color.w * 255.0f);
    screen[y][x][0] = r;
    screen[y][x][1] = g;
    screen[y][x][2] = b;
}

void Canvas::drawLine(Vec2i a, Vec2i b, Vec3i color)
{
    int x0 = a.x;
    int y0 = a.y;
    int x1 = b.x;
    int y1 = b.y;
    
    // Is the line steep (make sure dx > dy)
    bool steep = false;
    if (std::abs(x0 - x1) < std::abs(y0 - y1))
    {
        std::swap(x0, y0);
        std::swap(x1, y1);
        steep = true;
    }
    
    // Make sure x0 < x1 (line from left to right)
    if (x0 > x1)
    {
        std::swap(x0, x1);
        std::swap(y0, y1);
    }
    
    int dx = x1 - x0;
    int dy = y1 - y0;
    int derror2 = std::abs(dy) << 1;
    int error2 = 0;
    
    int y = y0;
    for (int x = x0; x <= x1; ++x)
    {
        // Invert x and y if steep (dx < dy)
        if (steep)
        {
            if (y >= 0 && x >= 0 && y < width && x < height)
                draw(y, x, color);
        }
        else
        {
            if (y >= 0 && x >= 0 && x < width && y < height)
                draw(x, y, color);
        }
        
        // Compute next y value
        error2 += derror2;
        if (error2 > dx)
        {
            y += (y1 > y0 ? 1 : -1);
            error2 -= dx << 1;
        }
    }
}

void Canvas::drawTriangleLines(Vec2i a, Vec2i b, Vec2i c, Vec3i color)
{
    drawLine(a, b, color);
    drawLine(b, c, color);
    drawLine(c, a, color);
}

void Canvas::drawTriangle(Vec2 t0, Vec2 t1, Vec2 t2, Vec3 color)
{
    // Order vertices by y-coordinate (t0 being lowest vertex)
    if (t0.y > t1.y)
        std::swap(t0, t1);
    if (t0.y > t2.y)
        std::swap(t0, t2);
    if (t1.y > t2.y)
        std::swap(t1, t2);
    
    int total_height = t2.y - t0.y;
    
}

void Canvas::clipTriangle(Vec2 t0, Vec2 t1, Vec2 t2)
{
    
}

void Canvas::update()
{
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, width, height, 0, GL_RGB, GL_UNSIGNED_BYTE, screen);
    
    // Check OpenGL error
    /*
    GLenum err;
    while ((err = glGetError()) != GL_NO_ERROR) {
        std::cerr << "OpenGL error: " << err << std::endl;
    }
    */
    
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    
    glfwPollEvents();
}

void Canvas::render()
{
    // Clear the screen
    glClear(GL_COLOR_BUFFER_BIT);

    glBindTexture(GL_TEXTURE_2D, texture);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    
    glfwSwapBuffers(window);
}

bool Canvas::shouldClose()
{
    return glfwWindowShouldClose(window);
}


