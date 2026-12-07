#include "../framework/editor_view.h"
#include "raymath.h"
#include "rlgl.h"
#include <stdio.h>
#include <stdlib.h>
#if defined(__APPLE__)
#include <OpenGL/gl3.h>
#elif !defined(_WIN32)
#define GL_GLEXT_PROTOTYPES
#include <GL/gl.h>
#endif

#if !defined(_WIN32)
static int renderbufferMatches(GLuint expected)
{
    GLint bound=0;
    glGetIntegerv(GL_RENDERBUFFER_BINDING,&bound);
    if ((GLuint)bound==expected) return 1;
    fprintf(stderr,"Drawable renderbuffer binding changed: expected %u, got %d\n",(unsigned)expected,(int)bound);
    return 0;
}
#endif

static int same(Matrix a, Matrix b)
{
    float16 x=MatrixToFloatV(a),y=MatrixToFloatV(b);
    for(int i=0;i<16;++i)if(fabsf(x.v[i]-y.v[i])>.0001f)return 0;
    return 1;
}
static int nearColor(Color a,Color b)
{
    return abs((int)a.r-b.r)<12&&abs((int)a.g-b.g)<12&&abs((int)a.b-b.b)<12;
}
int main(void)
{
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(320,240,"Editor preview regression");
    if(!IsWindowReady())return 1;
    BeginDrawing();
    ClearBackground(BLACK);
    rlTranslatef(12,9,0);
    rlScalef(.8f,.8f,1);
    Matrix projection=rlGetMatrixProjection(),modelview=rlGetMatrixModelview();
#if !defined(_WIN32)
    // Stand in for UIKit's nonzero presentation renderbuffer. The preview
    // depth allocation must not leave the renderbuffer binding at zero.
    GLuint drawable=0;
    GLint previousRenderbuffer=0;
    glGetIntegerv(GL_RENDERBUFFER_BINDING,&previousRenderbuffer);
    glGenRenderbuffers(1,&drawable);
    if(!drawable)return 10;
    glBindRenderbuffer(GL_RENDERBUFFER,drawable);
#endif
    RenderTexture2D target=EngineLoadRenderTarget(160,96);
#if !defined(_WIN32)
    if(!renderbufferMatches(drawable))return 11;
#endif
    if(!IsRenderTextureValid(target))return 2;
    if(!same(projection,rlGetMatrixProjection())||!same(modelview,rlGetMatrixModelview()))return 3;
    EnginePreviewPass pass;
    Camera3D cam={.position={0,0,5},.target={0,0,0},.up={0,1,0},.fovy=60,.projection=CAMERA_PERSPECTIVE};
    // Seed a nearer surface, then leave depth writes disabled and the
    // scissor restricted. The next preview must clear the *entire* target.
    EngineBeginPreview(&pass,target,cam,BLACK,.1,100);
    DrawTriangle3D((Vector3){-2,-2,3},(Vector3){2,-2,3},(Vector3){0,2,3},GREEN);
    EngineEndPreview(&pass);
    rlDisableDepthMask();
    rlEnableScissorTest();
    rlScissor(0,0,1,1);
    EngineBeginPreview(&pass,target,cam,BLUE,.1,100);
    DrawTriangle3D((Vector3){-2,-2,0},(Vector3){2,-2,0},(Vector3){0,2,0},RED);
    EngineEndPreview(&pass);
#if !defined(_WIN32)
    if(!renderbufferMatches(drawable))return 12;
#endif
    if(!same(projection,rlGetMatrixProjection())||!same(modelview,rlGetMatrixModelview()))return 4;
    // The preview also restores the caller's mask and clipping state.
    if(!pass.scissor||pass.depthWrite)return 15;
    rlDisableScissorTest();
    rlEnableDepthMask();
    Image image=LoadImageFromTexture(target.texture);
    if(!image.data)return 5;
    int geometry=nearColor(GetImageColor(image,80,48),RED)&&nearColor(GetImageColor(image,2,2),BLUE);
    UnloadImage(image);
    if(!geometry){fprintf(stderr,"3D preview triangle not rendered\n");return 6;}
    Rectangle viewport={20,20,160,96};
    Ray ray=EnginePreviewRay(target,viewport,(Vector2){100,68},cam,.1,100);
    if(fabsf(ray.direction.x)>.001f||fabsf(ray.direction.y)>.001f||ray.direction.z>-.99f)return 7;
    EndMode2D();
    EngineRenderPass render;
    EngineBeginRenderTarget(&render,target);
    ClearBackground(RED);
    DrawRectangle(0,0,160,48,BLUE);
#if !defined(_WIN32)
    glBindRenderbuffer(GL_RENDERBUFFER,0);
#endif
    EngineEndRenderTarget(&render);
#if !defined(_WIN32)
    if(!renderbufferMatches(drawable))return 13;
#endif
    EngineDrawPreview(target,viewport);
    DrawRectangle(200,20,30,30,GREEN);
    rlDrawRenderBatchActive();
    Image screen=LoadImageFromScreen();
    if(!screen.data)return 8;
    int correct=nearColor(GetImageColor(screen,100,35),BLUE)&&
        nearColor(GetImageColor(screen,100,100),RED)&&nearColor(GetImageColor(screen,210,30),GREEN);
    UnloadImage(screen);
    EngineUnloadRenderTarget(&target);
#if !defined(_WIN32)
    if(!renderbufferMatches(drawable))return 14;
    glBindRenderbuffer(GL_RENDERBUFFER,(GLuint)previousRenderbuffer);
    glDeleteRenderbuffers(1,&drawable);
#endif
    EndDrawing();
    CloseWindow();
    if(!correct){fprintf(stderr,"Preview orientation or HUD composition incorrect\n");return 9;}
    puts("Editor preview rendering passed");
    return 0;
}
