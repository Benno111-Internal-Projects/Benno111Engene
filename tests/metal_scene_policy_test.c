#include "rl_metal_scene_policy.h"
#include "metal_frame_gate.h"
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
    CHECK(MetalSceneMipLevels(1,1)==1);
    CHECK(MetalSceneMipLevels(5,3)==3);
    CHECK(MetalSceneMipLevels(4096,4096)==13);
    CHECK(MetalSceneMipBytes(1,1)==4);
    CHECK(MetalSceneMipBytes(5,3)==72);
    CHECK(MetalSceneMipBytes(0,1)==0);
    CHECK(MetalSceneShaderKind("uniform mat4 mvp;", "uniform sampler2D texture0; uniform sampler2D lightmap; uniform vec2 mazeSize; uniform vec3 flashlightDirection;")==RL_METAL_MAZE);
    CHECK(!MetalSceneHasIdentifier("flashlightDirection","lightDirection"));
    CHECK(MetalSceneShaderKind("uniform mat4 mvp;", "uniform sampler2D texture0; uniform vec3 lightDirection;")==RL_METAL_MODEL);
    CHECK(MetalSceneShaderKind(NULL,"uniform vec2 blurStep; uniform sampler2D texture0;")==RL_METAL_BLUR);
    CHECK(MetalSceneShaderKind("mvp","texture0 flashlightDirection")==-1);
    CHECK(MetalSceneStreamOffset(1,32,288)==256);
    CHECK(MetalSceneStreamOffset(257,1,512)==SIZE_MAX);
    CHECK(MetalSceneStreamOffset(SIZE_MAX,1,SIZE_MAX)==SIZE_MAX);
    CHECK(MetalSceneTriangleChunk(65538)==65535);
    CHECK(MetalSceneTriangleChunk(6)==6);
    MetalFrameGate gate={0};
    CHECK(!MetalFrameCanAttempt(&gate,false));
    CHECK(!gate.attempted);
    CHECK(MetalFrameCanAttempt(&gate,true));
    CHECK(!MetalFrameCanAttempt(&gate,true));
    CHECK(!MetalFrameCanAttempt(&gate,false));
    CHECK(!MetalFrameFinish(&gate,false,false,1));
    CHECK(MetalFrameCanAttempt(&gate,true));
    CHECK(!MetalFrameFinish(&gate,true,false,2));
    CHECK(MetalFrameCanAttempt(&gate,true));
    CHECK(!MetalFrameFinish(&gate,true,false,11.9));
    CHECK(MetalFrameCanAttempt(&gate,true));
    CHECK(MetalFrameFinish(&gate,true,false,12));
    CHECK(!MetalFrameFinish(&gate,false,false,20));
    CHECK(MetalFrameCanAttempt(&gate,true));
    CHECK(!MetalFrameFinish(&gate,true,false,21));
    CHECK(MetalFrameCanAttempt(&gate,true));
    CHECK(!MetalFrameFinish(&gate,true,true,22));
    CHECK(MetalFrameCanAttempt(&gate,true));
    CHECK(!MetalFrameFinish(&gate,true,false,40));
    puts("Native Metal scene, mipmap and frame lifecycle checks passed");return 0;
}
