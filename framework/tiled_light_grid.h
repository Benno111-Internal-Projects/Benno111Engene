#ifndef BENNO_TILED_LIGHT_GRID_H
#define BENNO_TILED_LIGHT_GRID_H
#include <math.h>
#include <stddef.h>
#include <string.h>
#define ENGINE_GRID_TILE 16
#define ENGINE_GRID_CAPACITY 8
// The uploaded grid starts at zero, matching the initial GPU texture. Swap
// buffers only when the tile IDs change; the caller uploads the new snapshot.
static inline int EngineCommitTileGrid(unsigned char **current, unsigned char **uploaded, size_t bytes)
{
    if(memcmp(*current,*uploaded,bytes)==0)return 0;
    unsigned char *old=*uploaded;
    *uploaded=*current;
    *current=old;
    return 1;
}
static inline void EngineBinViewLight(unsigned char *tiles,int width,int height,float px,float py,float depth,float radius,float focal,int id)
{
    if(!tiles||width<=0||height<=0||id<1||id>32||!(radius>0)||depth+radius<=0)return;
    int cols=(width+15)/16,rows=(height+15)/16;
    int x0=0,y0=0,x1=cols-1,y1=rows-1;
    float aspect=(float)width/height;
    if(depth-radius>0.01f){
        float left=1e20f,right=-1e20f,bottom=1e20f,top=-1e20f;
        for(int z=-1;z<=1;z+=2)for(int y=-1;y<=1;y+=2)for(int x=-1;x<=1;x+=2){
            float d=depth+z*radius;
            float nx=(px+x*radius)*focal/(d*aspect),ny=(py+y*radius)*focal/d;
            left=fminf(left,nx);right=fmaxf(right,nx);bottom=fminf(bottom,ny);top=fmaxf(top,ny);
        }
        if(right<-1||left>1||top<-1||bottom>1)return;
        x0=(int)(fmaxf(0,left*.5f+.5f)*width/16);
        x1=(int)(fminf(1,right*.5f+.5f)*width/16);
        y0=(int)(fmaxf(0,bottom*.5f+.5f)*height/16);
        y1=(int)(fminf(1,top*.5f+.5f)*height/16);
        if(x1>=cols)x1=cols-1;
        if(y1>=rows)y1=rows-1;
        if(x0>=cols)x0=cols-1;
        if(y0>=rows)y0=rows-1;
    }
    for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){
        unsigned char *tile=tiles+((size_t)y*cols+x)*ENGINE_GRID_CAPACITY;
        for(int j=0;j<ENGINE_GRID_CAPACITY;++j)if(!tile[j]){tile[j]=(unsigned char)id;break;}
    }
}
#endif
