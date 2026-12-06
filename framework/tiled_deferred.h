#ifndef BENNO_TILED_DEFERRED_H
#define BENNO_TILED_DEFERRED_H
#include "raylib.h"
enum { ENGINE_TILE_SIZE=16, ENGINE_TILE_LIGHTS=8, ENGINE_DEFERRED_LIGHTS=32 };
typedef struct EnginePointLight { Vector3 position; float radius; Vector3 color; float intensity; } EnginePointLight;
// Optional per-scene global lighting. Zero enabled preserves legacy behavior.
typedef struct EngineGlobalLight { bool enabled; Vector3 direction, ambient, direct; } EngineGlobalLight;
typedef struct EngineDeferred {
    EngineGlobalLight globalLight;
    RenderTexture2D gbuffer, mobileNormal;
    Texture2D normal, tileTexture;
    Shader resolve;
    unsigned char *tiles, *uploadedTiles;
    struct {
        int inverseViewProjection, bufferSize, lightPositions, lightColors;
        int globalEnabled, globalDirection, globalAmbient, globalDirect;
        int normalBuffer, depthBuffer, tileBuffer, tileSize;
        int cameraPosition, cameraForward, cameraRight, cameraUp, rayScale, farPlane;
    } resolveLoc;
    int width,height,cols,rows;
    Matrix inverseViewProjection;
    bool failed,active,mobile;
} EngineDeferred;
bool EngineDeferredSupported(void);
// Call with the default framebuffer active, outside BeginMode3D and menu targets.
// On success begins the opaque G-buffer pass; otherwise leaves forward rendering available.
bool EngineDeferredBegin(EngineDeferred *renderer, Camera3D camera);
// Ends the opaque pass, resolves color and depth into the screen, and leaves 2D mode.
void EngineDeferredEnd(EngineDeferred *renderer, Camera3D camera, const EnginePointLight *lights, int count);
void EngineDeferredClose(EngineDeferred *renderer);
void EngineDeferredGeometry(Shader shader, bool enabled);
// Platform-independent opaque scene callback. On ES2 it is replayed for
// color, packed normals/linear depth and the native depth-only pass.
// Submit only opaque/alpha-cutout geometry; the callback must not update gameplay.
typedef void (*EngineDeferredDrawOpaque)(void *user);
bool EngineDeferredRender(EngineDeferred *renderer, Camera3D camera,
                          const EnginePointLight *lights, int count,
                          const Shader *geometryShaders, int shaderCount,
                          EngineDeferredDrawOpaque draw, void *user);
#endif
