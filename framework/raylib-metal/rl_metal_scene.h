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
bool rlMetalSceneConfigure(void);
bool rlMetalSceneAttachWindow(struct SDL_Window *window);
void rlMetalSceneStop(void);
bool rlMetalSceneActive(void);
bool rlMetalSceneFailed(void);
RLMetalSceneStats rlMetalSceneGetStats(void);
size_t rlMetalSceneAvailableTextureBytes(void);
bool rlMetalScenePresent(struct SDL_Window *window);
void rlMetalScenePumpBeforeFrame(void);
void rlMetalSceneDrawableSize(struct SDL_Window *window,int *w,int *h);
void rlMetalSceneGetViewport(int viewport[4]);
void rlMetalSceneViewport(int x,int y,int w,int h);
void rlMetalSceneClearColor(float r,float g,float b,float a);
void rlMetalSceneClear(void);
void rlMetalSceneDepthTest(bool enabled);
void rlMetalSceneDepthWrite(bool enabled);
void rlMetalSceneScissorEnabled(bool enabled);
void rlMetalSceneScissor(int x,int y,int w,int h);
void rlMetalSceneColorMask(bool r,bool g,bool b,bool a);
void rlMetalSceneCullEnabled(bool enabled);
void rlMetalSceneCullFace(int mode);
void rlMetalSceneWireMode(bool enabled);
void *rlMetalSceneReadTexture(unsigned id,int w,int h,int format);
void rlMetalSceneBlendMode(int mode);
void rlMetalSceneBlendEnabled(bool enabled);
void rlMetalSceneFramebuffer(unsigned id);
unsigned rlMetalSceneLoadFramebuffer(void);
void rlMetalSceneFramebufferAttach(unsigned id,unsigned texture,int attachment,int type,int level);
bool rlMetalSceneFramebufferComplete(unsigned id);
void rlMetalSceneDeleteFramebuffer(unsigned id);
unsigned rlMetalSceneLoadDepth(int w,int h);
void rlMetalSceneGenMipmaps(unsigned id,int *levels);
unsigned rlMetalSceneGetFramebuffer(void);
unsigned rlMetalSceneLoadBuffer(const void *data,int size,bool dynamic);
void rlMetalSceneUpdateBuffer(unsigned id,const void *data,int size,int offset);
void rlMetalSceneDeleteBuffer(unsigned id);
void rlMetalSceneBindBuffer(unsigned id,bool element);
void rlMetalSceneAttribute(unsigned index,int count,int type,bool normalized,int stride,int offset);
void rlMetalSceneAttributeEnabled(unsigned index,bool enabled);
void rlMetalSceneAttributeDefault(int index,const void *data,int count);
unsigned rlMetalSceneLoadTexture(const void *data,int w,int h,int format);
void rlMetalSceneUpdateTexture(unsigned id,int x,int y,int w,int h,int format,const void *data);
unsigned rlMetalSceneLoadCubemap(const void *data,int size,int format);
void rlMetalSceneTextureParameters(unsigned id,int param,int value);
void rlMetalSceneDeleteTexture(unsigned id);
void rlMetalSceneTextureSlot(int slot);
void rlMetalSceneBindTexture(unsigned id);
unsigned rlMetalSceneLoadShader(const char *vs,const char *fs);
void rlMetalSceneDeleteShader(unsigned id);
int rlMetalSceneUniformLocation(unsigned id,const char *name);
int rlMetalSceneAttributeLocation(unsigned id,const char *name);
void rlMetalSceneBindShader(unsigned id);
void rlMetalSceneUniform(int loc,const void *data,int type,int count);
void rlMetalSceneMatrix(int loc,const float *m);
void rlMetalSceneSampler(int loc,unsigned texture);
void rlMetalSceneDraw(int first,int count,const void *indices,bool indexed);
void rlMetalSceneBatch(const float *position,const float *uv,const float *normal,const unsigned char *color,
                       int first,int count,int mode,unsigned texture,unsigned shader,const float *mvp);
void rlMetalSceneSkip(void);
#endif
