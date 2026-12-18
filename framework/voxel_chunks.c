#include "voxel_chunks.h"
#include <stdlib.h>
#include <string.h>
VoxelCoord VoxelChunkCoord(VoxelCoord x) { VoxelCoord q=x/VOXEL_SIDE; return q-(x%VOXEL_SIDE<0); }
int VoxelIndex(int x,int y,int z) { return (y*VOXEL_SIDE+z)*VOXEL_SIDE+x; }
void VoxelWorldInit(VoxelWorld *w,VoxelGenerate g,VoxelRelease r,void *ctx) {
    memset(w,0,sizeof *w); w->generate=g; w->release=r; w->context=ctx;
}
VoxelChunk *VoxelWorldFind(VoxelWorld *w,VoxelCoord cx,VoxelCoord cz) {
    for(int i=0;i<VOXEL_CHUNK_MAX;i++) if(w->chunks[i].active && w->chunks[i].cx==cx && w->chunks[i].cz==cz) return &w->chunks[i];
    return 0;
}
static void dirtyNeighbors(VoxelWorld *w,VoxelCoord cx,VoxelCoord cz) {
    const int dx[]={0,1,-1,0,0},dz[]={0,0,0,1,-1};
    for(int i=0;i<5;i++){ VoxelChunk *c=VoxelWorldFind(w,cx+dx[i],cz+dz[i]); if(c)c->dirty=true; }
}
void VoxelWorldStream(VoxelWorld *w,VoxelCoord x,VoxelCoord z,int r) {
    if(!VoxelCoordinateValid(x)||!VoxelCoordinateValid(z))return;
    VoxelCoord cx=VoxelChunkCoord(x),cz=VoxelChunkCoord(z);
    if(r<0)r=0;
    if(r>VOXEL_RADIUS_MAX)r=VOXEL_RADIUS_MAX;
    for(int i=0;i<VOXEL_CHUNK_MAX;i++){
        VoxelChunk *c=&w->chunks[i];
        if(c->active && (c->cx<cx-r || c->cx>cx+r || c->cz<cz-r || c->cz>cz+r)){
            if(w->release)w->release(i,w->context);
            c->active=false; dirtyNeighbors(w,c->cx,c->cz);
        }
    }
    for(int d=0;d<=r;d++)for(int dz=-d;dz<=d;dz++)for(int dx=-d;dx<=d;dx++){
        if(abs(dx)!=d && abs(dz)!=d)continue;
        if(VoxelWorldFind(w,cx+dx,cz+dz))continue;
        for(int i=0;i<VOXEL_CHUNK_MAX;i++)if(!w->chunks[i].active){
            VoxelChunk *c=&w->chunks[i]; memset(c,0,sizeof *c);
            c->active=c->dirty=true;c->cx=cx+dx;c->cz=cz+dz;
            if(w->generate)w->generate(c,w->context);
            dirtyNeighbors(w,c->cx,c->cz);break;
        }
    }
}
void VoxelWorldDestroy(VoxelWorld *w) {
    for(int i=0;i<VOXEL_CHUNK_MAX;i++)if(w->chunks[i].active){
        if(w->release)w->release(i,w->context);
        w->chunks[i].active=false;
    }
}
static VoxelChunk *locate(VoxelWorld *w,VoxelCoord x,VoxelCoord y,VoxelCoord z,int *idx) {
    if(y<0||y>=VOXEL_HEIGHT)return 0;
    VoxelCoord cx=VoxelChunkCoord(x),cz=VoxelChunkCoord(z);
    *idx=VoxelIndex((int)(x-cx*VOXEL_SIDE),(int)y,(int)(z-cz*VOXEL_SIDE));
    return VoxelWorldFind(w,cx,cz);
}
bool VoxelLoaded(VoxelWorld *w,VoxelCoord x,VoxelCoord z){return VoxelWorldFind(w,VoxelChunkCoord(x),VoxelChunkCoord(z))!=0;}
uint8_t VoxelGet(VoxelWorld *w,VoxelCoord x,VoxelCoord y,VoxelCoord z){int i;VoxelChunk*c=locate(w,x,y,z,&i);return c?c->cells[i]:0;}
uint8_t VoxelWaterLevel(VoxelWorld *w,VoxelCoord x,VoxelCoord y,VoxelCoord z){int i;VoxelChunk*c=locate(w,x,y,z,&i);return c?c->water[i]:0;}
bool VoxelSet(VoxelWorld *w,VoxelCoord x,VoxelCoord y,VoxelCoord z,uint8_t id,uint8_t water) {
    int i;VoxelChunk*c=locate(w,x,y,z,&i);if(!c)return false;
    if(c->cells[i]==id&&c->water[i]==water)return true;
    c->cells[i]=id;c->water[i]=water;c->dirty=true;
    int lx=(int)(x-c->cx*VOXEL_SIDE),lz=(int)(z-c->cz*VOXEL_SIDE);
    if(lx==0||lx==VOXEL_SIDE-1||lz==0||lz==VOXEL_SIDE-1)dirtyNeighbors(w,c->cx,c->cz);
    return true;
}
