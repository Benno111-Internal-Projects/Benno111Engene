#import <UIKit/UIKit.h>
#import <QuartzCore/CAMediaTiming.h>
#include <SDL.h>
#include <SDL_metal.h>
#include <stdlib.h>
#include <string.h>
#include "raylib.h"
#include "rlgl.h"
#include "rl_metal.h"
#include "rl_metal_scene.h"
#include "rl_metal_scene_policy.h"

enum { CACHE_COUNT=96, MAX_VERTICES=65536, MAX_INDICES=2097152 };
static const size_t maxShadow=128u*1024u*1024u,maxTextures=256u*1024u*1024u,maxCache=48u*1024u*1024u;
typedef struct SceneBuffer {
    unsigned id;uint8_t *data;size_t bytes;uint64_t revision;bool dynamic;
    struct SceneBuffer *next;
} SceneBuffer;
typedef struct SceneTexture {
    unsigned id;int w,h;size_t bytes;RLMetalTexture native;
    struct SceneTexture *next;
} SceneTexture;
typedef struct SceneAttribute {
    unsigned buffer,type;size_t offset,stride;int size;bool normalized,enabled;
    uint64_t revision;float constant[4];
} SceneAttribute;
typedef struct SceneKey {
    SceneAttribute position,uv,color;
    unsigned indexBuffer,mode;
    uint64_t indexRevision;
    size_t indexOffset,first,count;
} SceneKey;
typedef struct SceneCachedMesh {
    SceneKey key;RLMetalMesh mesh;size_t bytes;uint64_t touched;
} SceneCachedMesh;

typedef enum SceneShaderKind { SCENE_DEFAULT,SCENE_MODEL,SCENE_TERRAIN,SCENE_UNSUPPORTED } SceneShaderKind;
typedef struct SceneShader {
    unsigned id;
    SceneShaderKind kind;
    float mvp[16],tint[4];
    int textureSlot;
    struct SceneShader *next;
} SceneShader;
enum { U_MVP=16,U_TINT,U_TEXTURE,U_GROUND,U_SEDIMENT,U_ROCK };
static RLMetalContext context;
static SDL_Window *owner;
static SceneBuffer *buffers;
static SceneTexture *textures;
static SceneShader *shaders;
static SceneCachedMesh cache[CACHE_COUNT];
static size_t shadowBytes,textureBytes,cacheBytes;
static uint64_t revision,clockTick;
static unsigned nextId,boundVertex,boundIndex,boundShader,boundFramebuffer;
static unsigned texturesBySlot[16];
static int textureSlot,blendMode;
static SceneAttribute attributes[16];
static RLMetalSceneDrawState drawState;
static bool active,failed,frame,colorEnabled,blendEnabled;
static unsigned consecutiveMisses;
static int width,height;
static float clearColor[4]={0,0,0,1};
static RLMetalSceneStats stats,current;
static double frameStart;
static const float identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};

