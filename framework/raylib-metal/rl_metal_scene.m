#import <UIKit/UIKit.h>
#import <QuartzCore/CAMediaTiming.h>
#include <SDL.h>
#include <SDL_metal.h>
#include <SDL_syswm.h>
#include <stdlib.h>
#include <string.h>
#include "raylib.h"
#include "rlgl.h"
#include "rl_metal.h"
#include "rl_metal_scene.h"
#include "rl_metal_scene_policy.h"
#include "metal_frame_gate.h"

enum { CACHE_COUNT=384, MAX_VERTICES=65536, MAX_INDICES=2097152 };
static const size_t maxShadow=128u*1024u*1024u,maxTextures=256u*1024u*1024u,maxCache=48u*1024u*1024u;
typedef struct SceneBuffer {
    unsigned id;uint8_t *data;size_t bytes;uint64_t revision;bool dynamic;
    struct SceneBuffer *next;
} SceneBuffer;
typedef struct SceneTexture {
    unsigned id;int w,h;size_t bytes;RLMetalTexture native;bool cube,repeat,target,depth,point;int mipmaps,format;
    struct SceneTexture *next;
} SceneTexture;
typedef struct SceneFramebuffer {
    unsigned id,color,depth;
    struct SceneFramebuffer *next;
} SceneFramebuffer;
typedef struct SceneAttribute {
    unsigned buffer,type;size_t offset,stride;int size;bool normalized,enabled;
    uint64_t revision;float constant[4];
} SceneAttribute;
typedef struct SceneKey {
    SceneAttribute position,uv,color,normal;
    unsigned indexBuffer,mode;
    uint64_t indexRevision;
    size_t indexOffset,first,count;
} SceneKey;
typedef struct SceneCachedMesh {
    SceneKey key;RLMetalMesh mesh;size_t bytes;uint64_t touched,hash;
} SceneCachedMesh;

typedef enum SceneShaderKind { SCENE_DEFAULT=RL_METAL_UNLIT,SCENE_MODEL=RL_METAL_MODEL,SCENE_TERRAIN=RL_METAL_TERRAIN,SCENE_MAZE=RL_METAL_MAZE,SCENE_WATER=RL_METAL_WATER,SCENE_SKY=RL_METAL_SKY,SCENE_BLUR=RL_METAL_BLUR,SCENE_UNSUPPORTED } SceneShaderKind;
typedef struct SceneShader {
    unsigned id;
    SceneShaderKind kind;
    float mvp[16],tint[4];
    int textureSlot,layerSlots[3],skySlot;
    unsigned lightmap;
    RLMetalLighting lighting;
    struct SceneShader *next;
} SceneShader;
enum { U_MVP=16,U_TINT,U_TEXTURE,U_GROUND,U_SEDIMENT,U_ROCK,U_LIGHTMAP,U_SKY,
    U_NORMAL,U_MODEL,U_HEAD_MATRIX,U_FOG,U_RIGGED,U_HEAD_CLIP,U_LIGHT_DIR,U_WET,
    U_MAZE_OFFSET,U_FRINGE,U_ELEVATION,U_MAZE_SIZE,U_FLICKER,U_ARENA,
    U_FLASH_POS,U_FLASH_DIR,U_FLASH_ON,U_HEAD_MIN,U_HEAD_MAX,U_EYE,U_WATER_TIME,U_SUBMERGED,U_BLUR_STEP };
static RLMetalContext context;
static SDL_Window *owner;
static SceneBuffer *buffers;
static SceneTexture *textures;
static SceneFramebuffer *framebuffers;
static SceneShader *shaders;
static SceneCachedMesh cache[CACHE_COUNT];
static size_t shadowBytes,textureBytes,cacheBytes;
static uint64_t revision,clockTick;
static unsigned nextId,boundVertex,boundIndex,boundShader,boundFramebuffer;
static unsigned texturesBySlot[16];
static int textureSlot,blendMode;
static SceneAttribute attributes[16];
static RLMetalSceneDrawState drawState;
static bool active,failed,frame,blendEnabled,cullEnabled;
static RLMetalCullMode cullFace;
static MetalFrameGate frameGate;
static int width,height;
static float clearColor[4]={0,0,0,1};
static RLMetalSceneStats stats,current;
static double frameStart;
static const float identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};

bool rlMetalSceneActive(void){return active;}
bool rlMetalSceneFailed(void){return failed;}
RLMetalSceneStats rlMetalSceneGetStats(void){return stats;}
size_t rlMetalSceneAvailableTextureBytes(void){return maxTextures-textureBytes;}
void rlMetalSceneSkip(void){if(active)current.skipped++;}
static SceneBuffer *FindBuffer(unsigned id)
{
    for(SceneBuffer *b=buffers;b;b=b->next)if(b->id==id)return b;
    return NULL;
}
static SceneTexture *FindTexture(unsigned id)
{
    for(SceneTexture *t=textures;t;t=t->next)if(t->id==id)return t;
    return NULL;
}
static SceneFramebuffer *FindFramebuffer(unsigned id)
{
    for(SceneFramebuffer *f=framebuffers;f;f=f->next)if(f->id==id)return f;
    return NULL;
}
static bool FramebufferReady(SceneFramebuffer *f)
{
    SceneTexture *color=f?FindTexture(f->color):NULL,*depth=f?FindTexture(f->depth):NULL;
    return color&&depth&&color->target&&!color->depth&&depth->depth&&color->w==depth->w&&color->h==depth->h;
}
static void RemoveBuffer(unsigned id)
{
    for(SceneBuffer **p=&buffers;*p;p=&(*p)->next)if((*p)->id==id){
        SceneBuffer *b=*p;*p=b->next;shadowBytes-=b->bytes;free(b->data);free(b);return;
    }
}
static void RemoveTexture(unsigned id)
{
    for(SceneTexture **p=&textures;*p;p=&(*p)->next)if((*p)->id==id){
        SceneTexture *t=*p;*p=t->next;textureBytes-=t->bytes;rlMetalDestroyTexture(t->native);free(t);return;
    }
}
static void Evict(SceneCachedMesh *entry)
{
    if(entry->mesh){rlMetalDestroyMesh(entry->mesh);cacheBytes-=entry->bytes;}
    memset(entry,0,sizeof(*entry));
}

