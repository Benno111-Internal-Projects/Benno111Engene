#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import <TargetConditionals.h>
#include <string.h>
#include "rl_metal.h"
#ifdef BENNO_RLMETAL_SDL
#include <SDL.h>
#include <SDL_metal.h>
#endif

_Static_assert(sizeof(RLMetalVertex) == 10*sizeof(float), "Metal vertex stride");
@interface BennoMetalMesh : NSObject
@property(nonatomic,strong) id<MTLBuffer> vertices, indices;
@property(nonatomic) NSUInteger count;
@end
@implementation BennoMetalMesh
@end
@interface BennoMetalContext : NSObject
@property(nonatomic,strong) id<MTLDevice> device;
@property(nonatomic,strong) id<MTLCommandQueue> queue;
@property(nonatomic,strong) id<MTLRenderPipelineState> rgbaPipeline, bgraPipeline;
@property(nonatomic,strong) id<MTLDepthStencilState> depthOn, depthOff, depthRead;
@property(nonatomic,strong) id<MTLTexture> white, offscreen, depth;
@property(nonatomic,strong) CAMetalLayer *layer;
@property(nonatomic,strong) id<CAMetalDrawable> drawable;
@property(nonatomic,strong) id<MTLCommandBuffer> command, lastOffscreen, lastSubmitted;
@property(nonatomic,strong) id<MTLRenderCommandEncoder> encoder;
@property(nonatomic) struct SDL_Window *window;
@property(nonatomic) void *view;
@property(nonatomic) bool renderingOffscreen;
@end
@implementation BennoMetalContext
@end

// Metal clip depth is [0,w], unlike the raylib/OpenGL convention [-w,w].
static NSString *const shaderSource =
@"#include <metal_stdlib>\n"
 "using namespace metal;\n"
 "struct Out { float4 position [[position]]; float4 color; float2 uv; };\n"
 "vertex Out rl_vertex(uint i [[vertex_id]], device const float *v [[buffer(0)]], constant float4x4 &m [[buffer(1)]], constant float4 &tint [[buffer(2)]]) {\n"
 "  uint o=i*10; Out r; r.position=m*float4(v[o],v[o+1],v[o+2],v[o+3]);\n"
 "  r.position.z=(r.position.z+r.position.w)*0.5;\n"
 "  r.color=float4(v[o+4],v[o+5],v[o+6],v[o+7])*tint; r.uv=float2(v[o+8],v[o+9]); return r; }\n"
 "fragment float4 rl_fragment(Out v [[stage_in]], texture2d<float> tex [[texture(0)]]) {\n"
 "  constexpr sampler s(coord::normalized, address::clamp_to_edge, filter::linear); return v.color*tex.sample(s,v.uv); }\n";

