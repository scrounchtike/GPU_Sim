
#include "debug_toplevel.hpp"

// Simple immediate-mode rectangle draw using ImGui draw lists.
// Coordinates are in screen space (pixels).
void DebugDrawRect(float x, float y, float w, float h, ImU32 color, float thickness)
{
    // Use the foreground draw list so the rectangle appears above other UI
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    dl->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), color, 0.0f, 0, thickness);
}

// Simple immediate-mode line draw using ImGui draw lists.
// Coordinates are in screen space (pixels).
void DebugDrawLine(float x1, float y1, float x2, float y2, ImU32 color, float thickness)
{
    // Use the foreground draw list so the line appears above other UI
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    dl->AddLine(ImVec2(x1, y1), ImVec2(x2, y2), color, thickness);
}

// Draw text at given screen coordinates. Uses current font if font_size == 0.0f.
void DebugDrawText(float x, float y, const char* text, ImU32 color, float font_size)
{
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    // Use the simple AddText overload which uses the current font and size.
    // Note: some ImGui versions do not expose the font+size AddText overload on ImDrawList.
    (void)font_size; // unused
    dl->AddText(ImVec2(x, y), color, text);
}

void DrawTopLevel()
{
    // Writeback
    DebugDrawRect(1000, 10, 280, 90, IM_COL32(255, 255, 255, 255), 2.0f);
    
    // Register File
    DebugDrawRect(460, 120, 820, 200, IM_COL32(255, 255, 255, 255), 2.0f);
    
    DebugDrawText(480, 170-40, "READ");
    DebugDrawText(480, 170-40, "READ");
    DebugDrawText(480, 170-40, "READ");
    DebugDrawText(480, 180-40, "BANK[0] ROW : ");
    DebugDrawText(480, 190-40, "BANK[1] ROW : ");
    DebugDrawText(480, 200-40, "BANK[2] ROW : ");
    DebugDrawText(480, 210-40, "BANK[3] ROW : ");
    
    DebugDrawText(480, 230-40, "WRITE");
    DebugDrawText(480, 230-40, "WRITE");
    DebugDrawText(480, 230-40, "WRITE");
    DebugDrawText(480, 240-40, "BANK[0] ROW : ");
    DebugDrawText(480, 250-40, "BANK[1] ROW : ");
    DebugDrawText(480, 260-40, "BANK[2] ROW : ");
    DebugDrawText(480, 270-40, "BANK[3] ROW : ");
    
    DebugDrawText(480, 290-40, "WRITEDATA");
    DebugDrawText(480, 290-40, "WRITEDATA");
    DebugDrawText(480, 290-40, "WRITEDATA");
    DebugDrawText(480, 300-40, "BANK[0] : ");
    DebugDrawText(480, 310-40, "BANK[1] : ");
    DebugDrawText(480, 320-40, "BANK[2] : ");
    DebugDrawText(480, 330-40, "BANK[3] : ");
    
    DebugDrawLine(600, 120, 600, 320, IM_COL32(255, 255, 255, 255), 2.0f); // Separator
    for (int i = 0; i < 16; ++i)
    {
        DebugDrawText(620+i*40, 170-40, "Warp");
        DebugDrawText(620+i*40, 180-40, "#");
        
        for (int j = 0; j < 8; ++j)
        {
            //DebugDrawText(620+i*40, 200+j*10, "0x00");
            DebugDrawText(620+i*40, 200+j*10-40, "21.34");
        }
    }
    
    DebugDrawText(620, 290-40, "READDATA");
    DebugDrawText(620, 290-40, "READDATA");
    DebugDrawText(620, 290-40, "READDATA");
    DebugDrawText(620, 300-40, "BANK[0] : ");
    DebugDrawText(620, 310-40, "BANK[1] : ");
    DebugDrawText(620, 320-40, "BANK[2] : ");
    DebugDrawText(620, 330-40, "BANK[3] : ");
    
    // OCs
    for (int i = 0; i < 5; ++i)
    {
        DebugDrawRect(600+i*140, 340, 120, 110, IM_COL32(255, 255, 255, 255), 2.0f);
        DebugDrawText(620+i*140, 350, "Warp# : ");
        DebugDrawText(620+i*140, 360, "WarpID : ");
        
        // Ready/Busy
        DebugDrawText(620+i*140, 420, "Ready");
        // Dispatch
        DebugDrawText(620+i*140, 430, "Dispatch");
        
        DebugDrawText(620+i*140, 370, "OPA : ");
        DebugDrawText(620+i*140+40, 370, "21.34");
        if (i != 4)
        {
            DebugDrawText(620+i*140, 380, "OPB : ");
            DebugDrawText(620+i*140+40, 380, "21.34");
            DebugDrawText(620+i*140, 390, "OPC : ");
            DebugDrawText(620+i*140+40, 390, "21.34");
            DebugDrawText(620+i*140, 400, "OP4 : ");
            DebugDrawText(620+i*140+40, 400, "21.34");
        }
    }
    
    // Core
    DebugDrawRect(600, 480, 540, 160, IM_COL32(255, 255, 255, 255), 2.0f);
    DebugDrawText(620, 500, "Warp# : ");
    DebugDrawText(620, 510, "WarpID : ");
    
    DebugDrawText(620, 530, "OPA : ");
    DebugDrawText(620, 540, "OPB : ");
    DebugDrawText(620, 550, "OPC : ");
    DebugDrawText(620, 560, "OP4 : ");
    
    DebugDrawText(620, 580, "RES : ");
    
    DebugDrawText(760, 500, "OPRT : ");
    
    DebugDrawText(760, 520, "REG_WB : ");
    DebugDrawText(760, 530, "WB : ");
    DebugDrawText(760, 540, "VCCWB : ");
    
    // SFU
    DebugDrawRect(1160, 480, 120, 160, IM_COL32(255, 255, 255, 255), 2.0f);
    DebugDrawText(1180, 500, "Warp# : ");
    DebugDrawText(1180, 510, "WarpID : ");
    
    DebugDrawText(1180, 530, "OPA : ");
    DebugDrawText(1180, 540, "OPRT : ");
    DebugDrawText(1180, 560, "RES : ");
    DebugDrawText(1180, 570, "REG_WB : ");
    // no global font was pushed earlier
}
