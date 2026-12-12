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
    float position[4], color[4], uv[2], normal[4];
} RLMetalVertex;
bool rlMetalDeviceAvailable(void);
RLMetalContext rlMetalCreate(void);
void rlMetalDestroy(RLMetalContext context);
bool rlMetalAttachWindow(RLMetalContext context, struct SDL_Window *window);
/* Attach a caller-owned CAMetalLayer, without changing the SDL window or GL
   context. The caller manages its drawableSize and removes it after destroy. */
bool rlMetalAttachLayer(RLMetalContext context, void *layer);
bool rlMetalBeginFrame(RLMetalContext context, const float clear[4]);
bool rlMetalBeginOffscreen(RLMetalContext context, unsigned width, unsigned height, const float clear[4]);
RLMetalMesh rlMetalCreateMesh(RLMetalContext context, const RLMetalVertex *vertices, size_t count,
                             const uint16_t *indices, size_t indexCount);
// Transient meshes share a GPU buffer owned by the current command buffer.
// They must not be cached beyond that command buffer.
RLMetalMesh rlMetalCreateTransientMesh(RLMetalContext context,const RLMetalVertex *vertices,size_t count,
                                      const uint16_t *indices,size_t indexCount);
void rlMetalDestroyMesh(RLMetalMesh mesh);
RLMetalTexture rlMetalCreateTexture(RLMetalContext context, unsigned width, unsigned height, const void *rgba);
RLMetalTexture rlMetalCreateRenderTexture(RLMetalContext context,unsigned width,unsigned height,bool depth);
bool rlMetalBeginTarget(RLMetalContext context,RLMetalTexture color,RLMetalTexture depth,const float *clear);
void rlMetalEndPass(RLMetalContext context);
bool rlMetalHasDrawable(RLMetalContext context);
// Return an owned replacement texture with asynchronously generated mip levels.
RLMetalTexture rlMetalGenerateMipmaps(RLMetalContext context,RLMetalTexture texture);
RLMetalTexture rlMetalCreateCubemap(RLMetalContext context,unsigned size,const void *rgbaFaces);
void rlMetalDestroyTexture(RLMetalTexture texture);
typedef enum RLMetalLightingMode {
    RL_METAL_UNLIT, RL_METAL_MODEL, RL_METAL_TERRAIN, RL_METAL_MAZE, RL_METAL_WATER, RL_METAL_SKY, RL_METAL_BLUR
} RLMetalLightingMode;
/* Each parameter row is a float4 shared with MSL. Matrices are column-major.
 * 0: mode,fog,rigged,headClip; 1: light direction,wetHair;
 * 2: maze light offset,fringe; 3: elevation; 4: maze dimensions,flicker,arena;
 * 5: flashlight position,enabled; 6: flashlight direction;
 * 7/8: head bounds; 9: water eye position,time; 10: submerged,repeat texture,flip target UV,point filter.
 * Blur mode uses row 3.xy for sampling step. */
typedef struct RLMetalLighting {
    float p[11][4];
    float normalMatrix[16],modelMatrix[16],headInverse[16];
} RLMetalLighting;
/* Queue a staged RGBA8 update before the next render pass, without a GPU wait. */
bool rlMetalUpdateTextureRegion(RLMetalContext context,RLMetalTexture texture,unsigned x,unsigned y,
                                unsigned width,unsigned height,const void *rgba);
bool rlMetalUpdateTexture(RLMetalContext context, RLMetalTexture texture,
                          unsigned width, unsigned height, const void *rgba);
/* Draw a range of triangles, in index units for indexed meshes. */
bool rlMetalDraw(RLMetalContext context, RLMetalMesh mesh, RLMetalTexture texture,
                 size_t first, size_t count, const float *mvp, bool depth);
/* Native draw state for the shared raylib submission path. Coordinates use
   Metal's top-left framebuffer origin. */
typedef enum RLMetalBlendMode {
    RL_METAL_BLEND_ALPHA,RL_METAL_BLEND_OPAQUE,RL_METAL_BLEND_ADDITIVE,RL_METAL_BLEND_EXPOSURE,
    RL_METAL_BLEND_MULTIPLIED,RL_METAL_BLEND_ADD_COLORS,RL_METAL_BLEND_SUBTRACT_COLORS,RL_METAL_BLEND_PREMULTIPLY
} RLMetalBlendMode;
typedef enum RLMetalCullMode { RL_METAL_CULL_NONE,RL_METAL_CULL_BACK,RL_METAL_CULL_FRONT } RLMetalCullMode;
typedef struct RLMetalSceneDrawState {
    float tint[4];
    int viewport[4], scissor[4];
    bool depthTest, depthWrite, lines, scissorEnabled;
    bool colorMaskSet,wireframe;
    unsigned colorMask; // RGBA bits: 1,2,4,8
    RLMetalCullMode cull;
    RLMetalLighting lighting;
    RLMetalBlendMode blend;
    RLMetalTexture secondary, tertiary, cubemap;
} RLMetalSceneDrawState;
bool rlMetalDrawScene(RLMetalContext context, RLMetalMesh mesh, RLMetalTexture texture,
                      size_t first, size_t count, const float *mvp, const RLMetalSceneDrawState *state);
bool rlMetalClearFrame(RLMetalContext context, const float clear[4]);
bool rlMetalEndFrame(RLMetalContext context);
/* Release an unsubmitted drawable without presenting it. */
void rlMetalAbortFrame(RLMetalContext context);
/* Read the last completed offscreen pass, top-down RGBA8, tightly packed. */
bool rlMetalReadPixels(RLMetalContext context, void *rgba, size_t capacity);
// Explicit readback only: may block, never call in the frame update hot path.
bool rlMetalReadTexture(RLMetalContext context,RLMetalTexture texture,void *rgba,size_t capacity);
#ifdef __cplusplus
}
#endif
#endif
