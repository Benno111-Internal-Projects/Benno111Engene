#include "rl_metal.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if(!(x)){fprintf(stderr,"failed: %s (%d)\n",#x,__LINE__);return 1;} } while(0)
int main(void)
{
    if(!rlMetalDeviceAvailable()){fprintf(stderr,"Metal device unavailable\n");return 77;}
    RLMetalContext c=rlMetalCreate();
    CHECK(c);
    const RLMetalVertex v[]={{{-.8f,-.8f,0,1},{1,1,1,1},{0,0}},
        {{.8f,-.8f,0,1},{1,1,1,1},{1,0}},{{0,.8f,0,1},{1,1,1,1},{.5f,1}}};
    const uint16_t indices[]={0,1,2}, invalid[]={0,1,3};
    CHECK(!rlMetalCreateMesh(c,v,3,invalid,3));
    RLMetalMesh m=rlMetalCreateMesh(c,v,3,indices,3);
    CHECK(m);
    const uint8_t red[]={255,0,0,255};
    RLMetalTexture t=rlMetalCreateTexture(c,1,1,red);
    CHECK(t);
    const float blue[]={0,0,1,1};
    CHECK(rlMetalBeginOffscreen(c,64,64,blue));
    CHECK(!rlMetalBeginOffscreen(c,64,64,blue));
    CHECK(!rlMetalDraw(c,m,t,1,3,NULL,true));
    CHECK(rlMetalDraw(c,m,t,0,3,NULL,true));
    CHECK(rlMetalEndFrame(c));
    uint8_t pixels[64*64*4];
    CHECK(!rlMetalReadPixels(c,pixels,10));
    CHECK(rlMetalReadPixels(c,pixels,sizeof(pixels)));
    const uint8_t *center=pixels+(32*64+32)*4;
    CHECK(center[0]>240&&center[1]<10&&center[2]<10&&center[3]>240);
    CHECK(pixels[0]<10&&pixels[1]<10&&pixels[2]>240);
    const uint8_t green[]={0,255,0,255};
    CHECK(!rlMetalUpdateTexture(c,t,2,1,green));
    CHECK(rlMetalUpdateTexture(c,t,1,1,green));
    CHECK(rlMetalBeginOffscreen(c,64,64,blue));
    CHECK(!rlMetalUpdateTexture(c,t,1,1,red));
    CHECK(rlMetalDraw(c,m,t,0,3,NULL,true));
    CHECK(rlMetalEndFrame(c));
    CHECK(rlMetalReadPixels(c,pixels,sizeof(pixels)));
    CHECK(center[0]<10&&center[1]>240&&center[2]<10);
    CHECK(rlMetalBeginOffscreen(c,64,64,blue));
    RLMetalSceneDrawState state={.tint={.5f,.5f,.5f,1},.viewport={0,0,64,64},
        .scissor={0,0,32,64},.scissorEnabled=true,.depthTest=true,.depthWrite=false};
    CHECK(rlMetalDrawScene(c,m,t,0,3,NULL,&state));
    CHECK(rlMetalEndFrame(c));
    CHECK(rlMetalReadPixels(c,pixels,sizeof(pixels)));
    const uint8_t *left=pixels+(32*64+25)*4;
    CHECK(left[0]<10&&left[1]>115&&left[1]<140&&left[2]<10);
    CHECK(center[2]>240);
    const uint8_t fullLight[]={255,255,255,255};
    RLMetalTexture lightmap=rlMetalCreateTexture(c,1,1,fullLight);
    CHECK(lightmap);
    state=(RLMetalSceneDrawState){.tint={1,1,1,1},.viewport={0,0,64,64},.secondary=lightmap};
    state.lighting.p[0][0]=RL_METAL_MAZE;
    state.lighting.p[4][0]=state.lighting.p[4][1]=4;
    CHECK(rlMetalBeginOffscreen(c,64,64,blue));
    CHECK(rlMetalDrawScene(c,m,t,0,3,NULL,&state));CHECK(rlMetalEndFrame(c));
    CHECK(rlMetalReadPixels(c,pixels,sizeof(pixels)));
    CHECK(center[1]>45&&center[1]<75);
    state.lighting.p[4][2]=1;
    CHECK(rlMetalBeginOffscreen(c,64,64,blue));
    CHECK(rlMetalDrawScene(c,m,t,0,3,NULL,&state));CHECK(rlMetalEndFrame(c));
    CHECK(rlMetalReadPixels(c,pixels,sizeof(pixels)));
    CHECK(center[1]>240);
    rlMetalDestroyTexture(lightmap);
    state=(RLMetalSceneDrawState){.tint={1,1,1,1},.viewport={0,0,64,64},.blend=RL_METAL_BLEND_EXPOSURE};
    const float gray[]={.25f,.25f,.25f,1};
    state.tint[0]=state.tint[1]=state.tint[2]=.25f;
    CHECK(rlMetalBeginOffscreen(c,64,64,gray));
    CHECK(rlMetalDrawScene(c,m,NULL,0,3,NULL,&state));CHECK(rlMetalEndFrame(c));
    CHECK(rlMetalReadPixels(c,pixels,sizeof(pixels)));
    CHECK(center[0]>=77&&center[0]<=83&&center[3]==255);
    state=(RLMetalSceneDrawState){.tint={1,1,1,1},.viewport={0,0,64,64}};
    state.lighting.p[0][0]=RL_METAL_MODEL;state.lighting.p[0][3]=1;
    for(int i=0;i<16;i++)state.lighting.headInverse[i]=(i%5==0)?1:0;
    for(int i=0;i<3;i++){state.lighting.p[7][i]=-1;state.lighting.p[8][i]=1;}
    CHECK(rlMetalBeginOffscreen(c,64,64,blue));
    CHECK(rlMetalDrawScene(c,m,t,0,3,NULL,&state));CHECK(rlMetalEndFrame(c));
    CHECK(rlMetalReadPixels(c,pixels,sizeof(pixels)));
    CHECK(center[2]>240&&center[1]<10);
    RLMetalTexture target=rlMetalCreateRenderTexture(c,32,32,false);
    RLMetalTexture depth=rlMetalCreateRenderTexture(c,32,32,true);
    CHECK(target&&depth);
    CHECK(!rlMetalBeginTarget(c,target,target,blue));
    CHECK(rlMetalBeginTarget(c,target,depth,blue));
    CHECK(rlMetalDraw(c,m,t,0,3,NULL,true));
    rlMetalEndPass(c);
    CHECK(rlMetalEndFrame(c));
    CHECK(rlMetalBeginOffscreen(c,64,64,blue));
    CHECK(rlMetalDraw(c,m,target,0,3,NULL,false));
    CHECK(rlMetalEndFrame(c));
    CHECK(rlMetalReadPixels(c,pixels,sizeof(pixels)));
    CHECK(center[1]>200);
    rlMetalDestroyTexture(target);rlMetalDestroyTexture(depth);
    const uint8_t solid[16]={0,255,0,255,0,255,0,255,0,255,0,255,0,255,0,255};
    RLMetalTexture base=rlMetalCreateTexture(c,2,2,solid);
    CHECK(base);
    RLMetalTexture mip=rlMetalGenerateMipmaps(c,base);
    CHECK(mip);rlMetalDestroyTexture(base);
    CHECK(rlMetalBeginOffscreen(c,64,64,blue));
    CHECK(rlMetalDraw(c,m,mip,0,3,NULL,false));CHECK(rlMetalEndFrame(c));
    CHECK(rlMetalReadPixels(c,pixels,sizeof(pixels)));CHECK(center[1]>240);
    rlMetalDestroyTexture(mip);
    CHECK(rlMetalBeginOffscreen(c,17,19,blue));
    CHECK(rlMetalEndFrame(c));
    CHECK(rlMetalReadPixels(c,pixels,sizeof(pixels)));
    CHECK(pixels[2]>240);
    rlMetalDestroyTexture(t);rlMetalDestroyMesh(m);rlMetalDestroy(c);
    return 0;
}
