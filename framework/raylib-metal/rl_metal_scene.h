#ifndef BENNO_RL_METAL_SCENE_H
#define BENNO_RL_METAL_SCENE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
struct SDL_Window;
typedef struct RLMetalSceneStats {
    uint64_t frames, draws, triangles, lines, skipped, simplified;
    double submitMs;
} RLMetalSceneStats;
// Configure before InitWindow to capture the original resource uploads.
bool rlMetalSceneConfigure(void);
bool rlMetalSceneAttach(void);
void rlMetalSceneStop(void);
bool rlMetalSceneActive(void);
bool rlMetalSceneFailed(void);
RLMetalSceneStats rlMetalSceneGetStats(void);
// True means Metal owns presentation: never swap the GL drawable.
bool rlMetalScenePresent(struct SDL_Window *window);
void rlMetalSceneBufferData(unsigned target,ptrdiff_t size,const void *data,unsigned usage);
void rlMetalSceneBufferSubData(unsigned target,ptrdiff_t offset,ptrdiff_t size,const void *data);
void rlMetalSceneDeleteBuffers(int count,const unsigned *ids);
void rlMetalSceneTexImage2D(unsigned target,int level,int internal,int w,int h,int border,unsigned format,unsigned type,const void *data);
void rlMetalSceneTexSubImage2D(unsigned target,int level,int x,int y,int w,int h,unsigned format,unsigned type,const void *data);
void rlMetalSceneDeleteTextures(int count,const unsigned *ids);
void rlMetalSceneDrawArrays(unsigned mode,int first,int count);
void rlMetalSceneDrawElements(unsigned mode,int count,unsigned type,const void *indices);
void rlMetalSceneClearColor(float r,float g,float b,float a);
void rlMetalSceneClear(unsigned mask);
void rlMetalSceneReadPixels(int x,int y,int w,int h,unsigned format,unsigned type,void *pixels);
void rlMetalSceneSkip(void);
#endif
