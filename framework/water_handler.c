#include "water_handler.h"
#include <stdlib.h>
void VoxelWaterStep(VoxelWorld *w,uint8_t id,VoxelCoord x,VoxelCoord z,int r) {
    if(!id||r<0||r>32||!VoxelCoordinateValid(x)||!VoxelCoordinateValid(z))return;
    const int side=r*2+1;
    uint8_t *next=calloc((size_t)side*side*VOXEL_HEIGHT,1);if(!next)return;
    const int dx[]={1,-1,0,0},dz[]={0,0,1,-1};
    for(int a=0;a<side;a++)for(int b=0;b<side;b++){
        VoxelCoord wx=x-r+a,wz=z-r+b;
        if(!VoxelLoaded(w,wx,wz))continue;
        for(int y=1;y<VOXEL_HEIGHT;y++){
            uint8_t block=VoxelGet(w,wx,y,wz),v=VoxelWaterLevel(w,wx,y,wz);
            if(block!=0&&block!=id)continue;
            int n=0;
            if(block==id && v==VOXEL_WATER_SOURCE)n=VOXEL_WATER_SOURCE;
            else if(VoxelWaterLevel(w,wx,y+1,wz)>0)n=VOXEL_WATER_SOURCE-1;
            else for(int k=0;k<4;k++){
                VoxelCoord nx=wx+dx[k],nz=wz+dz[k];
                uint8_t below=VoxelGet(w,nx,y-1,nz);
                if(!below)continue; /* prefer falling */
                int l=VoxelWaterLevel(w,nx,y,nz)-1;if(l>n)n=l;
            }
            next[(a*side+b)*VOXEL_HEIGHT+y]=(uint8_t)n;
        }
    }
    for(int a=0;a<side;a++)for(int b=0;b<side;b++)for(int y=1;y<VOXEL_HEIGHT;y++){
        VoxelCoord wx=x-r+a,wz=z-r+b;uint8_t n=next[(a*side+b)*VOXEL_HEIGHT+y];
        uint8_t block=VoxelGet(w,wx,y,wz);
        if(n&&(block==0||block==id))VoxelSet(w,wx,y,wz,id,n);
        else if(!n&&block==id)VoxelSet(w,wx,y,wz,0,0);
    }
    free(next);
}
bool VoxelWaterContains(VoxelWorld *w,uint8_t id,VoxelCoord x,VoxelCoord y,VoxelCoord z) {
    return id&&VoxelGet(w,x,y,z)==id;
}
