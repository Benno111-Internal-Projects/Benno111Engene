#include "editor_view.h"
#include "raymath.h"
#include "rlgl.h"
#include <string.h>
#if defined(RENDER_FRAMEWORK_IOS)
#include <OpenGLES/ES2/gl.h>
#include "rl_metal_scene.h"
#elif defined(RENDER_FRAMEWORK_MOBILE)
#include <GLES2/gl2.h>
#elif defined(__APPLE__)
#include <OpenGL/gl3.h>
#else
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h>
#ifndef WINGDIAPI
#define WINGDIAPI DECLSPEC_IMPORT
#endif
#endif
#if !defined(_WIN32)
#define GL_GLEXT_PROTOTYPES
#endif
#include <GL/gl.h>
#endif

static EngineRenderPass SaveDrawable(void)
{
    EngineRenderPass state = {0};
    rlDrawRenderBatchActive();
#if defined(RENDER_FRAMEWORK_IOS)
    if(rlMetalSceneActive()){
        state.framebuffer=(int)rlGetActiveFramebuffer();
        rlMetalSceneGetViewport(state.viewport);
        state.projection=rlGetMatrixProjection();state.modelview=rlGetMatrixModelview();
        state.width=rlGetFramebufferWidth();state.height=rlGetFramebufferHeight();
        return state;
    }
#endif
#if defined(RENDER_FRAMEWORK_MOBILE)
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &state.framebuffer);
#else
    state.framebuffer = (int)rlGetActiveFramebuffer();
#endif
#if !defined(_WIN32)
    // SDL/UIKit presents the currently bound color renderbuffer.
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &state.renderbuffer);
#endif
    glGetIntegerv(GL_VIEWPORT, state.viewport);
    state.projection = rlGetMatrixProjection();
    state.modelview = rlGetMatrixModelview();
    state.width = rlGetFramebufferWidth();
    state.height = rlGetFramebufferHeight();
    return state;
}
static void RestoreDrawable(EngineRenderPass state)
{
    rlEnableFramebuffer((unsigned int)state.framebuffer);
#if defined(RENDER_FRAMEWORK_IOS)
    if(!rlMetalSceneActive())
#endif
#if !defined(_WIN32)
    glBindRenderbuffer(GL_RENDERBUFFER, (unsigned int)state.renderbuffer);
#endif
    rlViewport(state.viewport[0], state.viewport[1], state.viewport[2], state.viewport[3]);
    rlSetFramebufferWidth(state.width);
    rlSetFramebufferHeight(state.height);
    rlSetMatrixProjection(state.projection);
    rlSetMatrixModelview(state.modelview);
}
RenderTexture2D EngineLoadRenderTarget(int width, int height)
{
#if defined(RENDER_FRAMEWORK_IOS)
    if(rlMetalSceneActive()){rlMetalSceneSkip();return (RenderTexture2D){0};}
#endif
    EngineRenderPass state = SaveDrawable();
    RenderTexture2D target = {0};
    if (width > 0 && height > 0) {
        target = LoadRenderTexture(width,height);
        if (!IsRenderTextureValid(target) || !rlFramebufferComplete(target.id)) {
            if (target.id) UnloadRenderTexture(target);
            target = (RenderTexture2D){0};
        }
#if defined(RENDER_FRAMEWORK_IOS)
        // The GLES2 extension table can underreport depth precision. Prefer
        // a real 24-bit depth attachment on Apple hardware when supported.
        if (target.id && target.depth.id) {
            glBindRenderbuffer(GL_RENDERBUFFER,target.depth.id);
            GLint bits=0;
            glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_DEPTH_SIZE,&bits);
            const char *extensions=(const char *)glGetString(GL_EXTENSIONS);
            if(bits>0 && bits<24 && extensions && strstr(extensions,"GL_OES_depth24")){
                glRenderbufferStorage(GL_RENDERBUFFER,0x81A6 /* GL_DEPTH_COMPONENT24_OES */,width,height);
                if(!rlFramebufferComplete(target.id)){
                    glBindRenderbuffer(GL_RENDERBUFFER,target.depth.id);
                    glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT16,width,height);
                    if(!rlFramebufferComplete(target.id)){
                        UnloadRenderTexture(target);
                        target=(RenderTexture2D){0};
                    }
                }
            }
        }
