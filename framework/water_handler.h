#ifndef BENNO_WATER_HANDLER_H
#define BENNO_WATER_HANDLER_H
#include "voxel_chunks.h"
enum { VOXEL_WATER_SOURCE=8 };
/* Air is zero. Water cells use waterId; strength 8 is a permanent source.
   Advance a bounded region, from a snapshot, without writing unloaded chunks. */
void VoxelWaterStep(VoxelWorld *world,uint8_t waterId,int x,int z,int radius);
bool VoxelWaterContains(VoxelWorld *world,uint8_t waterId,float x,float y,float z);
#endif