static id<MTLRenderPipelineState> Pipeline(id<MTLDevice> device,id<MTLLibrary> library,MTLPixelFormat format)
{
    MTLRenderPipelineDescriptor *p=[MTLRenderPipelineDescriptor new];
    p.vertexFunction=[library newFunctionWithName:@"rl_vertex"];
    p.fragmentFunction=[library newFunctionWithName:@"rl_fragment"];
    p.depthAttachmentPixelFormat=MTLPixelFormatDepth32Float;
    p.colorAttachments[0].pixelFormat=format;
    p.colorAttachments[0].blendingEnabled=YES;
    p.colorAttachments[0].sourceRGBBlendFactor=MTLBlendFactorSourceAlpha;
    p.colorAttachments[0].destinationRGBBlendFactor=MTLBlendFactorOneMinusSourceAlpha;
    p.colorAttachments[0].sourceAlphaBlendFactor=MTLBlendFactorOne;
    p.colorAttachments[0].destinationAlphaBlendFactor=MTLBlendFactorOneMinusSourceAlpha;
    NSError *error=nil;
    id<MTLRenderPipelineState> result=[device newRenderPipelineStateWithDescriptor:p error:&error];
    if(!result) NSLog(@"raylib Metal pipeline: %@",error);
    return result;
}
static id<MTLTexture> Texture(BennoMetalContext *c,unsigned w,unsigned h,MTLPixelFormat format,MTLTextureUsage usage,MTLStorageMode storage)
{
    if(!w||!h||w>16384||h>16384)return nil;
    MTLTextureDescriptor *d=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format width:w height:h mipmapped:NO];
    d.usage=usage; d.storageMode=storage;
    return [c.device newTextureWithDescriptor:d];
}
static id<MTLTexture> Upload(BennoMetalContext *c,unsigned w,unsigned h,const void *rgba)
{
    if(!rgba)return nil;
    MTLStorageMode storage=MTLStorageModeShared;
#if TARGET_OS_OSX
    if(!c.device.hasUnifiedMemory) storage=MTLStorageModeManaged;
#endif
    id<MTLTexture> t=Texture(c,w,h,MTLPixelFormatRGBA8Unorm,MTLTextureUsageShaderRead,storage);
    if(t) [t replaceRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:0 withBytes:rgba bytesPerRow:(NSUInteger)w*4];
    return t;
}
bool rlMetalDeviceAvailable(void)
{
    @autoreleasepool { return MTLCreateSystemDefaultDevice()!=nil; }
}
RLMetalContext rlMetalCreate(void)
{
    @autoreleasepool {
        BennoMetalContext *c=[BennoMetalContext new];
        c.device=MTLCreateSystemDefaultDevice();
        if(!c.device)return NULL;
        c.queue=[c.device newCommandQueue];
        NSError *error=nil;
        id<MTLLibrary> lib=[c.device newLibraryWithSource:shaderSource options:nil error:&error];
        if(!lib){NSLog(@"raylib Metal shader: %@",error);return NULL;}
        c.rgbaPipeline=Pipeline(c.device,lib,MTLPixelFormatRGBA8Unorm);
        c.bgraPipeline=Pipeline(c.device,lib,MTLPixelFormatBGRA8Unorm);
        MTLDepthStencilDescriptor *d=[MTLDepthStencilDescriptor new];
        d.depthCompareFunction=MTLCompareFunctionLessEqual; d.depthWriteEnabled=YES;
        c.depthOn=[c.device newDepthStencilStateWithDescriptor:d];
        d.depthWriteEnabled=NO;
        c.depthRead=[c.device newDepthStencilStateWithDescriptor:d];
        d.depthCompareFunction=MTLCompareFunctionAlways;
        c.depthOff=[c.device newDepthStencilStateWithDescriptor:d];
        const uint8_t white[]={255,255,255,255};
        c.white=Upload(c,1,1,white);
        if(!c.queue||!c.rgbaPipeline||!c.bgraPipeline||!c.depthOn||!c.depthOff||!c.depthRead||!c.white)return NULL;
        return (__bridge_retained void *)c;
    }
}
void rlMetalDestroy(RLMetalContext handle)
{
    if(!handle)return;
    BennoMetalContext *c=(__bridge_transfer BennoMetalContext *)handle;
    if(c.encoder)rlMetalEndFrame(handle);
    // All submitted work uses this queue. Finish presentation before detaching
    // the CAMetalLayer or letting SDL destroy its window during a soft restart.
    [c.lastSubmitted waitUntilCompleted];
    [c.lastOffscreen waitUntilCompleted];
#ifdef BENNO_RLMETAL_SDL
    c.layer=nil;
    if(c.view)SDL_Metal_DestroyView(c.view);
#endif
}
bool rlMetalAttachWindow(RLMetalContext handle,struct SDL_Window *window)
{
#ifdef BENNO_RLMETAL_SDL
    BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
    if(!c||!window||c.layer||c.encoder||![NSThread isMainThread])return false;
    Uint32 flags=SDL_GetWindowFlags(window);
    if(!(flags&SDL_WINDOW_METAL)||(flags&SDL_WINDOW_OPENGL))return false;
    SDL_MetalView view=SDL_Metal_CreateView(window);
    if(!view)return false;
    CAMetalLayer *layer=(__bridge CAMetalLayer *)SDL_Metal_GetLayer(view);
    if(!layer){SDL_Metal_DestroyView(view);return false;}
    layer.device=c.device; layer.pixelFormat=MTLPixelFormatBGRA8Unorm; layer.framebufferOnly=YES;
    c.layer=layer; c.window=window; c.view=view; return true;
#else
    (void)handle;(void)window;return false;
#endif
}
bool rlMetalAttachLayer(RLMetalContext handle,void *layerHandle)
{
    BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
    CAMetalLayer *layer=(__bridge CAMetalLayer *)layerHandle;
    if(!c||!layer||c.layer||c.encoder||![NSThread isMainThread]||
       ![layer isKindOfClass:[CAMetalLayer class]])return false;
    layer.device=c.device;
    layer.pixelFormat=MTLPixelFormatBGRA8Unorm;
    layer.framebufferOnly=YES;
    c.layer=layer;
    return true;
}
static bool Begin(BennoMetalContext *c,id<MTLTexture> color,const float *clear)
{
    if(!c||!color||c.encoder||!clear)return false;
    if(c.depth.width!=color.width||c.depth.height!=color.height)
        c.depth=Texture(c,(unsigned)color.width,(unsigned)color.height,MTLPixelFormatDepth32Float,MTLTextureUsageRenderTarget,MTLStorageModePrivate);
    if(!c.depth)return false;
    MTLRenderPassDescriptor *p=[MTLRenderPassDescriptor renderPassDescriptor];
    p.colorAttachments[0].texture=color;
    p.colorAttachments[0].loadAction=MTLLoadActionClear;
    p.colorAttachments[0].storeAction=MTLStoreActionStore;
    p.colorAttachments[0].clearColor=MTLClearColorMake(clear[0],clear[1],clear[2],clear[3]);
    p.depthAttachment.texture=c.depth; p.depthAttachment.loadAction=MTLLoadActionClear;
    p.depthAttachment.storeAction=MTLStoreActionDontCare; p.depthAttachment.clearDepth=1.0;
    if(!c.command)c.command=[c.queue commandBuffer];
    c.encoder=[c.command renderCommandEncoderWithDescriptor:p];
    if(!c.encoder){c.command=nil;return false;}
    [c.encoder setRenderPipelineState:color.pixelFormat==MTLPixelFormatRGBA8Unorm?c.rgbaPipeline:c.bgraPipeline];
    [c.encoder setViewport:(MTLViewport){0,0,color.width,color.height,0,1}];
    return true;
}
bool rlMetalBeginFrame(RLMetalContext handle,const float clear[4])
{
    @autoreleasepool {
        BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
        if(!c||!c.layer||c.encoder||!clear||![NSThread isMainThread])return false;
        if(c.lastSubmitted.status==MTLCommandBufferStatusError){
            NSLog(@"raylib Metal command buffer: %@",c.lastSubmitted.error);return false;
        }
#ifdef BENNO_RLMETAL_SDL
        if(c.window){
            int w=0,h=0; SDL_Metal_GetDrawableSize(c.window,&w,&h);
            if(w<=0||h<=0)return false;
            c.layer.drawableSize=CGSizeMake(w,h);
        }
#endif
        id<CAMetalDrawable> drawable=[c.layer nextDrawable];
        if(!drawable||!Begin(c,drawable.texture,clear))return false;
        c.drawable=drawable; c.renderingOffscreen=false;return true;
    }
}
bool rlMetalClearFrame(RLMetalContext handle,const float clear[4])
{
    BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
    if(!c.encoder||!c.drawable||!clear)return false;
    [c.encoder endEncoding];c.encoder=nil;
    return Begin(c,c.drawable.texture,clear);
}
bool rlMetalBeginOffscreen(RLMetalContext handle,unsigned w,unsigned h,const float clear[4])
{
    @autoreleasepool {
        BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
        if(!c||c.encoder||!w||!h||!clear)return false;
        id<MTLTexture> color=c.offscreen;
        if(color.width!=w||color.height!=h)
            color=Texture(c,w,h,MTLPixelFormatRGBA8Unorm,MTLTextureUsageRenderTarget|MTLTextureUsageShaderRead,MTLStorageModePrivate);
        if(!Begin(c,color,clear))return false;
        c.offscreen=color; c.renderingOffscreen=true;return true;
    }
}
RLMetalMesh rlMetalCreateMesh(RLMetalContext handle,const RLMetalVertex *vertices,size_t count,const uint16_t *indices,size_t n)
{
    @autoreleasepool {
        BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
        if(!c||!vertices||!count||count>SIZE_MAX/sizeof(*vertices)||n>SIZE_MAX/sizeof(*indices)||(!indices&&n))return NULL;
        for(size_t i=0;i<n;++i)if(indices[i]>=count)return NULL;
        BennoMetalMesh *m=[BennoMetalMesh new];
        m.vertices=[c.device newBufferWithBytes:vertices length:count*sizeof(*vertices) options:MTLResourceStorageModeShared];
        if(n)m.indices=[c.device newBufferWithBytes:indices length:n*sizeof(*indices) options:MTLResourceStorageModeShared];
        if(!m.vertices||(n&&!m.indices))return NULL;
        m.count=n?n:count;
        return (__bridge_retained void *)m;
    }
}
void rlMetalDestroyMesh(RLMetalMesh mesh){if(mesh){(void)CFBridgingRelease(mesh);}}
RLMetalTexture rlMetalCreateTexture(RLMetalContext handle,unsigned w,unsigned h,const void *rgba)
{
    @autoreleasepool {
        BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
        if(!c)return NULL;
        id<MTLTexture> t=Upload(c,w,h,rgba);
        return t?(__bridge_retained void *)t:NULL;
    }
}
void rlMetalDestroyTexture(RLMetalTexture texture){if(texture){(void)CFBridgingRelease(texture);}}
bool rlMetalUpdateTexture(RLMetalContext handle,RLMetalTexture texture,unsigned w,unsigned h,const void *rgba)
{
    @autoreleasepool {
        BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
        id<MTLTexture> t=(__bridge id<MTLTexture>)texture;
        if(!c||!t||!rgba||c.encoder||!w||!h||t.device!=c.device||
           t.pixelFormat!=MTLPixelFormatRGBA8Unorm||t.width!=w||t.height!=h||
           t.storageMode==MTLStorageModePrivate||t.storageMode==MTLStorageModeMemoryless)return false;
        [c.lastSubmitted waitUntilCompleted];
        if(c.lastSubmitted&&c.lastSubmitted.status!=MTLCommandBufferStatusCompleted)return false;
        [t replaceRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:0 withBytes:rgba bytesPerRow:(NSUInteger)w*4];
        return true;
    }
}
bool rlMetalDrawScene(RLMetalContext handle,RLMetalMesh mesh,RLMetalTexture texture,size_t first,size_t count,const float *mvp,const RLMetalSceneDrawState *state)
{
    BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
    BennoMetalMesh *m=(__bridge BennoMetalMesh *)mesh;
    id<MTLTexture> t=texture?(__bridge id<MTLTexture>)texture:c.white;
    bool lines=state&&state->lines;
    if(!c.encoder||!m||m.vertices.device!=c.device||t.device!=c.device||!count||
       count%(lines?2:3)||first>m.count||count>m.count-first)return false;
    static const float identity[]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    static const float white[]={1,1,1,1};
    NSUInteger width=c.depth.width,height=c.depth.height;
    if(state){
        const int *v=state->viewport;
        if(v[2]<=0||v[3]<=0)return true;
        [c.encoder setViewport:(MTLViewport){v[0],v[1],v[2],v[3],0,1}];
        if(state->scissorEnabled){
            const int *s=state->scissor;
            int64_t x0=MAX(0,s[0]),y0=MAX(0,s[1]);
            int64_t x1=MIN((int64_t)width,(int64_t)s[0]+s[2]);
            int64_t y1=MIN((int64_t)height,(int64_t)s[1]+s[3]);
            if(x1<=x0||y1<=y0)return true;
            [c.encoder setScissorRect:(MTLScissorRect){(NSUInteger)x0,(NSUInteger)y0,(NSUInteger)(x1-x0),(NSUInteger)(y1-y0)}];
        }else [c.encoder setScissorRect:(MTLScissorRect){0,0,width,height}];
        [c.encoder setDepthStencilState:state->depthTest?(state->depthWrite?c.depthOn:c.depthRead):c.depthOff];
    }else{
        [c.encoder setViewport:(MTLViewport){0,0,width,height,0,1}];
        [c.encoder setScissorRect:(MTLScissorRect){0,0,width,height}];
        [c.encoder setDepthStencilState:c.depthOff];
    }
    [c.encoder setVertexBuffer:m.vertices offset:0 atIndex:0];
    [c.encoder setVertexBytes:mvp?mvp:identity length:sizeof(identity) atIndex:1];
    [c.encoder setVertexBytes:state?state->tint:white length:sizeof(white) atIndex:2];
    [c.encoder setFragmentTexture:t atIndex:0];
    MTLPrimitiveType primitive=lines?MTLPrimitiveTypeLine:MTLPrimitiveTypeTriangle;
    if(m.indices)[c.encoder drawIndexedPrimitives:primitive indexCount:count indexType:MTLIndexTypeUInt16 indexBuffer:m.indices indexBufferOffset:first*sizeof(uint16_t)];
    else [c.encoder drawPrimitives:primitive vertexStart:first vertexCount:count];
    return true;
}
bool rlMetalDraw(RLMetalContext handle,RLMetalMesh mesh,RLMetalTexture texture,size_t first,size_t count,const float *mvp,bool depth)
{
    BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
    RLMetalSceneDrawState state={.tint={1,1,1,1},.viewport={0,0,(int)c.depth.width,(int)c.depth.height},
        .depthTest=depth,.depthWrite=depth};
    return rlMetalDrawScene(handle,mesh,texture,first,count,mvp,&state);
}
bool rlMetalEndFrame(RLMetalContext handle)
{
    @autoreleasepool {
        BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
        if(!c.encoder)return false;
        [c.encoder endEncoding]; c.encoder=nil;
        if(c.drawable)[c.command presentDrawable:c.drawable];
        [c.command commit];
        c.lastSubmitted=c.command;
        if(c.renderingOffscreen)c.lastOffscreen=c.command;
        c.drawable=nil; c.command=nil; c.renderingOffscreen=false;return true;
    }
}
bool rlMetalReadPixels(RLMetalContext handle,void *rgba,size_t capacity)
{
    @autoreleasepool {
        BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
        if(!c||c.encoder||!rgba||!c.lastOffscreen||!c.offscreen)return false;
        NSUInteger w=c.offscreen.width,h=c.offscreen.height,row=w*4,pitch=(row+255)&~(NSUInteger)255;
        if(capacity<row*h)return false;
        [c.lastOffscreen waitUntilCompleted];
        if(c.lastOffscreen.status!=MTLCommandBufferStatusCompleted)return false;
        id<MTLBuffer> buffer=[c.device newBufferWithLength:pitch*h options:MTLResourceStorageModeShared];
        if(!buffer)return false;
        id<MTLCommandBuffer> cmd=[c.queue commandBuffer];
        id<MTLBlitCommandEncoder> blit=[cmd blitCommandEncoder];
        if(!blit)return false;
        [blit copyFromTexture:c.offscreen sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0) sourceSize:MTLSizeMake(w,h,1) toBuffer:buffer destinationOffset:0 destinationBytesPerRow:pitch destinationBytesPerImage:pitch*h];
        [blit endEncoding];[cmd commit];[cmd waitUntilCompleted];
        if(cmd.status!=MTLCommandBufferStatusCompleted)return false;
        for(NSUInteger y=0;y<h;++y)memcpy((uint8_t*)rgba+y*row,(uint8_t*)buffer.contents+y*pitch,row);
        return true;
    }
}
