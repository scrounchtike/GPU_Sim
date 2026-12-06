
#ifndef DEBUG_WINDOW_HPP
#define DEBUG_WINDOW_HPP


namespace DebugWindow
{

int SetupWindow();

void CleanupWindow();
bool ShouldClose();

void RenderWindow();

void Run();

}


#endif // !DEBUG_WINDOW_HPP
