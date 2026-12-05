#include "game_window.h"
#include "raylib.h"
#include "window.h"

bool GameFullscreenActive(void)
{
    return IsWindowFullscreen() || IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE);
}

void ToggleStarterFullscreen(void)
{
    if (!CanToggleGameFullscreen()) return;

#if defined(__linux__) && !defined(PLATFORM_ANDROID)
    static int windowedWidth, windowedHeight;
    static bool wasMaximized;
    // Native fullscreen lets the Linux compositor manage decorations and
    // placement. Wayland cannot position an emulated borderless window.
    if (IsWindowFullscreen())
    {
        ToggleFullscreen();
        if (!IsWindowFullscreen())
        {
            if (windowedWidth > 0 && windowedHeight > 0)
                SetWindowSize(windowedWidth, windowedHeight);
            if (wasMaximized) MaximizeWindow();
        }
        return;
    }

    windowedWidth = GetScreenWidth();
    windowedHeight = GetScreenHeight();
    wasMaximized = IsWindowMaximized();
    int monitor = GetCurrentMonitor();
    if (monitor >= 0 && monitor < GetMonitorCount())
    {
        int width = GetMonitorWidth(monitor), height = GetMonitorHeight(monitor);
        // raylib uses the requested window size to choose the fullscreen mode.
        if (width > 0 && height > 0) SetWindowSize(width, height);
    }
    ToggleFullscreen();
    if (!IsWindowFullscreen() && windowedWidth > 0 && windowedHeight > 0)
        SetWindowSize(windowedWidth, windowedHeight);
#else
    ToggleGameFullscreen();
#endif
}
