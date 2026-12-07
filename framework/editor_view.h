#ifndef BENNO_EDITOR_VIEW_H
#define BENNO_EDITOR_VIEW_H
#include "raylib.h"
#include "input.h"

// A render pass restores the native framebuffer, viewport and 2D matrices.
// Preserve the drawable renderbuffer on GL platforms that expose the binding API.
// Use paired Begin/End calls on the render thread; do not nest texture passes.
typedef struct EngineRenderPass {
    int framebuffer, viewport[4], width, height, renderbuffer;
    Matrix projection, modelview;
} EngineRenderPass;
RenderTexture2D EngineLoadRenderTarget(int width, int height);
void EngineUnloadRenderTarget(RenderTexture2D *target);
void EngineBeginRenderTarget(EngineRenderPass *pass, RenderTexture2D target);
void EngineEndRenderTarget(const EngineRenderPass *pass);

typedef struct EngineOrbitCamera {
    float orbit, tilt, distance;
    Vector2 pointer;
    bool dragging;
} EngineOrbitCamera;
void EngineOrbitStop(EngineOrbitCamera *camera);
void EngineOrbitAdjust(EngineOrbitCamera *camera, float orbit, float tilt, float distance, float minTilt);
void EngineOrbitDrag(EngineOrbitCamera *camera, InputPointer pointer, Rectangle viewport, float minTilt, bool zoom);
Camera3D EngineOrbitView(const EngineOrbitCamera *camera, Vector3 target, float distance, float minTilt);
Ray EnginePreviewRay(RenderTexture2D target, Rectangle viewport, Vector2 pointer, Camera3D camera, double nearPlane, double farPlane);
Rectangle EngineEditorToolBounds(Rectangle map, Vector2 inset, int screenWidth, int screenHeight, int tool, int count, bool touch);
typedef struct EnginePreviewPass {
    EngineRenderPass render;
    double nearPlane, farPlane;
    int depthFunc,cullMode,frontFace;
    unsigned char depthTest,depthWrite,cull,scissor,colorWrite[4];
    float depthRange[2],clearDepth;
} EnginePreviewPass;
void EngineBeginPreview(EnginePreviewPass *pass, RenderTexture2D target, Camera3D camera, Color background, double nearPlane, double farPlane);
void EngineEndPreview(const EnginePreviewPass *pass);
void EngineDrawPreview(RenderTexture2D target, Rectangle viewport);
#endif
