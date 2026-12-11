#ifndef BENNO_RAYLIB_METAL_API_H
#define BENNO_RAYLIB_METAL_API_H
#include "raylib.h"
#include <stdbool.h>
#include <stddef.h>
// Headless rendering for tests; same rlgl and raylib calls as a window frame.
bool MetalRaylibInitOffscreen(int width, int height);
bool MetalRaylibReadPixels(void *rgba, size_t capacity);
bool MetalRaylibFrameOK(void);
#endif
