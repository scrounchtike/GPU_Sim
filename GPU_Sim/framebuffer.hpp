#ifndef FRAMEBUFFER_HPP
#define FRAMEBUFFER_HPP

#include <cstdint>

// Size of the color and depth buffers, in pixels (16:9, exactly half of 1920x1080)
// The height is not a multiple of 8: the last row of 8x8 tiles is only half used
constexpr uint32_t FRAMEBUFFER_WIDTH = 960;
constexpr uint32_t FRAMEBUFFER_HEIGHT = 540;

#endif // FRAMEBUFFER_HPP
