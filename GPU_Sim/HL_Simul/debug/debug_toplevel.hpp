
#ifndef DEBUG_TOPLEVEL_HPP
#define DEBUG_TOPLEVEL_HPP

#include "imgui.h"

// Draw a simple rectangle at (x,y) with size (w,h).
// color is an ImU32 packed color (use IM_COL32 macro), thickness in pixels.
void DebugDrawRect(float x, float y, float w, float h, ImU32 color = IM_COL32(255,255,255,255), float thickness = 1.0f);

// Draw a text string at (x,y). If font_size is 0.0f the current font size is used.
void DebugDrawText(float x, float y, const char* text, ImU32 color = IM_COL32(255,255,255,255), float font_size = 0.0f);

void DrawTopLevel();

#endif
