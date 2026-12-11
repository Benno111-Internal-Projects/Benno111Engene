#import <UIKit/UIKit.h>
#import <QuartzCore/CAMetalLayer.h>
#import <QuartzCore/CATransaction.h>
#import <QuartzCore/CAMediaTiming.h>
#include <OpenGLES/ES2/gl.h>
#include <SDL.h>
#include <SDL_syswm.h>
#include <stdlib.h>
#include <string.h>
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
static RLMetalContext context;
static CAMetalLayer *layer;
static SDL_Window *owner;
static SceneBuffer *buffers;
static SceneTexture *textures;
static SceneCachedMesh cache[CACHE_COUNT];
static size_t shadowBytes,textureBytes,cacheBytes;
static uint64_t revision,clockTick;
static bool active,failed,frame;
static unsigned consecutiveMisses;
static int width,height;
static GLuint screenFbo;
static float clearColor[4]={0,0,0,1};
static RLMetalSceneStats stats,current;
static double frameStart;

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
void rlMetalSceneStop(void)
{
    @autoreleasepool {
        if(context)rlMetalDestroy(context);
        context=NULL;
        while(buffers)RemoveBuffer(buffers->id);
        while(textures)RemoveTexture(textures->id);
        for(int i=0;i<CACHE_COUNT;i++)Evict(&cache[i]);
        [layer removeFromSuperlayer];layer=nil;owner=NULL;
        active=failed=frame=false;width=height=0;screenFbo=0;consecutiveMisses=0;
        stats=(RLMetalSceneStats){0};current=(RLMetalSceneStats){0};
        clearColor[0]=clearColor[1]=clearColor[2]=0;clearColor[3]=1;
    }
}
bool rlMetalSceneConfigure(void)
{
    rlMetalSceneStop();
    if(![NSThread isMainThread])return false;
    context=rlMetalCreate();
    active=context!=NULL;
    return active;
}
bool rlMetalSceneAttach(void)
{
    @autoreleasepool {
        if(!active||!context||layer||!SDL_GL_GetCurrentContext())return false;
        SDL_Window *window=SDL_GL_GetCurrentWindow();
        SDL_SysWMinfo info;SDL_VERSION(&info.version);
        if(!window||!SDL_GetWindowWMInfo(window,&info)||info.subsystem!=SDL_SYSWM_UIKIT||
           !info.info.uikit.window||!info.info.uikit.framebuffer)return false;
        UIView *view=info.info.uikit.window.rootViewController.view;
        if(!view||!view.layer)return false;
        layer=[CAMetalLayer layer];
        if(!layer||!rlMetalAttachLayer(context,(__bridge void*)layer))return false;
        layer.opaque=YES;layer.hidden=NO;layer.zPosition=1000;
        layer.contentsScale=view.contentScaleFactor;layer.frame=view.bounds;
        [view.layer addSublayer:layer];
        owner=window;screenFbo=info.info.uikit.framebuffer;
        SDL_Log("Native Metal scene active: raylib submissions redirected; GL draw and swap disabled");
        return true;
    }
}
static bool OnScreen(void)
{
    GLint fbo=0;glGetIntegerv(GL_FRAMEBUFFER_BINDING,&fbo);
    if(owner){
        SDL_SysWMinfo info;SDL_VERSION(&info.version);
        if(SDL_GetWindowWMInfo(owner,&info)&&info.subsystem==SDL_SYSWM_UIKIT)
            screenFbo=info.info.uikit.framebuffer;
    }
    return fbo==0||(GLuint)fbo==screenFbo;
}
static bool EnsureFrame(void)
{
    if(frame)return true;
    if(!owner||failed||UIApplication.sharedApplication.applicationState!=UIApplicationStateActive)return false;
    SDL_SysWMinfo info;SDL_VERSION(&info.version);
    if(!SDL_GetWindowWMInfo(owner,&info)||info.subsystem!=SDL_SYSWM_UIKIT||!info.info.uikit.framebuffer)return false;
    screenFbo=info.info.uikit.framebuffer;
    UIView *view=info.info.uikit.window.rootViewController.view;
    int w=0,h=0;SDL_GL_GetDrawableSize(owner,&w,&h);
    if(!view||w<=0||h<=0)return false;
    width=w;height=h;
    [CATransaction begin];[CATransaction setDisableActions:YES];
    if(layer.superlayer!=view.layer){[layer removeFromSuperlayer];[view.layer addSublayer:layer];}
    layer.frame=view.bounds;layer.contentsScale=view.contentScaleFactor;layer.drawableSize=CGSizeMake(w,h);
    [CATransaction commit];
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
void rlMetalSceneClearColor(float r,float g,float b,float a)
{
    if(!active){glClearColor(r,g,b,a);return;}
    clearColor[0]=r;clearColor[1]=g;clearColor[2]=b;clearColor[3]=a;
}
void rlMetalSceneClear(unsigned mask)
{
    if(!active){glClear(mask);return;}
    if(!owner)return;
    if(!OnScreen()){rlMetalSceneSkip();return;}
    if(mask!=(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT)){rlMetalSceneSkip();return;}
    @autoreleasepool {
        if(frame){if(!rlMetalClearFrame(context,clearColor))FailScene();}
        else EnsureFrame();
    }
}
void rlMetalSceneReadPixels(int x,int y,int w,int h,unsigned format,unsigned type,void *out)
{
    if(!active){glReadPixels(x,y,w,h,format,type,out);return;}
    size_t bytes=MetalScenePixelBytes(w,h);
    if(bytes&&out&&format==GL_RGBA&&type==GL_UNSIGNED_BYTE)memset(out,0,bytes);
    rlMetalSceneSkip();
}
static unsigned BoundBuffer(unsigned target)
{
    GLint id=0;
    if(target==GL_ARRAY_BUFFER)glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&id);
    else if(target==GL_ELEMENT_ARRAY_BUFFER)glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING,&id);
    return (unsigned)id;
}
void rlMetalSceneBufferData(unsigned target,ptrdiff_t size,const void *data,unsigned usage)
{
    glBufferData(target,size,data,usage);
    if(!active)return;
    unsigned id=BoundBuffer(target);
    if(!id)return;
    RemoveBuffer(id);
    if(size<=0||(size_t)size>maxShadow-shadowBytes){rlMetalSceneSkip();return;}
    SceneBuffer *b=calloc(1,sizeof(*b));
    if(!b){rlMetalSceneSkip();return;}
    b->data=calloc(1,(size_t)size);
    if(!b->data){free(b);rlMetalSceneSkip();return;}
    if(data)memcpy(b->data,data,(size_t)size);
    b->id=id;b->bytes=(size_t)size;b->revision=++revision;b->dynamic=usage!=GL_STATIC_DRAW;
    b->next=buffers;buffers=b;shadowBytes+=b->bytes;
}
void rlMetalSceneBufferSubData(unsigned target,ptrdiff_t offset,ptrdiff_t size,const void *data)
{
    glBufferSubData(target,offset,size,data);
    if(!active||!size)return;
    SceneBuffer *b=FindBuffer(BoundBuffer(target));
    if(!b||!data||offset<0||size<0||!MetalSceneRange(b->bytes,(size_t)offset,(size_t)size)){rlMetalSceneSkip();return;}
    memcpy(b->data+offset,data,(size_t)size);b->revision=++revision;b->dynamic=true;
}
void rlMetalSceneDeleteBuffers(int count,const unsigned *ids)
{
    if(active&&ids)for(int i=0;i<count;i++)RemoveBuffer(ids[i]);
    glDeleteBuffers(count,ids);
}
static unsigned BoundTexture(void)
{
    GLint id=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&id);return (unsigned)id;
}
static bool PixelFormat(unsigned format,unsigned type,MetalScenePixelFormat *out)
{
    if(type==GL_UNSIGNED_BYTE){
        switch(format){
            case GL_RGBA:*out=SCENE_RGBA;return true;
            case GL_RGB:*out=SCENE_RGB;return true;
            case GL_LUMINANCE_ALPHA:*out=SCENE_LA;return true;
            case GL_LUMINANCE:*out=SCENE_L;return true;
            case GL_ALPHA:*out=SCENE_A;return true;
            default:return false;
        }
    }
    if(type==GL_UNSIGNED_SHORT_5_6_5&&format==GL_RGB){*out=SCENE_RGB565;return true;}
    if(type==GL_UNSIGNED_SHORT_5_5_5_1&&format==GL_RGBA){*out=SCENE_RGBA5551;return true;}
    if(type==GL_UNSIGNED_SHORT_4_4_4_4&&format==GL_RGBA){*out=SCENE_RGBA4444;return true;}
    return false;
}
static void CaptureTexture(unsigned id,int w,int h,unsigned format,unsigned type,const void *data)
{
    RemoveTexture(id);
    size_t bytes=MetalScenePixelBytes(w,h);
    MetalScenePixelFormat f;
    if(!id||!data||!bytes||bytes>maxTextures-textureBytes||!PixelFormat(format,type,&f)){rlMetalSceneSkip();return;}
    uint8_t *rgba=malloc(bytes);
    if(!rgba){rlMetalSceneSkip();return;}
    unsigned pixel=MetalScenePixelStride(f);
    GLint alignment=1;glGetIntegerv(GL_UNPACK_ALIGNMENT,&alignment);
    if(alignment!=1&&alignment!=2&&alignment!=4&&alignment!=8)alignment=1;
    size_t stride=((size_t)w*pixel+(size_t)alignment-1)&~((size_t)alignment-1);
    const uint8_t *src=data;
    for(int y=0;y<h;y++)for(int x=0;x<w;x++)
        MetalSceneDecodePixel(f,src+(size_t)y*stride+(size_t)x*pixel,rgba+((size_t)y*w+x)*4);
    RLMetalTexture native=rlMetalCreateTexture(context,(unsigned)w,(unsigned)h,rgba);
    free(rgba);
    if(!native){rlMetalSceneSkip();return;}
    SceneTexture *t=calloc(1,sizeof(*t));
    if(!t){rlMetalDestroyTexture(native);rlMetalSceneSkip();return;}
    t->id=id;t->w=w;t->h=h;t->bytes=bytes;t->native=native;t->next=textures;textures=t;textureBytes+=bytes;
}
void rlMetalSceneTexImage2D(unsigned target,int level,int internal,int w,int h,int border,unsigned format,unsigned type,const void *data)
{
    glTexImage2D(target,level,internal,w,h,border,format,type,data);
    if(active&&target==GL_TEXTURE_2D&&level==0)CaptureTexture(BoundTexture(),w,h,format,type,data);
}
void rlMetalSceneTexSubImage2D(unsigned target,int level,int x,int y,int w,int h,unsigned format,unsigned type,const void *data)
{
    glTexSubImage2D(target,level,x,y,w,h,format,type,data);
    if(!active||target!=GL_TEXTURE_2D||level!=0)return;
    unsigned id=BoundTexture();SceneTexture *t=FindTexture(id);
    if(t&&x==0&&y==0&&w==t->w&&h==t->h)CaptureTexture(id,w,h,format,type,data);
    else{RemoveTexture(id);rlMetalSceneSkip();}
}
void rlMetalSceneDeleteTextures(int count,const unsigned *ids)
{
    if(active&&ids)for(int i=0;i<count;i++)RemoveTexture(ids[i]);
    glDeleteTextures(count,ids);
}
static bool ReadAttribute(GLint program,const char *name,SceneAttribute *out,bool required)
{
    memset(out,0,sizeof(*out));
    out->constant[0]=out->constant[1]=out->constant[2]=out->constant[3]=1;
    GLint loc=glGetAttribLocation(program,name);
    if(loc<0)return !required;
    GLint enabled=0;glGetVertexAttribiv((GLuint)loc,GL_VERTEX_ATTRIB_ARRAY_ENABLED,&enabled);
    if(!enabled){
        if(required)return false;
        glGetVertexAttribfv((GLuint)loc,GL_CURRENT_VERTEX_ATTRIB,out->constant);
        return true;
    }
    GLint buffer=0,stride=0,type=0,size=0,normalized=0;void *offset=NULL;
    glGetVertexAttribiv((GLuint)loc,GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING,&buffer);
    glGetVertexAttribiv((GLuint)loc,GL_VERTEX_ATTRIB_ARRAY_STRIDE,&stride);
    glGetVertexAttribiv((GLuint)loc,GL_VERTEX_ATTRIB_ARRAY_TYPE,&type);
    glGetVertexAttribiv((GLuint)loc,GL_VERTEX_ATTRIB_ARRAY_SIZE,&size);
    glGetVertexAttribiv((GLuint)loc,GL_VERTEX_ATTRIB_ARRAY_NORMALIZED,&normalized);
    glGetVertexAttribPointerv((GLuint)loc,GL_VERTEX_ATTRIB_ARRAY_POINTER,&offset);
    SceneBuffer *b=FindBuffer((unsigned)buffer);
    unsigned element=type==GL_FLOAT?4:type==GL_UNSIGNED_BYTE?1:0;
    if(!b||!element||size<1||size>4||stride<0)return false;
    out->enabled=true;out->buffer=(unsigned)buffer;out->type=(unsigned)type;out->size=size;
    out->offset=(uintptr_t)offset;out->stride=stride?(size_t)stride:(size_t)size*element;
    out->normalized=normalized!=0;out->revision=b->revision;
    return true;
}
static bool AttributeValue(const SceneAttribute *a,size_t index,float *out,int components)
{
    for(int i=0;i<components;i++)out[i]=a->enabled?(i==3?1:0):a->constant[i];
    if(!a->enabled)return true;
    SceneBuffer *b=FindBuffer(a->buffer);
    size_t element=a->type==GL_FLOAT?4:1;
    if(!b||!MetalSceneVertexRange(b->bytes,a->offset,a->stride,index,(size_t)a->size*element))return false;
    const uint8_t *p=b->data+a->offset+index*a->stride;
    for(int i=0;i<a->size&&i<components;i++){
        if(a->type==GL_FLOAT)memcpy(out+i,p+i*4,4);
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
static void DrawNative(unsigned mode,int first,int count,unsigned type,const void *indices,bool indexed)
{
    if(count==0)return;
    if(!owner||failed||!OnScreen()||count<0||first<0||count>MAX_INDICES||
       (mode!=GL_TRIANGLES&&mode!=GL_LINES)||count%(mode==GL_LINES?2:3)){rlMetalSceneSkip();return;}
    if(indexed&&(type!=GL_UNSIGNED_SHORT||!BoundBuffer(GL_ELEMENT_ARRAY_BUFFER))){rlMetalSceneSkip();return;}
    GLint program=0;glGetIntegerv(GL_CURRENT_PROGRAM,&program);
    if(!program){rlMetalSceneSkip();return;}
    GLint mvpLoc=glGetUniformLocation(program,"mvp"),texLoc=glGetUniformLocation(program,"texture0");
    bool terrain=glGetUniformLocation(program,"ground")>=0;
    bool custom=terrain||glGetUniformLocation(program,"lightDirection")>=0;
    if(mvpLoc<0||glGetUniformLocation(program,"waterTime")>=0||
       glGetUniformLocation(program,"blurStep")>=0||(!terrain&&texLoc<0&&glGetAttribLocation(program,"vertexColor")<0)){
        rlMetalSceneSkip();return;
    }
    SceneKey key={0};key.mode=mode;key.first=(size_t)first;key.count=(size_t)count;
    if(indexed){
        key.indexBuffer=BoundBuffer(GL_ELEMENT_ARRAY_BUFFER);key.indexOffset=(uintptr_t)indices;
        SceneBuffer *b=FindBuffer(key.indexBuffer);if(!b){rlMetalSceneSkip();return;}key.indexRevision=b->revision;
    }
    if(!ReadAttribute(program,"vertexPosition",&key.position,true)||
       !ReadAttribute(program,"vertexColor",&key.color,false)||
       !ReadAttribute(program,"vertexTexCoord",&key.uv,false)){rlMetalSceneSkip();return;}
    RLMetalTexture texture=NULL;
    if(texLoc>=0&&!terrain){
        GLint unit=0,old=GL_TEXTURE0;glGetUniformiv(program,texLoc,&unit);
        if(unit<0||unit>=8){rlMetalSceneSkip();return;}
        glGetIntegerv(GL_ACTIVE_TEXTURE,&old);glActiveTexture(GL_TEXTURE0+(unsigned)unit);
        unsigned id=BoundTexture();glActiveTexture((unsigned)old);
        SceneTexture *t=FindTexture(id);if(!t){rlMetalSceneSkip();return;}texture=t->native;
    }
    if(!EnsureFrame()){rlMetalSceneSkip();return;}
    float mvp[16];glGetUniformfv(program,mvpLoc,mvp);
    RLMetalSceneDrawState state={.tint={1,1,1,1},.lines=mode==GL_LINES};
    GLint tint=glGetUniformLocation(program,"colDiffuse");
    if(tint>=0)glGetUniformfv(program,tint,state.tint);
    glGetIntegerv(GL_VIEWPORT,state.viewport);
    state.viewport[1]=height-state.viewport[1]-state.viewport[3];
    state.scissorEnabled=glIsEnabled(GL_SCISSOR_TEST)!=0;
    if(state.scissorEnabled){glGetIntegerv(GL_SCISSOR_BOX,state.scissor);state.scissor[1]=height-state.scissor[1]-state.scissor[3];}
    state.depthTest=glIsEnabled(GL_DEPTH_TEST)!=0;GLboolean depthWrite=GL_TRUE;
    glGetBooleanv(GL_DEPTH_WRITEMASK,&depthWrite);state.depthWrite=depthWrite!=0;
    GLboolean colorMask[4];glGetBooleanv(GL_COLOR_WRITEMASK,colorMask);
    if(!colorMask[0]||!colorMask[1]||!colorMask[2]||!colorMask[3]){rlMetalSceneSkip();return;}
    bool cached=false;RLMetalMesh mesh=BuildMesh(&key,&cached);
    if(!mesh){rlMetalSceneSkip();return;}
    bool drawn=rlMetalDrawScene(context,mesh,texture,0,(size_t)count,mvp,&state);
    if(!cached)rlMetalDestroyMesh(mesh);
    if(!drawn){rlMetalSceneSkip();return;}
    current.draws++;
    if(custom)current.simplified++;
    if(mode==GL_LINES)current.lines+=(size_t)count/2;else current.triangles+=(size_t)count/3;
}
void rlMetalSceneDrawArrays(unsigned mode,int first,int count)
{
    if(!active){glDrawArrays(mode,first,count);return;}
    @autoreleasepool {DrawNative(mode,first,count,0,NULL,false);}
}
void rlMetalSceneDrawElements(unsigned mode,int count,unsigned type,const void *indices)
{
    if(!active){glDrawElements(mode,count,type,indices);return;}
    @autoreleasepool {DrawNative(mode,0,count,type,indices,true);}
}
