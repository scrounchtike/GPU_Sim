
#ifndef Canvas_hpp
#define Canvas_hpp

#include <stdio.h>

#define GL_SILENCE_DEPRECATION
#define GLFW_INCLUDE_GLCOREARB
#include <GLFW/glfw3.h>

#include "math.hpp"

#include <string>

class Canvas
{
public:
    Canvas() {}
    Canvas(const std::string& title, unsigned width, unsigned height);
    ~Canvas();
    
    void update();
    void render();
    
    void clear(Vec3 color);
    void draw(unsigned int x, unsigned int y, Vec3i color);
    void draw(uint32_t x, uint32_t y, uint32_t frag_color);
    
    void draw(uint32_t x, uint32_t y, Vec4 color);
    
    void drawLine(Vec2i a, Vec2i b, Vec3i color);
    void drawTriangleLines(Vec2i a, Vec2i b, Vec2i c, Vec3i color);
    void drawTriangle(Vec2 t0, Vec2 t1, Vec2 t2, Vec3 color);
    
    void normalize();
    
    void clipTriangle(Vec2 t0, Vec2 t1, Vec2 t2);
    
    bool shouldClose();
    
// private:
    
    void Init();
    
    GLFWwindow* window;
    
    std::string title;
    unsigned int width, height;
    
    GLuint vaoID;
    GLuint vboID;
    GLuint vbotID;
    
    unsigned char screen[640][640][3];
    // float         depth_buffer[640][640];
    // unsigned short   depth_buffer[640][640];
    float depth_buffer[640][640];
    // 24bit precision (8.24 format)
    uint32_t depth_bufferx[640][640];
    GLuint texture;
    
};

#endif /* Canvas_hpp */


