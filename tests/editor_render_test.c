#include "../framework/editor_view.h"
#include "raymath.h"
#include "rlgl.h"
#include <stdio.h>
#include <stdlib.h>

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
    RenderTexture2D target=EngineLoadRenderTarget(160,96);
    if(!IsRenderTextureValid(target))return 2;
    if(!same(projection,rlGetMatrixProjection())||!same(modelview,rlGetMatrixModelview()))return 3;
    EnginePreviewPass pass;
    Camera3D cam={.position={0,0,5},.target={0,0,0},.up={0,1,0},.fovy=60,.projection=CAMERA_PERSPECTIVE};
    EngineBeginPreview(&pass,target,cam,BLUE,.1,100);
    DrawTriangle3D((Vector3){-2,-2,0},(Vector3){2,-2,0},(Vector3){0,2,0},RED);
    EngineEndPreview(&pass);
    if(!same(projection,rlGetMatrixProjection())||!same(modelview,rlGetMatrixModelview()))return 4;
    Image image=LoadImageFromTexture(target.texture);
    if(!image.data)return 5;
    int geometry=nearColor(GetImageColor(image,80,48),RED);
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
    EngineEndRenderTarget(&render);
    EngineDrawPreview(target,viewport);
    DrawRectangle(200,20,30,30,GREEN);
    rlDrawRenderBatchActive();
    Image screen=LoadImageFromScreen();
    if(!screen.data)return 8;
    int correct=nearColor(GetImageColor(screen,100,35),BLUE)&&
        nearColor(GetImageColor(screen,100,100),RED)&&nearColor(GetImageColor(screen,210,30),GREEN);
    UnloadImage(screen);
    EngineUnloadRenderTarget(&target);
    EndDrawing();
    CloseWindow();
    if(!correct){fprintf(stderr,"Preview orientation or HUD composition incorrect\n");return 9;}
    puts("Editor preview rendering passed");
    return 0;
}