static SceneShader *FindShader(unsigned id)
{
    for(SceneShader *s=shaders;s;s=s->next)if(s->id==id)return s;
    return NULL;
}
static unsigned AllocateId(void)
{
    return nextId==UINT32_MAX?0:++nextId;
}
void rlMetalSceneStop(void)
{
    @autoreleasepool {
        if(context){rlMetalAbortFrame(context);rlMetalDestroy(context);}
        context=NULL;
        while(buffers)RemoveBuffer(buffers->id);
        while(framebuffers){SceneFramebuffer *f=framebuffers;framebuffers=f->next;free(f);}
        while(textures)RemoveTexture(textures->id);
        while(shaders){SceneShader *s=shaders;shaders=s->next;free(s);}
        for(int i=0;i<CACHE_COUNT;i++)Evict(&cache[i]);
        owner=NULL;
        active=failed=frame=false;width=height=0;frameGate=(MetalFrameGate){0};
        nextId=boundVertex=boundIndex=boundShader=boundFramebuffer=0;
        revision=clockTick=0;textureSlot=0;blendMode=RL_BLEND_ALPHA;
        memset(texturesBySlot,0,sizeof(texturesBySlot));
        memset(attributes,0,sizeof(attributes));
        for(int i=0;i<16;i++){attributes[i].constant[3]=1;}
        for(int i=0;i<4;i++)attributes[3].constant[i]=1;
        attributes[2].constant[1]=1;
        drawState=(RLMetalSceneDrawState){.tint={1,1,1,1},.depthWrite=true};
        blendEnabled=true;cullEnabled=true;cullFace=RL_METAL_CULL_BACK;
        drawState.cull=cullFace;drawState.colorMaskSet=true;drawState.colorMask=15;
        stats=(RLMetalSceneStats){0};current=(RLMetalSceneStats){0};
        clearColor[0]=clearColor[1]=clearColor[2]=0;clearColor[3]=1;
    }
}
bool rlMetalSceneConfigure(void)
{
    if(owner||![NSThread isMainThread])return false;
    rlMetalSceneStop();
    context=rlMetalCreate();
    active=context!=NULL;
    return active;
}
bool rlMetalSceneAttachWindow(SDL_Window *window)
{
    if(!active||!context||owner||!window||SDL_GL_GetCurrentContext()!=NULL)return false;
    if(!rlMetalAttachWindow(context,window))return false;
    owner=window;
    SDL_Metal_GetDrawableSize(owner,&width,&height);
    rlMetalSceneViewport(0,0,width,height);
    SDL_Log("raylib native Metal backend initialized; no OpenGL context");
    return true;
}
void rlMetalSceneDrawableSize(SDL_Window *window,int *w,int *h)
{
    if(active)SDL_Metal_GetDrawableSize(window,w,h);
    else SDL_GL_GetDrawableSize(window,w,h);
}
// A document picker (including its dismissal animation) can hide the
// CAMetalLayer while UIApplication remains active. Never request a drawable
// while UIKit owns the presentation.
static bool PresentationAvailable(void)
{
    @autoreleasepool {
        if(!owner||failed||UIApplication.sharedApplication.applicationState!=UIApplicationStateActive)return false;
        SDL_SysWMinfo info;SDL_VERSION(&info.version);
        if(!SDL_GetWindowWMInfo(owner,&info)||info.subsystem!=SDL_SYSWM_UIKIT)return false;
        UIWindow *window=info.info.uikit.window;
        UIViewController *root=window.rootViewController;
        if(!window||window.hidden||!root||!root.viewIfLoaded.window||root.presentedViewController||
           root.transitionCoordinator)return false;
        int w=0,h=0;SDL_Metal_GetDrawableSize(owner,&w,&h);
        return w>0&&h>0;
    }
}
void rlMetalScenePumpBeforeFrame(void)
{
    if(!active||!owner||frame)return;
    // UIKit callbacks normally run after SwapScreenBuffer. Give the file
    // picker and layer layout a chance to finish before nextDrawable can wait.
    SDL_PumpEvents();
}
static bool EnsureFrameWithClear(const float *clear)
{
    if(frame)return true;
    if(!PresentationAvailable())return false;
    if(boundFramebuffer){
        SceneFramebuffer *f=FindFramebuffer(boundFramebuffer);
        if(!FramebufferReady(f))return false;
        SceneTexture *color=FindTexture(f->color),*depth=FindTexture(f->depth);
        if(frameGate.attempted&&!rlMetalHasDrawable(context))return false;
        width=color->w;height=color->h;
        frame=rlMetalBeginTarget(context,color->native,depth->native,clear);
        return frame;
    }
    if(!rlMetalHasDrawable(context)&&!MetalFrameCanAttempt(&frameGate,true))return false;
    SDL_Metal_GetDrawableSize(owner,&width,&height);
    frameStart=CACurrentMediaTime();
    frame=rlMetalBeginFrame(context,clearColor);
    return frame;
}
static bool EnsureFrame(void){return EnsureFrameWithClear(NULL);}
static void FailScene(void)
{
    if(failed)return;
    failed=true;
    SDL_LogError(SDL_LOG_CATEGORY_RENDER,"Native Metal scene failed; returning to renderer selection (no GL fallback)");
    SDL_Event e;memset(&e,0,sizeof(e));e.type=SDL_QUIT;SDL_PushEvent(&e);
}
bool rlMetalScenePresent(SDL_Window *window)
{
    if(!active)return false;
    @autoreleasepool {
        if(failed||!owner||window!=owner)return true;
        bool available=PresentationAvailable();
        if(!available){
            rlMetalAbortFrame(context);frame=false;
            MetalFrameFinish(&frameGate,false,false,CACurrentMediaTime());
            current=(RLMetalSceneStats){0};return true;
        }
        if(boundFramebuffer)rlMetalSceneFramebuffer(0);
        bool ok=EnsureFrame();
        if(ok)ok=rlMetalEndFrame(context);
        else rlMetalAbortFrame(context);
        frame=false;
        bool expired=MetalFrameFinish(&frameGate,true,ok,CACurrentMediaTime());
        if(!ok){
            current=(RLMetalSceneStats){0};
            if(expired)FailScene();
            return true;
        }
        current.frames=stats.frames+1;current.submitMs=(CACurrentMediaTime()-frameStart)*1000.0;
        stats=current;current=(RLMetalSceneStats){0};
        if(stats.frames%120==0)SDL_Log("Metal scene: %llu draws, %llu triangles, %llu lines, %llu skipped, %llu simplified, %.2f ms CPU encode",
            (unsigned long long)stats.draws,(unsigned long long)stats.triangles,(unsigned long long)stats.lines,
            (unsigned long long)stats.skipped,(unsigned long long)stats.simplified,stats.submitMs);
        return true;
    }
}

