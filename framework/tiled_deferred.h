#ifndef BENNO_TILED_DEFERRED_H
#define BENNO_TILED_DEFERRED_H
#include "raylib.h"
enum { ENGINE_TILE_SIZE=16, ENGINE_TILE_LIGHTS=8, ENGINE_DEFERRED_LIGHTS=32 };
typedef struct EnginePointLight { Vector3 position; float radius; Vector3 color; float intensity; } EnginePointLight;
typedef struct EngineDeferred {
    RenderTexture2D gbuffer;
    Texture2D normal, tileTexture;
    Shader resolve;
    unsigned char *tiles;
    int width,height,cols,rows;
    Matrix inverseViewProjection;
    bool failed,active;
} EngineDeferred;
bool EngineDeferredSupported(void);
// Call with the default framebuffer active, outside BeginMode3D and menu targets.
// On success begins the opaque G-buffer pass; otherwise leaves forward rendering available.
bool EngineDeferredBegin(EngineDeferred *renderer, Camera3D camera);
// Ends the opaque pass, resolves color and depth into the screen, and leaves 2D mode.
void EngineDeferredEnd(EngineDeferred *renderer, Camera3D camera, const EnginePointLight *lights, int count);
void EngineDeferredClose(EngineDeferred *renderer);
void EngineDeferredGeometry(Shader shader, bool enabled);
#endif
