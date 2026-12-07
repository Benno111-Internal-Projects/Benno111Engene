#include "render_pipeline.h"
#include "render_workers.h"
#include <assert.h>
#include <stdlib.h>
#include "raymath.h"
typedef struct Result { int value; } Result;
static void Build(void *out,int a,int b,unsigned int variant,void *ctx){(void)ctx;((Result*)out)->value=a+b+(int)variant;}
static void Discard(void *out){(void)out;}
static void Count(int i,void *data){++((int*)data)[i];}
int main(void){
    // Pixel width stays fixed in a non-square viewport; clip crossing lines.
    Matrix identity=MatrixIdentity();Vector3 quad[4];
    assert(EngineBuildWireQuad(identity,identity,800,400,(Vector3){-.5f,0,0},(Vector3){.5f,0,0},2,quad));
    assert(fabsf((quad[2].y-quad[1].y)*200-2)<.001f);
    assert(quad[0].x<quad[1].x && quad[0].y<quad[3].y);
    assert(EngineBuildWireQuad(identity,identity,800,400,(Vector3){-2,0,0},(Vector3){.5f,0,0},2,quad));
    assert(fabsf(quad[0].x+1)<.001f);
    assert(!EngineBuildWireQuad(identity,identity,800,400,(Vector3){-2,0,0},(Vector3){-3,0,0},2,quad));
    assert(!EngineBuildWireQuad(identity,identity,800,400,(Vector3){0,0,0},(Vector3){0,0,0},2,quad));
    EngineRenderView view=EngineMakeRenderView((Camera3D){{0,0,0},{0,0,1},{0,1,0},60,CAMERA_PERSPECTIVE},800,600);
    assert(EngineSphereInView(view,(Vector3){0,0,5},1));
    assert(!EngineBoundsInView(view,(BoundingBox){{-1,-1,-10},{1,1,-8}},.1f,100));
    Mesh mesh={0};EngineMeshRange ranges[]={{&mesh,3,6,3},{&mesh,1,0,3},{&mesh,2,3,3}};
    EngineSortMeshRanges(ranges,3);assert(ranges[0].depth==1);
    assert(EngineCoalesceMeshRanges(ranges,3)==1&&ranges[0].indexCount==9);
    int hits[129]={0};EngineRenderWorkers *pool=EngineStartFrameWorkers();
    EngineRunFrameTasks(pool,129,Count,hits);for(int i=0;i<129;++i)assert(hits[i]==1);
    if(pool){
        for(int cycle=0;cycle<4;++cycle){
            EngineRenderWorkers *queue=EngineAttachRenderQueue(16,sizeof(Result),Build,Discard,NULL,NULL);
            assert(queue==pool);
            for(int i=0;i<16;++i)EngineRequestRenderJob(queue,i,i,2,3,true);
            Result r={0};assert(EngineTakeRenderJob(queue,0,true,&r)&&r.value==5);
            EngineDetachRenderQueue(queue);
            assert(EngineGetFrameWorkers()==pool);
        }
        EngineStopFrameWorkers(pool);
    }
    return 0;
}