void rlMetalSceneViewport(int x,int y,int w,int h)
{
    drawState.viewport[0]=x;drawState.viewport[1]=y;drawState.viewport[2]=w;drawState.viewport[3]=h;
}
void rlMetalSceneGetViewport(int viewport[4]){memcpy(viewport,drawState.viewport,sizeof(drawState.viewport));}
void rlMetalSceneClearColor(float r,float g,float b,float a){clearColor[0]=r;clearColor[1]=g;clearColor[2]=b;clearColor[3]=a;}
void rlMetalSceneClear(void)
{
    @autoreleasepool {
        if(!frame){
            bool resume=!boundFramebuffer&&rlMetalHasDrawable(context);
            if(!EnsureFrameWithClear(clearColor))return;
            if(!resume)return;
        }
        if(!rlMetalClearFrame(context,clearColor)){
            rlMetalAbortFrame(context);frame=false;
        }
    }
}
void rlMetalSceneDepthTest(bool enabled){drawState.depthTest=enabled;}
void rlMetalSceneDepthWrite(bool enabled){drawState.depthWrite=enabled;}
void rlMetalSceneScissorEnabled(bool enabled){drawState.scissorEnabled=enabled;}
void rlMetalSceneScissor(int x,int y,int w,int h){drawState.scissor[0]=x;drawState.scissor[1]=y;drawState.scissor[2]=w;drawState.scissor[3]=h;}
void rlMetalSceneColorMask(bool r,bool g,bool b,bool a)
{
    drawState.colorMaskSet=true;drawState.colorMask=(r?1u:0)|(g?2u:0)|(b?4u:0)|(a?8u:0);
}
void rlMetalSceneCullEnabled(bool enabled){cullEnabled=enabled;drawState.cull=enabled?cullFace:RL_METAL_CULL_NONE;}
void rlMetalSceneCullFace(int mode)
{
    if(mode==RL_CULL_FACE_BACK)cullFace=RL_METAL_CULL_BACK;
    else if(mode==RL_CULL_FACE_FRONT)cullFace=RL_METAL_CULL_FRONT;
    if(cullEnabled)drawState.cull=cullFace;
}
void rlMetalSceneWireMode(bool enabled){drawState.wireframe=enabled;}
void rlMetalSceneBlendMode(int mode){blendMode=mode;}
void rlMetalSceneBlendEnabled(bool enabled){blendEnabled=enabled;}
void rlMetalSceneFramebuffer(unsigned id)
{
    if(id==boundFramebuffer)return;
    if(frame){rlMetalEndPass(context);frame=false;}
    boundFramebuffer=id;
}
unsigned rlMetalSceneLoadFramebuffer(void)
{
    SceneFramebuffer *f=calloc(1,sizeof(*f));unsigned id=AllocateId();
    if(!f||!id){free(f);return 0;}
    f->id=id;f->next=framebuffers;framebuffers=f;return id;
}
void rlMetalSceneFramebufferAttach(unsigned id,unsigned texture,int attachment,int type,int level)
{
    SceneFramebuffer *f=FindFramebuffer(id);SceneTexture *t=FindTexture(texture);
    if(!f||!t||level||!t->target)return;
    if(attachment==RL_ATTACHMENT_COLOR_CHANNEL0&&type==RL_ATTACHMENT_TEXTURE2D&&!t->depth)f->color=texture;
    else if(attachment==RL_ATTACHMENT_DEPTH&&(type==RL_ATTACHMENT_TEXTURE2D||type==RL_ATTACHMENT_RENDERBUFFER)&&t->depth)f->depth=texture;
}
bool rlMetalSceneFramebufferComplete(unsigned id){return FramebufferReady(FindFramebuffer(id));}
void rlMetalSceneDeleteFramebuffer(unsigned id)
{
    if(boundFramebuffer==id)rlMetalSceneFramebuffer(0);
    for(SceneFramebuffer **p=&framebuffers;*p;p=&(*p)->next)if((*p)->id==id){
        SceneFramebuffer *f=*p;*p=f->next;RemoveTexture(f->depth);free(f);return;
    }
}
unsigned rlMetalSceneGetFramebuffer(void){return boundFramebuffer;}
unsigned rlMetalSceneLoadBuffer(const void *data,int size,bool dynamic)
{
    if(size<=0||(size_t)size>maxShadow-shadowBytes){rlMetalSceneSkip();return 0;}
    SceneBuffer *b=calloc(1,sizeof(*b));
    if(!b)return 0;
    b->data=calloc(1,(size_t)size);
    b->id=AllocateId();
    if(!b->data||!b->id){free(b->data);free(b);return 0;}
    if(data)memcpy(b->data,data,(size_t)size);
    b->bytes=(size_t)size;b->revision=++revision;b->dynamic=dynamic;
    b->next=buffers;buffers=b;shadowBytes+=b->bytes;
    return b->id;
}
void rlMetalSceneUpdateBuffer(unsigned id,const void *data,int size,int offset)
{
    if(!size)return;
    SceneBuffer *b=FindBuffer(id);
    if(!b||!data||offset<0||size<0||!MetalSceneRange(b->bytes,(size_t)offset,(size_t)size)){rlMetalSceneSkip();return;}
    memcpy(b->data+offset,data,(size_t)size);b->revision=++revision;b->dynamic=true;
}
void rlMetalSceneDeleteBuffer(unsigned id)
{
    RemoveBuffer(id);
    if(boundVertex==id)boundVertex=0;
    if(boundIndex==id)boundIndex=0;
    for(int i=0;i<16;i++)if(attributes[i].buffer==id){attributes[i].buffer=0;attributes[i].enabled=false;}
}
void rlMetalSceneBindBuffer(unsigned id,bool element){if(element)boundIndex=id;else boundVertex=id;}
void rlMetalSceneAttribute(unsigned index,int count,int type,bool normalized,int stride,int offset)
{
    if(index>=16||count<1||count>4||stride<0||offset<0)return;
    SceneAttribute *a=&attributes[index];
    unsigned element=type==RL_FLOAT?4:type==RL_UNSIGNED_BYTE?1:0;
    if(!element){a->buffer=0;a->enabled=false;rlMetalSceneSkip();return;}
    a->buffer=boundVertex;a->size=count;a->type=(unsigned)type;a->normalized=normalized;
    a->stride=stride?(size_t)stride:(size_t)count*element;a->offset=(size_t)offset;
}
void rlMetalSceneAttributeEnabled(unsigned index,bool enabled){if(index<16)attributes[index].enabled=enabled;}
void rlMetalSceneAttributeDefault(int index,const void *data,int count)
{
    if(index<0||index>=16||!data||count<1||count>4)return;
    SceneAttribute *a=&attributes[index];
    memset(a->constant,0,sizeof(a->constant));a->constant[3]=1;
    memcpy(a->constant,data,(size_t)count*sizeof(float));
}
static bool MetalSceneResolvePixelFormat(int format,MetalScenePixelFormat *out)
{
    switch(format){
        case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8:*out=SCENE_RGBA;return true;
        case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8:*out=SCENE_RGB;return true;
        case RL_PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA:*out=SCENE_LA;return true;
        case RL_PIXELFORMAT_UNCOMPRESSED_GRAYSCALE:*out=SCENE_L;return true;
        case RL_PIXELFORMAT_UNCOMPRESSED_R5G6B5:*out=SCENE_RGB565;return true;
        case RL_PIXELFORMAT_UNCOMPRESSED_R5G5B5A1:*out=SCENE_RGBA5551;return true;
        case RL_PIXELFORMAT_UNCOMPRESSED_R4G4B4A4:*out=SCENE_RGBA4444;return true;
        default:return false;
    }
}
static RLMetalTexture CreateTexture(const void *data,int w,int h,int format)
{
    size_t bytes=MetalScenePixelBytes(w,h);
    MetalScenePixelFormat f;
    if(!data||!bytes||!MetalSceneResolvePixelFormat(format,&f))return NULL;
    if(f==SCENE_RGBA)return rlMetalCreateTexture(context,(unsigned)w,(unsigned)h,data);
    uint8_t *rgba=malloc(bytes);
    if(!rgba)return NULL;
    unsigned pixel=MetalScenePixelStride(f);
    for(size_t i=0;i<(size_t)w*h;i++)MetalSceneDecodePixel(f,(const uint8_t*)data+i*pixel,rgba+i*4);
    RLMetalTexture t=rlMetalCreateTexture(context,(unsigned)w,(unsigned)h,rgba);
    free(rgba);return t;
}
unsigned rlMetalSceneLoadTexture(const void *data,int w,int h,int format)
{
    size_t bytes=MetalScenePixelBytes(w,h);
    if(!bytes||bytes>maxTextures-textureBytes){
        SDL_LogWarn(SDL_LOG_CATEGORY_RENDER,"Metal texture budget: rejected %dx%d (%zu bytes, %zu available)",w,h,bytes,maxTextures-textureBytes);
        rlMetalSceneSkip();return 0;
    }
    if(!data&&format!=RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8)return 0;
    RLMetalTexture native=data?CreateTexture(data,w,h,format):rlMetalCreateRenderTexture(context,w,h,false);
    if(!native){rlMetalSceneSkip();return 0;}
    SceneTexture *t=calloc(1,sizeof(*t));
    unsigned id=AllocateId();
    if(!t||!id){free(t);rlMetalDestroyTexture(native);return 0;}
    t->id=id;t->w=w;t->h=h;t->bytes=bytes;t->native=native;t->target=!data;t->format=format;t->mipmaps=1;t->next=textures;textures=t;textureBytes+=bytes;
    return id;
}
unsigned rlMetalSceneLoadDepth(int w,int h)
{
    size_t bytes=MetalScenePixelBytes(w,h);
    if(!bytes||bytes>maxTextures-textureBytes)return 0;
    RLMetalTexture native=rlMetalCreateRenderTexture(context,w,h,true);
    if(!native)return 0;
    SceneTexture *t=calloc(1,sizeof(*t));unsigned id=AllocateId();
    if(!t||!id){free(t);rlMetalDestroyTexture(native);return 0;}
    t->id=id;t->w=w;t->h=h;t->bytes=bytes;t->native=native;t->depth=t->target=true;
    t->next=textures;textures=t;textureBytes+=bytes;return id;
}
void rlMetalSceneGenMipmaps(unsigned id,int *levels)
{
    SceneTexture *t=FindTexture(id);
    if(levels)*levels=t&&t->mipmaps?t->mipmaps:1;
    if(!t||t->target||t->cube||t->mipmaps>1)return;
    size_t bytes=MetalSceneMipBytes(t->w,t->h);
    if(!bytes||bytes<=t->bytes||bytes-t->bytes>maxTextures-textureBytes)return;
    RLMetalTexture native=rlMetalGenerateMipmaps(context,t->native);
    if(!native)return;
    rlMetalDestroyTexture(t->native);t->native=native;
    textureBytes+=bytes-t->bytes;t->bytes=bytes;t->mipmaps=MetalSceneMipLevels(t->w,t->h);
    if(levels)*levels=t->mipmaps;
}
void rlMetalSceneUpdateTexture(unsigned id,int x,int y,int w,int h,int format,const void *data)
{
    SceneTexture *t=FindTexture(id);
    if(!t||t->cube||t->target||!data||x<0||y<0||w<=0||h<=0||x>t->w||y>t->h||w>t->w-x||h>t->h-y){rlMetalSceneSkip();return;}
    if(x||y||w!=t->w||h!=t->h){
        MetalScenePixelFormat f;
        if(!MetalSceneResolvePixelFormat(format,&f)){rlMetalSceneSkip();return;}
        size_t bytes=MetalScenePixelBytes(w,h);
        uint8_t *rgba=f==SCENE_RGBA?NULL:malloc(bytes);
        if(f!=SCENE_RGBA&&!rgba){rlMetalSceneSkip();return;}
        unsigned stride=MetalScenePixelStride(f);
        for(size_t i=0;rgba&&i<bytes/4;i++)MetalSceneDecodePixel(f,(const uint8_t*)data+i*stride,rgba+i*4);
        if(!rlMetalUpdateTextureRegion(context,t->native,x,y,w,h,rgba?rgba:data))rlMetalSceneSkip();
        free(rgba);return;
    }
    RLMetalTexture native=CreateTexture(data,w,h,format);
    if(!native){rlMetalSceneSkip();return;}
    int levels=t->mipmaps;
    rlMetalDestroyTexture(t->native);t->native=native;
    textureBytes-=t->bytes-MetalScenePixelBytes(w,h);t->bytes=MetalScenePixelBytes(w,h);t->mipmaps=1;
    if(levels>1)rlMetalSceneGenMipmaps(id,NULL);
}
void *rlMetalSceneReadTexture(unsigned id,int w,int h,int format)
{
    SceneTexture *t=FindTexture(id);MetalScenePixelFormat f;
    size_t bytes=MetalScenePixelBytes(w,h);
    if(!t||t->cube||t->depth||t->w!=w||t->h!=h||!bytes||!MetalSceneResolvePixelFormat(format,&f))return NULL;
    uint8_t *rgba=malloc(bytes);
    if(!rgba||!rlMetalReadTexture(context,t->native,rgba,bytes)){free(rgba);return NULL;}
    if(f==SCENE_RGBA)return rgba;
    unsigned stride=MetalScenePixelStride(f);
    uint8_t *out=malloc(bytes/4*stride);
    if(!out){free(rgba);return NULL;}
    for(size_t i=0;i<bytes/4;i++){
        const uint8_t *v=rgba+i*4;uint8_t *d=out+i*stride;uint16_t packed=0;
        switch(f){
            case SCENE_RGB:memcpy(d,v,3);break;
            case SCENE_L:d[0]=v[0];break;
            case SCENE_LA:d[0]=v[0];d[1]=v[3];break;
            case SCENE_RGB565:packed=(uint16_t)((v[0]*31u/255u)<<11|(v[1]*63u/255u)<<5|(v[2]*31u/255u));memcpy(d,&packed,2);break;
            case SCENE_RGBA5551:packed=(uint16_t)((v[0]*31u/255u)<<11|(v[1]*31u/255u)<<6|(v[2]*31u/255u)<<1|(v[3]>=128));memcpy(d,&packed,2);break;
            case SCENE_RGBA4444:packed=(uint16_t)((v[0]>>4)<<12|(v[1]>>4)<<8|(v[2]>>4)<<4|(v[3]>>4));memcpy(d,&packed,2);break;
            default:free(rgba);free(out);return NULL;
        }
    }
    free(rgba);return out;
}
unsigned rlMetalSceneLoadCubemap(const void *data,int size,int format)
{
    size_t face=MetalScenePixelBytes(size,size);
    MetalScenePixelFormat f;
    if(!data||!face||face>(maxTextures-textureBytes)/6||!MetalSceneResolvePixelFormat(format,&f)){rlMetalSceneSkip();return 0;}
    uint8_t *rgba=malloc(face*6);
    if(!rgba)return 0;
    unsigned stride=MetalScenePixelStride(f);
    for(size_t i=0;i<face*6/4;i++)MetalSceneDecodePixel(f,(const uint8_t*)data+i*stride,rgba+i*4);
    RLMetalTexture native=rlMetalCreateCubemap(context,(unsigned)size,rgba);free(rgba);
    if(!native)return 0;
    SceneTexture *t=calloc(1,sizeof(*t));unsigned id=AllocateId();
    if(!t||!id){free(t);rlMetalDestroyTexture(native);return 0;}
    t->id=id;t->w=t->h=size;t->bytes=face*6;t->native=native;t->cube=true;
    t->next=textures;textures=t;textureBytes+=t->bytes;return id;
}
void rlMetalSceneTextureParameters(unsigned id,int param,int value)
{
    SceneTexture *t=FindTexture(id);
    if(!t)return;
    if(param==RL_TEXTURE_WRAP_S||param==RL_TEXTURE_WRAP_T)t->repeat=value==RL_TEXTURE_WRAP_REPEAT;
    if(param==RL_TEXTURE_MAG_FILTER)t->point=value==RL_TEXTURE_FILTER_NEAREST;
}
void rlMetalSceneDeleteTexture(unsigned id)
{
    RemoveTexture(id);
    for(int i=0;i<16;i++)if(texturesBySlot[i]==id)texturesBySlot[i]=0;
}
void rlMetalSceneTextureSlot(int slot){textureSlot=slot>=0&&slot<16?slot:-1;}
void rlMetalSceneBindTexture(unsigned id){if(textureSlot>=0)texturesBySlot[textureSlot]=id;}
// Raylib shader handles describe Metal programs. Arbitrary GLSL is not
// executed; recognized model/terrain contracts use the native base pipeline.
unsigned rlMetalSceneLoadShader(const char *vs,const char *fs)
{
    SceneShader *s=calloc(1,sizeof(*s));
    if(!s)return 0;
    s->id=AllocateId();
    if(!s->id){free(s);return 0;}
    int kind=MetalSceneShaderKind(vs,fs);
    s->kind=kind<0?SCENE_UNSUPPORTED:(SceneShaderKind)kind;
    memcpy(s->mvp,identity,sizeof(identity));
    memcpy(s->lighting.normalMatrix,identity,sizeof(identity));
    memcpy(s->lighting.modelMatrix,identity,sizeof(identity));
    memcpy(s->lighting.headInverse,identity,sizeof(identity));
    s->lighting.p[0][0]=(float)s->kind;
    s->lighting.p[1][0]=.394f;s->lighting.p[1][1]=.788f;s->lighting.p[1][2]=.473f;
    s->lighting.p[3][1]=1;s->lighting.p[4][0]=s->lighting.p[4][1]=1;s->lighting.p[4][2]=1;
    s->layerSlots[0]=0;s->layerSlots[1]=1;s->layerSlots[2]=2;
    for(int i=0;i<4;i++)s->tint[i]=1;
    s->next=shaders;shaders=s;
    if(s->kind==SCENE_UNSUPPORTED)SDL_Log("raylib Metal: unsupported shader descriptor; draws will be omitted");
    return s->id;
}
void rlMetalSceneDeleteShader(unsigned id)
{
    for(SceneShader **p=&shaders;*p;p=&(*p)->next)if((*p)->id==id){
        SceneShader *s=*p;*p=s->next;free(s);break;
    }
    if(boundShader==id)boundShader=0;
}
int rlMetalSceneUniformLocation(unsigned id,const char *name)
{
    SceneShader *s=FindShader(id);
    if(!s||!name)return -1;
    if(!strcmp(name,"mvp"))return U_MVP;
    if(s->kind==SCENE_UNSUPPORTED)return -1;
    static const struct {const char *name;int loc;unsigned kinds;} uniforms[]={
        {"colDiffuse",U_TINT,0x53},{"texture0",U_TEXTURE,0x4b},{"blurStep",U_BLUR_STEP,64},
        {"ground",U_GROUND,4},{"sediment",U_SEDIMENT,4},{"rock",U_ROCK,4},{"elevation",U_ELEVATION,4},
        {"lightmap",U_LIGHTMAP,8},{"mazeSize",U_MAZE_SIZE,8},{"flicker",U_FLICKER,8},{"arenaEntry",U_ARENA,8},
        {"flashlightPosition",U_FLASH_POS,8},{"flashlightDirection",U_FLASH_DIR,8},{"flashlightEnabled",U_FLASH_ON,8},
        {"skybox",U_SKY,32},{"matNormal",U_NORMAL,2},{"matModel",U_MODEL,16},{"firstPersonHeadInverse",U_HEAD_MATRIX,2},
        {"waterFog",U_FOG,38},{"riggedAvatar",U_RIGGED,2},{"firstPersonHeadClip",U_HEAD_CLIP,2},
        {"lightDirection",U_LIGHT_DIR,2},{"wetHair",U_WET,2},{"mazeLightOffset",U_MAZE_OFFSET,2},
        {"fringeEyeFilter",U_FRINGE,2},{"firstPersonHeadMin",U_HEAD_MIN,2},{"firstPersonHeadMax",U_HEAD_MAX,2},
        {"eyePosition",U_EYE,16},{"waterTime",U_WATER_TIME,16},{"submerged",U_SUBMERGED,16}
    };
    for(size_t i=0;i<sizeof(uniforms)/sizeof(*uniforms);i++)
        if((uniforms[i].kinds&(1u<<s->kind))&&!strcmp(name,uniforms[i].name))return uniforms[i].loc;
    return -1;
}
int rlMetalSceneAttributeLocation(unsigned id,const char *name)
{
    SceneShader *s=FindShader(id);
    if(!s||!name)return -1;
    if(!strcmp(name,"vertexPosition"))return 0;
    if(s->kind==SCENE_SKY||s->kind==SCENE_WATER)return -1;
    if(!strcmp(name,"vertexTexCoord"))return 1;
    if(!strcmp(name,"vertexNormal")&&s->kind!=SCENE_DEFAULT)return 2;
    if(!strcmp(name,"vertexColor"))return 3;
    return -1;
}
void rlMetalSceneBindShader(unsigned id){boundShader=id;}
void rlMetalSceneUniform(int loc,const void *data,int type,int count)
{
    SceneShader *s=FindShader(boundShader);
    if(!s||!data||count<=0||loc<0)return;
    float (*p)[4]=s->lighting.p;
    if(type==RL_SHADER_UNIFORM_INT||type==RL_SHADER_UNIFORM_SAMPLER2D){
        int v;memcpy(&v,data,sizeof(v));
        switch(loc){
            case U_TEXTURE:s->textureSlot=v;break;
            case U_GROUND:case U_SEDIMENT:case U_ROCK:s->layerSlots[loc-U_GROUND]=v;break;
            case U_SKY:s->skySlot=v;break;
            case U_RIGGED:p[0][2]=(float)v;break;
            case U_HEAD_CLIP:p[0][3]=(float)v;break;
            case U_FRINGE:p[2][3]=(float)v;break;
        }
        return;
    }
    if(type==RL_SHADER_UNIFORM_VEC4&&loc==U_TINT){memcpy(s->tint,data,sizeof(s->tint));return;}
    if(type==RL_SHADER_UNIFORM_VEC3){
        float *dst=loc==U_LIGHT_DIR?p[1]:loc==U_MAZE_OFFSET?p[2]:loc==U_FLASH_POS?p[5]:
            loc==U_FLASH_DIR?p[6]:loc==U_HEAD_MIN?p[7]:loc==U_HEAD_MAX?p[8]:loc==U_EYE?p[9]:NULL;
        if(dst)memcpy(dst,data,3*sizeof(float));return;
    }
    if(type==RL_SHADER_UNIFORM_VEC2){float *dst=loc==U_ELEVATION||loc==U_BLUR_STEP?p[3]:loc==U_MAZE_SIZE?p[4]:NULL;if(dst)memcpy(dst,data,2*sizeof(float));return;}
    if(type==RL_SHADER_UNIFORM_FLOAT){
        float v;memcpy(&v,data,sizeof(v));
        switch(loc){case U_FOG:p[0][1]=v;break;case U_WET:p[1][3]=v;break;
            case U_FLICKER:p[4][2]=v;break;case U_ARENA:p[4][3]=v;break;
            case U_FLASH_ON:p[5][3]=v;break;case U_WATER_TIME:p[9][3]=v;break;case U_SUBMERGED:p[10][0]=v;break;}
    }
}
void rlMetalSceneSampler(int loc,unsigned texture)
{
    SceneShader *s=FindShader(boundShader);
    if(s&&loc==U_LIGHTMAP)s->lightmap=texture;
    else rlMetalSceneSkip();
}
void rlMetalSceneMatrix(int loc,const float *m)
{
    SceneShader *s=FindShader(boundShader);
    if(!s||!m)return;
    float *dst=loc==U_MVP?s->mvp:loc==U_NORMAL?s->lighting.normalMatrix:loc==U_MODEL?s->lighting.modelMatrix:loc==U_HEAD_MATRIX?s->lighting.headInverse:NULL;
    if(dst)memcpy(dst,m,16*sizeof(float));
}
static bool AttributeValue(const SceneAttribute *a,const SceneBuffer *b,size_t index,float *out,int components)
{
    for(int i=0;i<components;i++)out[i]=a->enabled?(i==3?1:0):a->constant[i];
    if(!a->enabled)return true;
    size_t element=a->type==RL_FLOAT?4:1;
    if(!b||!MetalSceneVertexRange(b->bytes,a->offset,a->stride,index,(size_t)a->size*element))return false;
    const uint8_t *p=b->data+a->offset+index*a->stride;
    for(int i=0;i<a->size&&i<components;i++){
        if(a->type==RL_FLOAT)memcpy(out+i,p+i*4,4);
        else out[i]=a->normalized?p[i]/255.f:(float)p[i];
    }
    return true;
}
static uint64_t MeshKeyHash(const SceneKey *key)
{
    const unsigned char *p=(const unsigned char*)key;
    uint64_t hash=UINT64_C(14695981039346656037);
    for(size_t i=0;i<sizeof(*key);i++)hash=(hash^p[i])*UINT64_C(1099511628211);
    return hash;
}
static bool StaticAttribute(const SceneAttribute *a,const SceneBuffer *b)
{
    return !a->enabled||(b&&!b->dynamic);
}
static RLMetalMesh BuildMesh(const SceneKey *key,bool *cached)
{
    *cached=false;
    SceneBuffer *ibo=key->indexBuffer?FindBuffer(key->indexBuffer):NULL;
    if(key->indexBuffer&&!ibo)return NULL;
    // Resolve each source once: the shadow-buffer list is stable during this draw.
    const SceneBuffer *position=key->position.enabled?FindBuffer(key->position.buffer):NULL;
    const SceneBuffer *uv=key->uv.enabled?FindBuffer(key->uv.buffer):NULL;
    const SceneBuffer *color=key->color.enabled?FindBuffer(key->color.buffer):NULL;
    const SceneBuffer *normal=key->normal.enabled?FindBuffer(key->normal.buffer):NULL;
    bool useCache=StaticAttribute(&key->position,position)&&StaticAttribute(&key->uv,uv)&&StaticAttribute(&key->color,color)&&StaticAttribute(&key->normal,normal)&&(!ibo||!ibo->dynamic);
    uint64_t hash=useCache?MeshKeyHash(key):0;
    if(useCache)for(int i=0;i<CACHE_COUNT;i++)if(cache[i].mesh&&cache[i].hash==hash&&!memcmp(&cache[i].key,key,sizeof(*key))){
        cache[i].touched=++clockTick;*cached=true;return cache[i].mesh;
    }
    size_t first=key->first,last=first+key->count-1;
    uint16_t *indices=NULL;
    if(ibo){
        if(!MetalSceneRange(ibo->bytes,key->indexOffset,key->count*2))return NULL;
        indices=malloc(key->count*2);if(!indices)return NULL;
        memcpy(indices,ibo->data+key->indexOffset,key->count*2);
        first=UINT16_MAX;last=0;
        for(size_t i=0;i<key->count;i++){if(indices[i]<first)first=indices[i];if(indices[i]>last)last=indices[i];}
        for(size_t i=0;i<key->count;i++)indices[i]=(uint16_t)(indices[i]-first);
    }
    if(last<first||last-first>=MAX_VERTICES){free(indices);return NULL;}
    size_t n=last-first+1;
    RLMetalVertex *vertices=calloc(n,sizeof(*vertices));
    if(!vertices){free(indices);return NULL;}
    bool ok=true;
    for(size_t i=0;i<n;i++){
        RLMetalVertex *v=&vertices[i];size_t at=first+i;
        if(!AttributeValue(&key->position,position,at,v->position,4)||
           !AttributeValue(&key->color,color,at,v->color,4)||
           !AttributeValue(&key->uv,uv,at,v->uv,2)||
           !AttributeValue(&key->normal,normal,at,v->normal,3)){ok=false;break;}
    }
    RLMetalMesh mesh=ok?(useCache?rlMetalCreateMesh(context,vertices,n,indices,indices?key->count:0):
        rlMetalCreateTransientMesh(context,vertices,n,indices,indices?key->count:0)):NULL;
    size_t bytes=n*sizeof(*vertices)+(indices?key->count*2:0);
    free(vertices);free(indices);
    if(mesh&&useCache&&bytes<=maxCache){
        while(bytes>maxCache-cacheBytes){
            int oldest=-1;for(int i=0;i<CACHE_COUNT;i++)if(cache[i].mesh&&(oldest<0||cache[i].touched<cache[oldest].touched))oldest=i;
            if(oldest<0)break;Evict(&cache[oldest]);
        }
        int slot=0;
        for(int i=0;i<CACHE_COUNT;i++){if(!cache[i].mesh){slot=i;break;}if(cache[i].touched<cache[slot].touched)slot=i;}
        Evict(&cache[slot]);cache[slot]=(SceneCachedMesh){.key=*key,.mesh=mesh,.bytes=bytes,.touched=++clockTick,.hash=hash};
        cacheBytes+=bytes;*cached=true;
    }
    return mesh;
}

