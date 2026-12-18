#ifndef BENNO_VOXEL_CHUNKS_H
#define BENNO_VOXEL_CHUNKS_H
#include <stdbool.h>
#include <stdint.h>
enum { VOXEL_SIDE=16, VOXEL_HEIGHT=64, VOXEL_VOLUME=VOXEL_SIDE*VOXEL_SIDE*VOXEL_HEIGHT,
       VOXEL_RADIUS_MAX=3, VOXEL_CHUNK_MAX=49 };
typedef int64_t VoxelCoord;
/* Allow interpolation and neighbors without signed overflow at the edges. */
#define VOXEL_COORD_MIN (INT64_MIN + INT64_C(128))
#define VOXEL_COORD_MAX (INT64_MAX - INT64_C(128))
static inline bool VoxelCoordinateValid(VoxelCoord value){
    return value>=VOXEL_COORD_MIN && value<=VOXEL_COORD_MAX;
}
typedef struct {
    VoxelCoord cx, cz;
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
VoxelCoord VoxelChunkCoord(VoxelCoord x);
int VoxelIndex(int x,int y,int z);
void VoxelWorldInit(VoxelWorld *, VoxelGenerate, VoxelRelease, void *);
void VoxelWorldStream(VoxelWorld *, VoxelCoord x, VoxelCoord z, int radius);
void VoxelWorldDestroy(VoxelWorld *);
VoxelChunk *VoxelWorldFind(VoxelWorld *, VoxelCoord cx,VoxelCoord cz);
uint8_t VoxelGet(VoxelWorld *, VoxelCoord x,VoxelCoord y,VoxelCoord z);
uint8_t VoxelWaterLevel(VoxelWorld *, VoxelCoord x,VoxelCoord y,VoxelCoord z);
bool VoxelSet(VoxelWorld *, VoxelCoord x,VoxelCoord y,VoxelCoord z,uint8_t id,uint8_t water);
bool VoxelLoaded(VoxelWorld *,VoxelCoord x,VoxelCoord z);
#endif
