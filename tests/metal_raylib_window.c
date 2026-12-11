#include <SDL.h>
#include "raylib_metal_api.h"
#include "rlgl.h"
int main(int argc,char **argv)
{
    (void)argc;(void)argv;InitWindow(0,0,"Raylib Metal test");
    if(!IsWindowReady())return 1;
    SetTargetFPS(60);
    while(!WindowShouldClose()){
        BeginDrawing();ClearBackground(DARKBLUE);
        DrawRectangle(20,20,100,100,ORANGE);DrawCircle(180,80,40,LIME);
        DrawLine(20,150,220,150,WHITE);
        BeginMode3D((Camera3D){{3,3,3},{0,0,0},{0,1,0},45,CAMERA_PERSPECTIVE});
        rlBegin(RL_TRIANGLES);rlColor4ub(255,100,20,255);
        rlVertex3f(-1,0,0);rlVertex3f(1,0,0);rlVertex3f(0,2,0);rlEnd();
        EndMode3D();EndDrawing();
    }
    CloseWindow();return 0;
}
