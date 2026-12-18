#include "voxel_chunks.h"
#include "water_handler.h"
#include <assert.h>
#include <stdlib.h>
static void gen(VoxelChunk*c,void *ctx){(void)ctx;for(int z=0;z<16;z++)for(int x=0;x<16;x++)c->cells[VoxelIndex(x,0,z)]=1;}
int main(void){
 VoxelWorld*w=malloc(sizeof *w);assert(w);
 assert(VoxelChunkCoord(-1)==-1 && VoxelChunkCoord(-16)==-1 && VoxelChunkCoord(-17)==-2);
 VoxelWorldInit(w,gen,0,0);VoxelWorldStream(w,-1,-1,1);
 assert(VoxelLoaded(w,-17,-17));assert(VoxelGet(w,-1,0,-1)==1);
 assert(VoxelSet(w,-1,1,-1,5,8));VoxelWaterStep(w,5,-1,-1,3);
 assert(VoxelGet(w,0,1,-1)==5&&VoxelWaterLevel(w,0,1,-1)==7);
 assert(VoxelSet(w,-1,1,-1,0,0));for(int i=0;i<10;i++)VoxelWaterStep(w,5,-1,-1,3);
 assert(VoxelGet(w,0,1,-1)==0);
 VoxelWorldStream(w,1600,1600,1);assert(!VoxelLoaded(w,-1,-1));
 VoxelWorldDestroy(w);free(w);return 0;
}
