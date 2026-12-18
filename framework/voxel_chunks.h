#ifndef BENNO_VOXEL_CHUNKS_H
#define BENNO_VOXEL_CHUNKS_H
#include <stdbool.h>
#include <stdint.h>
enum { VOXEL_SIDE=16, VOXEL_HEIGHT=64, VOXEL_VOLUME=VOXEL_SIDE*VOXEL_SIDE*VOXEL_HEIGHT,
       VOXEL_RADIUS_MAX=3, VOXEL_CHUNK_MAX=49 };
typedef struct {
    int cx, cz;
    bool active, dirty;
    uint8_t cells[VOXEL_VOLUME], water[VOXEL_VOLUME];
} VoxelChunk;
typedef void (*VoxelGenerate)(VoxelChunk *, void *);
typedef void (*VoxelRelease)(int slot, void *);
typedef struct {
    VoxelChunk chunks[VOXEL_CHUNK_MAX];
    VoxelGenerate generate;
    VoxelRelease release;
    void *context;
} VoxelWorld;
int VoxelChunkCoord(int x);
int VoxelIndex(int x,int y,int z);
void VoxelWorldInit(VoxelWorld *, VoxelGenerate, VoxelRelease, void *);
void VoxelWorldStream(VoxelWorld *, int x, int z, int radius);
void VoxelWorldDestroy(VoxelWorld *);
VoxelChunk *VoxelWorldFind(VoxelWorld *, int cx,int cz);
uint8_t VoxelGet(VoxelWorld *, int x,int y,int z);
uint8_t VoxelWaterLevel(VoxelWorld *, int x,int y,int z);
bool VoxelSet(VoxelWorld *, int x,int y,int z,uint8_t id,uint8_t water);
bool VoxelLoaded(VoxelWorld *,int x,int z);
#endif