#endif
        if (target.texture.id) SetTextureFilter(target.texture,TEXTURE_FILTER_BILINEAR);
    }
    RestoreDrawable(state);
    return target;
}
void EngineUnloadRenderTarget(RenderTexture2D *target)
{
    if (!target) return;
    if (target->id || target->texture.id || target->depth.id) {
        EngineRenderPass state = SaveDrawable();
        UnloadRenderTexture(*target);
        RestoreDrawable(state);
    }
    *target = (RenderTexture2D){0};
}
void EngineBeginRenderTarget(EngineRenderPass *pass, RenderTexture2D target)
{
    *pass = SaveDrawable();
    BeginTextureMode(target);
}
void EngineEndRenderTarget(const EngineRenderPass *pass)
{
    EndTextureMode();
    RestoreDrawable(*pass);
}
void EngineOrbitStop(EngineOrbitCamera *camera) { camera->dragging = false; }
void EngineOrbitAdjust(EngineOrbitCamera *camera, float orbit, float tilt, float distance, float minTilt)
{
    camera->orbit += orbit;
    camera->tilt = Clamp(camera->tilt + tilt,minTilt,1.45f);
    camera->distance = Clamp(camera->distance + distance,25,230);
}
void EngineOrbitDrag(EngineOrbitCamera *camera, InputPointer pointer, Rectangle viewport, float minTilt, bool zoom)
{
    bool inside = CheckCollisionPointRec(pointer.position,viewport);
    if (pointer.pressed) {
        camera->dragging = inside;
        camera->pointer = pointer.position;
    }
    if (camera->dragging && pointer.down) {
        Vector2 delta = Vector2Subtract(pointer.position,camera->pointer);
        EngineOrbitAdjust(camera,delta.x*0.006f,-delta.y*0.006f,0,minTilt);
        camera->pointer = pointer.position;
    }
    if (!pointer.down) EngineOrbitStop(camera);
    if (zoom && inside && pointer.wheel) EngineOrbitAdjust(camera,0,0,-7*pointer.wheel,minTilt);
}
Camera3D EngineOrbitView(const EngineOrbitCamera *camera, Vector3 target, float distance, float minTilt)
{
    float tilt = fmaxf(minTilt,camera->tilt), horizontal = cosf(tilt)*distance;
    return (Camera3D){
        .position = {target.x+cosf(camera->orbit)*horizontal,target.y+sinf(tilt)*distance,target.z+sinf(camera->orbit)*horizontal},
        .target=target,.up={0,1,0},.fovy=57,.projection=CAMERA_PERSPECTIVE
    };
}
Ray EnginePreviewRay(RenderTexture2D target, Rectangle viewport, Vector2 pointer, Camera3D camera, double nearPlane, double farPlane)
{
    int w=target.texture.width,h=target.texture.height;
    Vector2 pixel={(pointer.x-viewport.x)*w/viewport.width,(pointer.y-viewport.y)*h/viewport.height};
    // Windows headers reserve near/far as legacy macros.
    double previousNear=rlGetCullDistanceNear(),previousFar=rlGetCullDistanceFar();
    if (nearPlane>0 && farPlane>nearPlane) rlSetClipPlanes(nearPlane,farPlane);
    Ray ray=GetScreenToWorldRayEx(pixel,camera,w,h);
    rlSetClipPlanes(previousNear,previousFar);
    return ray;
}
Rectangle EngineEditorToolBounds(Rectangle map, Vector2 inset, int screenWidth, int screenHeight, int tool, int count, bool touch)
{
    if (count<=0 || tool<0 || tool>=count) return (Rectangle){0};
    float left=map.x+map.width+16,available=fmaxf(0,screenWidth-left-inset.x-16);
    int columns=touch && count>20 && available>=360 ? 3 : 2;
    int rows=(count+columns-1)/columns;
    float width=fmaxf(0,(available-4*(columns-1))/columns);
    float step=fmaxf(4,fminf(touch?64:43,(screenHeight-100.0f-2*inset.y)/rows));
    return (Rectangle){left+(tool%columns)*(width+4),53+inset.y+(tool/columns)*step,width,step-4};
}
void EngineBeginPreview(EnginePreviewPass *pass, RenderTexture2D target, Camera3D camera, Color background, double nearPlane, double farPlane)
{
    EngineBeginRenderTarget(&pass->render,target);
#if defined(RENDER_FRAMEWORK_IOS)
    if(rlMetalSceneActive()){
        pass->nearPlane=rlGetCullDistanceNear();pass->farPlane=rlGetCullDistanceFar();
        if(nearPlane>0&&farPlane>nearPlane)rlSetClipPlanes(nearPlane,farPlane);
        BeginMode3D(camera);return;
    }
#endif
    // Offscreen 3D previews must not inherit state from transparent water,
    // menu composition, or a clipped UI. In particular glClear respects
    // both the scissor and depth write masks.
    pass->depthTest=glIsEnabled(GL_DEPTH_TEST);
    pass->cull=glIsEnabled(GL_CULL_FACE);
    pass->scissor=glIsEnabled(GL_SCISSOR_TEST);
    glGetBooleanv(GL_DEPTH_WRITEMASK,&pass->depthWrite);
    glGetBooleanv(GL_COLOR_WRITEMASK,pass->colorWrite);
    glGetIntegerv(GL_DEPTH_FUNC,&pass->depthFunc);
    glGetIntegerv(GL_CULL_FACE_MODE,&pass->cullMode);
    glGetIntegerv(GL_FRONT_FACE,&pass->frontFace);
    glGetFloatv(GL_DEPTH_RANGE,pass->depthRange);
    glGetFloatv(GL_DEPTH_CLEAR_VALUE,&pass->clearDepth);
    glDisable(GL_SCISSOR_TEST);
    glDepthMask(GL_TRUE);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glDepthFunc(GL_LEQUAL);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glEnable(GL_CULL_FACE);
#if defined(RENDER_FRAMEWORK_MOBILE)
    glDepthRangef(0,1);
    glClearDepthf(1);
#else
    glDepthRange(0,1);
    glClearDepth(1);
#endif
    ClearBackground(background);
    pass->nearPlane=rlGetCullDistanceNear();
    pass->farPlane=rlGetCullDistanceFar();
    if (nearPlane>0 && farPlane>nearPlane) rlSetClipPlanes(nearPlane,farPlane);
    BeginMode3D(camera);
}
void EngineEndPreview(const EnginePreviewPass *pass)
{
    EndMode3D();
    rlSetClipPlanes(pass->nearPlane,pass->farPlane);
    EngineEndRenderTarget(&pass->render);
#if defined(RENDER_FRAMEWORK_IOS)
    if(rlMetalSceneActive())return;
#endif
    glDepthMask(pass->depthWrite);
    glColorMask(pass->colorWrite[0],pass->colorWrite[1],pass->colorWrite[2],pass->colorWrite[3]);
    glDepthFunc((unsigned int)pass->depthFunc);
    glCullFace((unsigned int)pass->cullMode);
    glFrontFace((unsigned int)pass->frontFace);
#if defined(RENDER_FRAMEWORK_MOBILE)
    glDepthRangef(pass->depthRange[0],pass->depthRange[1]);
    glClearDepthf(pass->clearDepth);
#else
    glDepthRange(pass->depthRange[0],pass->depthRange[1]);
    glClearDepth(pass->clearDepth);
#endif
    if(pass->depthTest)glEnable(GL_DEPTH_TEST);else glDisable(GL_DEPTH_TEST);
    if(pass->cull)glEnable(GL_CULL_FACE);else glDisable(GL_CULL_FACE);
    if(pass->scissor)glEnable(GL_SCISSOR_TEST);else glDisable(GL_SCISSOR_TEST);
}
void EngineDrawPreview(RenderTexture2D target, Rectangle viewport)
{
    Texture2D texture=target.texture;
    DrawTexturePro(texture,(Rectangle){0,0,(float)texture.width,-(float)texture.height},viewport,(Vector2){0},0,WHITE);
}