bool rlMetalSceneActive(void){return active;}
bool rlMetalSceneFailed(void){return failed;}
RLMetalSceneStats rlMetalSceneGetStats(void){return stats;}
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
        if(context)rlMetalDestroy(context);
        context=NULL;
        while(buffers)RemoveBuffer(buffers->id);
        while(textures)RemoveTexture(textures->id);
        while(shaders){SceneShader *s=shaders;shaders=s->next;free(s);}
        for(int i=0;i<CACHE_COUNT;i++)Evict(&cache[i]);
        owner=NULL;
        active=failed=frame=false;width=height=0;consecutiveMisses=0;
        nextId=boundVertex=boundIndex=boundShader=boundFramebuffer=0;
        revision=clockTick=0;textureSlot=0;blendMode=RL_BLEND_ALPHA;
        memset(texturesBySlot,0,sizeof(texturesBySlot));
        memset(attributes,0,sizeof(attributes));
        for(int i=0;i<16;i++){attributes[i].constant[3]=1;}
        for(int i=0;i<4;i++)attributes[3].constant[i]=1;
        drawState=(RLMetalSceneDrawState){.tint={1,1,1,1},.depthWrite=true};
        colorEnabled=blendEnabled=true;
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
static bool EnsureFrame(void)
{
    if(frame)return true;
    if(!owner||failed||UIApplication.sharedApplication.applicationState!=UIApplicationStateActive)return false;
    SDL_Metal_GetDrawableSize(owner,&width,&height);
    if(width<=0||height<=0)return false;
    frameStart=CACurrentMediaTime();
    frame=rlMetalBeginFrame(context,clearColor);
    return frame;
}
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
        if(UIApplication.sharedApplication.applicationState!=UIApplicationStateActive){
            if(frame){rlMetalEndFrame(context);frame=false;}
            consecutiveMisses=0;current=(RLMetalSceneStats){0};return true;
        }
        bool ok=EnsureFrame();
        if(frame){ok=rlMetalEndFrame(context)&&ok;frame=false;}
        if(!ok){if(++consecutiveMisses>=3)FailScene();return true;}
        consecutiveMisses=0;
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
    if(boundFramebuffer){rlMetalSceneSkip();return;}
    @autoreleasepool {
        if(frame){if(!rlMetalClearFrame(context,clearColor))FailScene();}
        else EnsureFrame();
    }
}
void rlMetalSceneDepthTest(bool enabled){drawState.depthTest=enabled;}
void rlMetalSceneDepthWrite(bool enabled){drawState.depthWrite=enabled;}
void rlMetalSceneScissorEnabled(bool enabled){drawState.scissorEnabled=enabled;}
void rlMetalSceneScissor(int x,int y,int w,int h){drawState.scissor[0]=x;drawState.scissor[1]=y;drawState.scissor[2]=w;drawState.scissor[3]=h;}
void rlMetalSceneColorMask(bool r,bool g,bool b,bool a){colorEnabled=r&&g&&b&&a;}
void rlMetalSceneBlendMode(int mode){blendMode=mode;}
void rlMetalSceneBlendEnabled(bool enabled){blendEnabled=enabled;}
void rlMetalSceneFramebuffer(unsigned id){boundFramebuffer=id;}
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
static bool PixelFormat(int format,MetalScenePixelFormat *out)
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
    if(!data||!bytes||!PixelFormat(format,&f))return NULL;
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
    if(!bytes||bytes>maxTextures-textureBytes){rlMetalSceneSkip();return 0;}
    RLMetalTexture native=CreateTexture(data,w,h,format);
    if(!native){rlMetalSceneSkip();return 0;}
    SceneTexture *t=calloc(1,sizeof(*t));
    unsigned id=AllocateId();
    if(!t||!id){free(t);rlMetalDestroyTexture(native);return 0;}
    t->id=id;t->w=w;t->h=h;t->bytes=bytes;t->native=native;t->next=textures;textures=t;textureBytes+=bytes;
    return id;
}
void rlMetalSceneUpdateTexture(unsigned id,int x,int y,int w,int h,int format,const void *data)
{
    SceneTexture *t=FindTexture(id);
    if(!t||x||y||w!=t->w||h!=t->h){rlMetalSceneSkip();return;}
    RLMetalTexture native=CreateTexture(data,w,h,format);
    if(!native){rlMetalSceneSkip();return;}
    rlMetalDestroyTexture(t->native);t->native=native;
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
    if(!vs&&!fs)s->kind=SCENE_DEFAULT;
    else if(vs&&fs&&strstr(vs,"mvp")&&strstr(fs,"uniform sampler2D ground"))s->kind=SCENE_TERRAIN;
    else if(vs&&fs&&strstr(vs,"mvp")&&strstr(fs,"lightDirection")&&strstr(fs,"texture0"))s->kind=SCENE_MODEL;
    else s->kind=SCENE_UNSUPPORTED;
    memcpy(s->mvp,identity,sizeof(identity));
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
    if(!strcmp(name,"colDiffuse")&&s->kind!=SCENE_UNSUPPORTED)return U_TINT;
    if(!strcmp(name,"texture0")&&(s->kind==SCENE_DEFAULT||s->kind==SCENE_MODEL))return U_TEXTURE;
    // Terrain keeps declared material slots for callers; native base pass is untextured.
    if(s->kind==SCENE_TERRAIN){
        if(!strcmp(name,"ground"))return U_GROUND;
        if(!strcmp(name,"sediment"))return U_SEDIMENT;
        if(!strcmp(name,"rock"))return U_ROCK;
    }
    return -1;
}
int rlMetalSceneAttributeLocation(unsigned id,const char *name)
{
    if(!FindShader(id)||!name)return -1;
    const char *names[]={"vertexPosition","vertexTexCoord","vertexNormal","vertexColor","vertexTangent","vertexTexCoord2"};
    for(int i=0;i<6;i++)if(!strcmp(name,names[i]))return i;
    return -1;
}
void rlMetalSceneBindShader(unsigned id){boundShader=id;}
void rlMetalSceneUniform(int loc,const void *data,int type,int count)
{
    SceneShader *s=FindShader(boundShader);
    if(!s||!data||count<=0||loc<0)return;
    if(loc==U_TINT&&type==RL_SHADER_UNIFORM_VEC4)memcpy(s->tint,data,sizeof(s->tint));
    else if(loc==U_TEXTURE&&(type==RL_SHADER_UNIFORM_INT||type==RL_SHADER_UNIFORM_SAMPLER2D))memcpy(&s->textureSlot,data,sizeof(int));
}
void rlMetalSceneMatrix(int loc,const float *m)
{
    SceneShader *s=FindShader(boundShader);
    if(s&&m&&loc==U_MVP)memcpy(s->mvp,m,sizeof(s->mvp));
}
static bool AttributeValue(const SceneAttribute *a,size_t index,float *out,int components)
{
    for(int i=0;i<components;i++)out[i]=a->enabled?(i==3?1:0):a->constant[i];
    if(!a->enabled)return true;
    SceneBuffer *b=FindBuffer(a->buffer);
    size_t element=a->type==RL_FLOAT?4:1;
    if(!b||!MetalSceneVertexRange(b->bytes,a->offset,a->stride,index,(size_t)a->size*element))return false;
    const uint8_t *p=b->data+a->offset+index*a->stride;
    for(int i=0;i<a->size&&i<components;i++){
        if(a->type==RL_FLOAT)memcpy(out+i,p+i*4,4);
        else out[i]=a->normalized?p[i]/255.f:(float)p[i];
    }
    return true;
}
static bool StaticAttribute(const SceneAttribute *a)
{
    if(!a->enabled)return true;
    SceneBuffer *b=FindBuffer(a->buffer);return b&&!b->dynamic;
}
static RLMetalMesh BuildMesh(const SceneKey *key,bool *cached)
{
    *cached=false;
    SceneBuffer *ibo=key->indexBuffer?FindBuffer(key->indexBuffer):NULL;
    if(key->indexBuffer&&!ibo)return NULL;
    bool useCache=StaticAttribute(&key->position)&&StaticAttribute(&key->uv)&&StaticAttribute(&key->color)&&(!ibo||!ibo->dynamic);
    if(useCache)for(int i=0;i<CACHE_COUNT;i++)if(cache[i].mesh&&!memcmp(&cache[i].key,key,sizeof(*key))){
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
        if(!AttributeValue(&key->position,at,v->position,4)||
           !AttributeValue(&key->color,at,v->color,4)||
           !AttributeValue(&key->uv,at,v->uv,2)){ok=false;break;}
    }
    RLMetalMesh mesh=ok?rlMetalCreateMesh(context,vertices,n,indices,indices?key->count:0):NULL;
    size_t bytes=n*sizeof(*vertices)+(indices?key->count*2:0);
    free(vertices);free(indices);
    if(mesh&&useCache&&bytes<=maxCache){
        while(bytes>maxCache-cacheBytes){
            int oldest=-1;for(int i=0;i<CACHE_COUNT;i++)if(cache[i].mesh&&(oldest<0||cache[i].touched<cache[oldest].touched))oldest=i;
            if(oldest<0)break;Evict(&cache[oldest]);
        }
        int slot=0;
        for(int i=0;i<CACHE_COUNT;i++){if(!cache[i].mesh){slot=i;break;}if(cache[i].touched<cache[slot].touched)slot=i;}
        Evict(&cache[slot]);cache[slot]=(SceneCachedMesh){.key=*key,.mesh=mesh,.bytes=bytes,.touched=++clockTick};
        cacheBytes+=bytes;*cached=true;
    }
    return mesh;
}

