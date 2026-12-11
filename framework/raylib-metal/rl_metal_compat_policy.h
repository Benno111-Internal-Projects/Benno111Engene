#ifndef BENNO_RL_METAL_COMPAT_POLICY_H
#define BENNO_RL_METAL_COMPAT_POLICY_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
// Limit the CPU staging allocation to 64 MiB. Reject invalid/overflowing sizes.
static inline size_t rlMetalCompatPixelBytes(int w,int h)
{
    if(w<=0||h<=0||w>4096||h>4096)return 0;
    return (size_t)w*(size_t)h*4u;
}
static inline void rlMetalCompatOpaque(uint8_t *pixels,size_t bytes)
{
    if(!pixels)return;
    for(size_t i=3;i<bytes;i+=4)pixels[i]=255;
}
static inline bool rlMetalCompatShouldFallback(unsigned consecutiveFailures)
{
    return consecutiveFailures>=3;
}
#endif
