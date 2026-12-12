#ifndef BENNO_RL_METAL_SCENE_POLICY_H
#define BENNO_RL_METAL_SCENE_POLICY_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
static inline bool MetalSceneRange(size_t capacity,size_t offset,size_t size)
{
    return offset<=capacity&&size<=capacity-offset;
}
static inline size_t MetalScenePixelBytes(int w,int h)
{
    return w>0&&h>0&&w<=4096&&h<=4096?(size_t)w*h*4:0;
}
static inline int MetalSceneMipLevels(int w,int h)
{
    if(!MetalScenePixelBytes(w,h))return 0;
    int levels=1;
    while(w>1||h>1){w=w>1?w/2:1;h=h>1?h/2:1;levels++;}
    return levels;
}
static inline size_t MetalSceneMipBytes(int w,int h)
{
    if(!MetalScenePixelBytes(w,h))return 0;
    size_t bytes=0;
    for(;;){
        bytes+=(size_t)w*h*4;
        if(w==1&&h==1)return bytes;
        w=w>1?w/2:1;h=h>1?h/2:1;
    }
}
static inline bool MetalSceneVertexRange(size_t capacity,size_t offset,size_t stride,size_t index,size_t width)
{
    if(!stride||offset>capacity||index>(capacity-offset)/stride)return false;
    return MetalSceneRange(capacity,offset+index*stride,width);
}
typedef enum MetalScenePixelFormat { SCENE_RGBA,SCENE_RGB,SCENE_LA,SCENE_L,SCENE_A,SCENE_RGB565,SCENE_RGBA5551,SCENE_RGBA4444 } MetalScenePixelFormat;
static inline unsigned MetalScenePixelStride(MetalScenePixelFormat f)
{
    switch(f){case SCENE_RGBA:return 4;case SCENE_RGB:return 3;case SCENE_LA:case SCENE_RGB565:case SCENE_RGBA5551:case SCENE_RGBA4444:return 2;case SCENE_L:case SCENE_A:return 1;default:return 0;}
}
static inline void MetalSceneDecodePixel(MetalScenePixelFormat f,const uint8_t *in,uint8_t out[4])
{
    out[0]=out[1]=out[2]=out[3]=255;
    uint16_t p=0;
    switch(f){
        case SCENE_RGBA:memcpy(out,in,4);break;
        case SCENE_RGB:memcpy(out,in,3);break;
        case SCENE_LA:out[3]=in[1];/* fall through */
        case SCENE_L:out[0]=out[1]=out[2]=in[0];break;
        case SCENE_A:out[0]=out[1]=out[2]=0;out[3]=in[0];break;
        case SCENE_RGB565:memcpy(&p,in,2);out[0]=(p>>11)*255/31;out[1]=((p>>5)&63)*255/63;out[2]=(p&31)*255/31;break;
        case SCENE_RGBA5551:memcpy(&p,in,2);out[0]=(p>>11)*255/31;out[1]=((p>>6)&31)*255/31;out[2]=((p>>1)&31)*255/31;out[3]=(p&1)*255;break;
        case SCENE_RGBA4444:memcpy(&p,in,2);out[0]=(p>>12)*17;out[1]=((p>>8)&15)*17;out[2]=((p>>4)&15)*17;out[3]=(p&15)*17;break;
        default:break;
    }
}
#endif
