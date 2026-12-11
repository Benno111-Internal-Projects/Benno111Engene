#include "raylib_metal_api.h"
#include "rlgl.h"
#include <stdint.h>
#include <stdio.h>
#define CHECK(x) do { if(!(x)){fprintf(stderr,"%s failed at %d\n",#x,__LINE__);return 1;} } while(0)
static int Pixel(const uint8_t *p,int x,int y,int r,int g,int b){
    p+=(y*64+x)*4;
    return (r?p[0]>240:p[0]<10)&&(g?p[1]>240:p[1]<10)&&(b?p[2]>240:p[2]<10);
}
int main(void)
{
    CHECK(MetalRaylibInitOffscreen(64,64));
    const uint8_t green[]={0,255,0,255};
    Texture2D texture=LoadTextureFromImage((Image){(void*)green,1,1,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8});
    CHECK(IsTextureValid(texture));
    BeginDrawing();ClearBackground(BLUE);
    // Exact primary colors for readback, not raylib's named palette.
    ClearBackground((Color){0,0,255,255});
    DrawRectangle(8,8,16,16,(Color){255,0,0,255});
    DrawTexturePro(texture,(Rectangle){0,0,1,1},(Rectangle){32,8,16,16},(Vector2){0},0,WHITE);
    DrawLine(8,40,56,40,WHITE);
    rlBegin(RL_TRIANGLES);rlColor4ub(255,255,0,255);
    rlVertex2f(8,48);rlVertex2f(24,48);rlVertex2f(16,60);rlEnd();
    EndDrawing();CHECK(MetalRaylibFrameOK());
    uint8_t p[64*64*4];CHECK(MetalRaylibReadPixels(p,sizeof(p)));
    CHECK(Pixel(p,0,0,0,0,1));CHECK(Pixel(p,12,12,1,0,0));CHECK(Pixel(p,40,12,0,1,0));CHECK(Pixel(p,16,52,1,1,0));
    CHECK(Pixel(p,30,39,1,1,1)||Pixel(p,30,40,1,1,1));
    UnloadTexture(texture);CloseWindow();return 0;
}
