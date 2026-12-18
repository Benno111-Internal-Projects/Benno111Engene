#ifdef NDEBUG
#undef NDEBUG
#endif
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
 VoxelCoord hi=VOXEL_COORD_MAX,lo=VOXEL_COORD_MIN;
 assert(VoxelChunkCoord(INT64_MIN)==INT64_MIN/16);
 VoxelWorldStream(w,hi,lo,VOXEL_RADIUS_MAX);
 assert(VoxelLoaded(w,hi,lo)&&VoxelGet(w,hi,0,lo)==1);
 assert(VoxelSet(w,hi,1,lo,5,8));VoxelWaterStep(w,5,hi,lo,3);
 assert(VoxelWaterContains(w,5,hi,1,lo)&&VoxelWaterContains(w,5,hi+1,1,lo));
 VoxelWorldStream(w,lo,hi,VOXEL_RADIUS_MAX);
 assert(!VoxelLoaded(w,hi,lo)&&VoxelLoaded(w,lo,hi));
 VoxelWorldStream(w,INT64_MIN,INT64_MAX,VOXEL_RADIUS_MAX);
 assert(VoxelLoaded(w,lo,hi)); /* Unsafe endpoints are rejected. */
 assert(VoxelGet(w,INT64_MIN,0,INT64_MAX)==0);
 VoxelWorldDestroy(w);free(w);return 0;
}