static bool ResolveAttribute(unsigned index,SceneAttribute *out,bool required)
{
    *out=attributes[index];
    if(!out->enabled)return !required;
    SceneBuffer *b=FindBuffer(out->buffer);
    if(!b)return false;
    out->revision=b->revision;return true;
}
static bool CanDraw(SceneShader *s)
{
    if(!s||s->kind==SCENE_UNSUPPORTED||!colorEnabled||boundFramebuffer||!owner||failed||
       blendMode!=RL_BLEND_ALPHA||!blendEnabled){rlMetalSceneSkip();return false;}
    return true;
}
static void Submit(RLMetalMesh mesh,bool cached,size_t count,bool lines,SceneShader *s,unsigned texture,const float *mvp,const float tint[4])
{
    if(!mesh){rlMetalSceneSkip();return;}
    SceneTexture *t=FindTexture(texture);
    bool drawn=false;
    if((!texture||t)&&EnsureFrame()){
        RLMetalSceneDrawState state=drawState;
        state.lines=lines;memcpy(state.tint,tint,sizeof(state.tint));
        state.viewport[1]=height-state.viewport[1]-state.viewport[3];
        state.scissor[1]=height-state.scissor[1]-state.scissor[3];
        drawn=rlMetalDrawScene(context,mesh,t?t->native:NULL,0,count,mvp,&state);
    }
    if(!cached)rlMetalDestroyMesh(mesh);
    if(!drawn){rlMetalSceneSkip();return;}
    current.draws++;
    if(s->kind!=SCENE_DEFAULT)current.simplified++;
    if(lines)current.lines+=count/2;else current.triangles+=count/3;
}
void rlMetalSceneDraw(int first,int count,const void *indices,bool indexed)
{
    if(!count)return;
    SceneShader *s=FindShader(boundShader);
    if(!CanDraw(s)||first<0||count<0||count>MAX_INDICES||count%3){rlMetalSceneSkip();return;}
    SceneKey key={0};key.mode=RL_TRIANGLES;key.first=(size_t)first;key.count=(size_t)count;
    if(indexed){
        SceneBuffer *b=FindBuffer(boundIndex);
        if(!b||(size_t)first>SIZE_MAX/2-(uintptr_t)indices/2){rlMetalSceneSkip();return;}
        key.indexBuffer=boundIndex;key.indexOffset=(uintptr_t)indices+(size_t)first*2;key.indexRevision=b->revision;
    }
    if(!ResolveAttribute(0,&key.position,true)||!ResolveAttribute(1,&key.uv,false)||!ResolveAttribute(3,&key.color,false)){rlMetalSceneSkip();return;}
    unsigned texture=0;
    if(s->kind!=SCENE_TERRAIN){
        if(s->textureSlot<0||s->textureSlot>=16){rlMetalSceneSkip();return;}
        texture=texturesBySlot[s->textureSlot];
    }
    bool cached=false;
    @autoreleasepool {
        RLMetalMesh mesh=BuildMesh(&key,&cached);
        Submit(mesh,cached,(size_t)count,false,s,texture,s->mvp,s->tint);
    }
}
void rlMetalSceneBatch(const float *pos,const float *uv,const unsigned char *color,int first,int count,int mode,unsigned texture,unsigned shader,const float *mvp)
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
            {uv[at*2],uv[at*2+1]}};
    }
    for(size_t i=0;i<n;i+=6){uint16_t b=(uint16_t)(i/6*4);idx[i]=b;idx[i+1]=b+1;idx[i+2]=b+2;idx[i+3]=b;idx[i+4]=b+2;idx[i+5]=b+3;}
    @autoreleasepool {
        RLMetalMesh mesh=rlMetalCreateMesh(context,v,(size_t)count,idx,n);
        const float white[4]={1,1,1,1};
        Submit(mesh,false,n?n:(size_t)count,lines,s,s->kind==SCENE_TERRAIN?0:texture,mvp,white);
    }
    free(v);free(idx);
}
