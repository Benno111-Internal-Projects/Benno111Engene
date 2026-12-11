#ifndef BENNO_RL_METAL_H
#define BENNO_RL_METAL_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef void *RLMetalContext;
typedef void *RLMetalMesh;
typedef void *RLMetalTexture;
struct SDL_Window;
/* All calls must run on the owning render thread (main thread for SDL).
   Vertices contain OpenGL-style homogeneous positions or model positions;
   mvp is column-major, NULL means identity. Textures contain RGBA8 pixels. */
typedef struct RLMetalVertex {
    float position[4], color[4], uv[2];
} RLMetalVertex;
bool rlMetalDeviceAvailable(void);
RLMetalContext rlMetalCreate(void);
void rlMetalDestroy(RLMetalContext context);
bool rlMetalAttachWindow(RLMetalContext context, struct SDL_Window *window);
bool rlMetalBeginFrame(RLMetalContext context, const float clear[4]);
bool rlMetalBeginOffscreen(RLMetalContext context, unsigned width, unsigned height, const float clear[4]);
RLMetalMesh rlMetalCreateMesh(RLMetalContext context, const RLMetalVertex *vertices, size_t count,
                             const uint16_t *indices, size_t indexCount);
void rlMetalDestroyMesh(RLMetalMesh mesh);
RLMetalTexture rlMetalCreateTexture(RLMetalContext context, unsigned width, unsigned height, const void *rgba);
void rlMetalDestroyTexture(RLMetalTexture texture);
/* Draw a range of triangles, in index units for indexed meshes. */
bool rlMetalDraw(RLMetalContext context, RLMetalMesh mesh, RLMetalTexture texture,
                 size_t first, size_t count, const float *mvp, bool depth);
bool rlMetalEndFrame(RLMetalContext context);
/* Read the last completed offscreen pass, top-down RGBA8, tightly packed. */
bool rlMetalReadPixels(RLMetalContext context, void *rgba, size_t capacity);
#ifdef __cplusplus
}
#endif
#endif
