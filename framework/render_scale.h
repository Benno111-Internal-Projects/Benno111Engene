#ifndef ENGINE_RENDER_SCALE_H
#define ENGINE_RENDER_SCALE_H
#include <stdint.h>

enum { RENDER_SCALE_MIN=50, RENDER_SCALE_MAX=100 };
static inline int ClampRenderScale(int percent)
{
    return percent<RENDER_SCALE_MIN?RENDER_SCALE_MIN:
           percent>RENDER_SCALE_MAX?RENDER_SCALE_MAX:percent;
}
// Round to the closest physical pixel and preserve tiny/minimized windows.
static inline int ScaledRenderDimension(int pixels,int percent)
{
    if(pixels<=0)return 0;
    int result=(int)(((int64_t)pixels*ClampRenderScale(percent)+50)/100);
    return result>0?result:1;
}
#endif