static bool ResolveAttribute(unsigned index,SceneAttribute *out,bool required)
{
    const SceneAttribute *a=&attributes[index];
    SceneBuffer *b=a->enabled?FindBuffer(a->buffer):NULL;
    // Unused attributes from the previous mesh must not influence the key,
    // or leak an old normal/color into a new draw.
    memset(out,0,sizeof(*out));
    if(!b){
        if(required)return false;
        if(index==3)for(int i=0;i<4;i++)out->constant[i]=1;
        else if(index==2)out->constant[1]=1;
        else out->constant[3]=1;
        if(!a->enabled)memcpy(out->constant,a->constant,sizeof(out->constant));
        return true;
    }
    out->buffer=a->buffer;out->type=a->type;out->offset=a->offset;out->stride=a->stride;
    out->size=a->size;out->normalized=a->normalized;out->enabled=true;out->revision=b->revision;
    return true;
}
static int NativeBlend(void)
{
    if(!blendEnabled)return RL_METAL_BLEND_OPAQUE;
    switch(blendMode){
        case RL_BLEND_ALPHA:return RL_METAL_BLEND_ALPHA;
        case RL_BLEND_ADDITIVE:return RL_METAL_BLEND_ADDITIVE;
        case RL_BLEND_MULTIPLIED:return RL_METAL_BLEND_MULTIPLIED;
        case RL_BLEND_ADD_COLORS:return RL_METAL_BLEND_ADD_COLORS;
        case RL_BLEND_SUBTRACT_COLORS:return RL_METAL_BLEND_SUBTRACT_COLORS;
        case RL_BLEND_ALPHA_PREMULTIPLY:return RL_METAL_BLEND_PREMULTIPLY;
        case RL_BLEND_CUSTOM_SEPARATE:return RL_METAL_BLEND_EXPOSURE;
        default:return -1;
    }
}
static bool CanDraw(SceneShader *s)
{
    if(!s||s->kind==SCENE_UNSUPPORTED||!owner||failed||NativeBlend()<0){rlMetalSceneSkip();return false;}
    // Do not allocate meshes repeatedly for a frame that cannot be presented.
    return EnsureFrame();
}
static void Submit(RLMetalMesh mesh,bool cached,size_t count,bool lines,SceneShader *s,unsigned texture,const float *mvp,const float tint[4])
{
    if(!mesh){rlMetalSceneSkip();return;}
    SceneTexture *t=FindTexture(texture),*second=NULL,*third=NULL,*cube=NULL;
    if(s->kind==SCENE_TERRAIN){
        int a=s->layerSlots[0],b=s->layerSlots[1],c=s->layerSlots[2];
        t=a>=0&&a<16?FindTexture(texturesBySlot[a]):NULL;
        second=b>=0&&b<16?FindTexture(texturesBySlot[b]):NULL;
        third=c>=0&&c<16?FindTexture(texturesBySlot[c]):NULL;
    }else if(s->kind==SCENE_MAZE)second=FindTexture(s->lightmap);
    else if(s->kind==SCENE_SKY)cube=s->skySlot>=0&&s->skySlot<16?FindTexture(texturesBySlot[s->skySlot]):NULL;
    bool drawn=false;
    if((!texture||t)&&EnsureFrame()){
        RLMetalSceneDrawState state=drawState;
        state.lines=lines;memcpy(state.tint,tint,sizeof(state.tint));
        state.lighting=s->lighting;
        state.blend=(RLMetalBlendMode)NativeBlend();
        state.lighting.p[10][1]=t&&t->repeat?1:0;
        state.lighting.p[10][2]=t&&t->target?1:0;
        state.lighting.p[10][3]=t&&t->point?1:0;
        state.secondary=second&&!second->cube?second->native:NULL;
        state.tertiary=third&&!third->cube?third->native:NULL;
        state.cubemap=cube&&cube->cube?cube->native:NULL;
        state.viewport[1]=height-state.viewport[1]-state.viewport[3];
        state.scissor[1]=height-state.scissor[1]-state.scissor[3];
        drawn=rlMetalDrawScene(context,mesh,t&&!t->cube&&!t->depth?t->native:NULL,0,count,mvp,&state);
    }
    if(!cached)rlMetalDestroyMesh(mesh);
    if(!drawn){rlMetalSceneSkip();return;}
    current.draws++;
    if(s->kind==SCENE_WATER)current.simplified++;
    if(lines)current.lines+=count/2;else current.triangles+=count/3;
}
void rlMetalSceneDraw(int first,int count,const void *indices,bool indexed)
{
    if(!count)return;
    SceneShader *s=FindShader(boundShader);
    if(first<0||count<0||count>MAX_INDICES||count%3){rlMetalSceneSkip();return;}
    if(!indexed&&count>MAX_VERTICES){
        if(first>INT32_MAX-count){rlMetalSceneSkip();return;}
        while(count){int n=MetalSceneTriangleChunk(count);rlMetalSceneDraw(first,n,NULL,false);first+=n;count-=n;}
        return;
    }
    if(!CanDraw(s))return;
    SceneKey key={0};key.mode=RL_TRIANGLES;key.first=(size_t)first;key.count=(size_t)count;
    if(indexed){
        SceneBuffer *b=FindBuffer(boundIndex);
        if(!b||(size_t)first>(SIZE_MAX-(uintptr_t)indices)/2){rlMetalSceneSkip();return;}
        key.indexBuffer=boundIndex;key.indexOffset=(uintptr_t)indices+(size_t)first*2;key.indexRevision=b->revision;key.first=0;
    }
    if(!ResolveAttribute(0,&key.position,true)){rlMetalSceneSkip();return;}
    key.color.constant[0]=key.color.constant[1]=key.color.constant[2]=key.color.constant[3]=1;
    key.normal.constant[1]=1;
    if(s->kind!=SCENE_SKY&&s->kind!=SCENE_WATER){
        if(!ResolveAttribute(1,&key.uv,false)||!ResolveAttribute(3,&key.color,false)){rlMetalSceneSkip();return;}
        if(s->kind!=SCENE_DEFAULT&&s->kind!=SCENE_BLUR&&!ResolveAttribute(2,&key.normal,false)){rlMetalSceneSkip();return;}
    }
    unsigned texture=0;
    if(s->kind!=SCENE_TERRAIN&&s->kind!=SCENE_SKY&&s->kind!=SCENE_WATER){
        if(s->textureSlot<0||s->textureSlot>=16){rlMetalSceneSkip();return;}
        texture=texturesBySlot[s->textureSlot];
    }
    bool cached=false;
    @autoreleasepool {
        RLMetalMesh mesh=BuildMesh(&key,&cached);
        Submit(mesh,cached,(size_t)count,false,s,texture,s->mvp,s->tint);
    }
}
void rlMetalSceneBatch(const float *pos,const float *uv,const float *normal,const unsigned char *color,int first,int count,int mode,unsigned texture,unsigned shader,const float *mvp)
{
    if(!count)return;
    SceneShader *s=FindShader(shader);
    bool lines=mode==RL_LINES,quads=mode==RL_QUADS;
    int group=lines?2:quads?4:3;
    if(!CanDraw(s)||!pos||!uv||!color||first<0||count<0||count>MAX_VERTICES||
       count%group||(mode!=RL_TRIANGLES&&!lines&&!quads)){rlMetalSceneSkip();return;}
    RLMetalVertex *v=malloc((size_t)count*sizeof(*v));
    size_t n=quads?(size_t)count/4*6:0;
    uint16_t *idx=n?malloc(n*sizeof(*idx)):NULL;
    if(!v||(n&&!idx)){free(v);free(idx);rlMetalSceneSkip();return;}
    for(int i=0;i<count;i++){
        size_t at=(size_t)first+i;
        v[i]=(RLMetalVertex){{pos[at*3],pos[at*3+1],pos[at*3+2],1},
            {color[at*4]/255.f,color[at*4+1]/255.f,color[at*4+2]/255.f,color[at*4+3]/255.f},
            {uv[at*2],uv[at*2+1]}, {normal?normal[at*3]:0,normal?normal[at*3+1]:1,normal?normal[at*3+2]:0,0}};
    }
    for(size_t i=0;i<n;i+=6){uint16_t b=(uint16_t)(i/6*4);idx[i]=b;idx[i+1]=b+1;idx[i+2]=b+2;idx[i+3]=b;idx[i+4]=b+2;idx[i+5]=b+3;}
    @autoreleasepool {
        RLMetalMesh mesh=rlMetalCreateTransientMesh(context,v,(size_t)count,idx,n);
        const float white[4]={1,1,1,1};
        Submit(mesh,false,n?n:(size_t)count,lines,s,s->kind==SCENE_TERRAIN?0:texture,mvp,white);
    }
    free(v);free(idx);
}
