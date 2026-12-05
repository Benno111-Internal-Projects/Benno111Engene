#ifndef RENDER_FRAMEWORK_WINDOW_H
#define RENDER_FRAMEWORK_WINDOW_H

#include <stdbool.h>

bool CanToggleGameFullscreen(void);
// Load the executable's embedded Windows icon into the native window.
// Returns false on unsupported platforms or if the resource is missing.
bool EngineSetWindowIconResource(int resourceId);

// Restore the screen framebuffer and render state before clearing a new frame.
void PrepareWindowFrame(void);

// Toggle borderless fullscreen on the current monitor. Call on the window thread.
void ToggleGameFullscreen(void);

#endif
