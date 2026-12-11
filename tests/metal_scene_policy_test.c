#include "rl_metal_scene_policy.h"
#include <stdio.h>
#define CHECK(x) do { if(!(x)){fprintf(stderr,"%s failed at %d\n",#x,__LINE__);return 1;} } while(0)
int main(void)
{
    CHECK(MetalSceneRange(64,4,60));CHECK(!MetalSceneRange(64,4,61));
    CHECK(!MetalSceneRange(64,SIZE_MAX,1));CHECK(!MetalSceneRange(64,1,SIZE_MAX));
    CHECK(MetalSceneVertexRange(48,0,12,3,12));CHECK(!MetalSceneVertexRange(48,0,12,4,12));
    CHECK(!MetalSceneVertexRange(48,0,12,SIZE_MAX,12));CHECK(!MetalSceneVertexRange(48,0,0,0,12));
    CHECK(MetalScenePixelBytes(4096,4096)==67108864);CHECK(!MetalScenePixelBytes(4097,1));
    CHECK(!MetalScenePixelBytes(-1,20));
    uint8_t p[4],rgba[]={1,2,3,4},la[]={127,64};
    MetalSceneDecodePixel(SCENE_RGBA,rgba,p);CHECK(!memcmp(p,rgba,4));
    MetalSceneDecodePixel(SCENE_LA,la,p);CHECK(p[0]==127&&p[1]==127&&p[2]==127&&p[3]==64);
    uint16_t packed=0xf800;MetalSceneDecodePixel(SCENE_RGB565,(uint8_t*)&packed,p);
    CHECK(p[0]==255&&p[1]==0&&p[2]==0&&p[3]==255);
    packed=0x07c1;MetalSceneDecodePixel(SCENE_RGBA5551,(uint8_t*)&packed,p);
    CHECK(p[0]==0&&p[1]==255&&p[2]==0&&p[3]==255);
    packed=0x1234;MetalSceneDecodePixel(SCENE_RGBA4444,(uint8_t*)&packed,p);
    CHECK(p[0]==17&&p[1]==34&&p[2]==51&&p[3]==68);
    puts("16 native Metal scene policy checks passed");return 0;
}
