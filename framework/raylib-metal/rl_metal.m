#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import <TargetConditionals.h>
#include <string.h>
#include "rl_metal.h"
#include "rl_metal_scene_policy.h"
#ifdef BENNO_RLMETAL_SDL
#include <SDL.h>
#include <SDL_metal.h>
#endif

_Static_assert(sizeof(RLMetalVertex) == 14*sizeof(float), "Metal vertex stride");
@interface BennoMetalMesh : NSObject
@property(nonatomic,strong) id<MTLBuffer> vertices, indices;
@property(nonatomic) NSUInteger count,vertexOffset,indexOffset;
@end
@implementation BennoMetalMesh
@end
@interface BennoMetalStream : NSObject
@property(nonatomic,strong) id<MTLBuffer> buffer;
@property(nonatomic,strong) id<MTLCommandBuffer> command;
@property(nonatomic) NSUInteger used;
@end
@implementation BennoMetalStream
@end
@interface BennoMetalContext : NSObject
@property(nonatomic,strong) id<MTLDevice> device;
@property(nonatomic,strong) id<MTLCommandQueue> queue;
@property(nonatomic,strong) NSArray<id<MTLRenderPipelineState>> *rgbaPipelines, *bgraPipelines;
@property(nonatomic,strong) id<MTLLibrary> library;
@property(nonatomic,strong) NSMutableDictionary<NSNumber *,id<MTLRenderPipelineState>> *maskedPipelines;
@property(nonatomic) bool rgbaTarget;
@property(nonatomic,strong) id<MTLDepthStencilState> depthOn, depthOff, depthRead;
@property(nonatomic,strong) id<MTLTexture> white, whiteCube, offscreen, depth, screenDepth, offscreenDepth, passColor;
@property(nonatomic,strong) CAMetalLayer *layer;
@property(nonatomic,strong) id<CAMetalDrawable> drawable;
@property(nonatomic,strong) id<MTLCommandBuffer> command, lastOffscreen, lastSubmitted, previousSubmitted, uploads, lastUpload;
@property(nonatomic,strong) id<MTLRenderCommandEncoder> encoder;
@property(nonatomic) struct SDL_Window *window;
@property(nonatomic) void *view;
@property(nonatomic) bool renderingOffscreen;
@property(nonatomic,strong) NSMutableArray<BennoMetalStream *> *streams;
@end
@implementation BennoMetalContext
@end

// Metal clip depth is [0,w], unlike the raylib/OpenGL convention [-w,w].
static NSString *const shaderSource =
@"#include <metal_stdlib>\n"
 "using namespace metal;\n"
 "struct Lighting { float4 p[11]; float4x4 normalMatrix,modelMatrix,headInverse; };\n"
 "struct Out { float4 position [[position]]; float4 color; float2 uv; float3 local; float3 normal; float3 world; float clipW; };\n"
 "vertex Out rl_vertex(uint i [[vertex_id]],device const float *v [[buffer(0)]],constant float4x4 &m [[buffer(1)]],constant float4 &tint [[buffer(2)]],constant Lighting &l [[buffer(3)]]) {\n"
 "    uint o=i*14; Out r;\n"
 "    float4 pos=float4(v[o],v[o+1],v[o+2],v[o+3]);\n"
 "    r.local=pos.xyz; r.position=m*pos; r.clipW=r.position.w;\n"
 "    r.position.z=(r.position.z+r.position.w)*0.5;\n"
 "    if(int(l.p[0].x)==5)r.position.z=r.position.w;\n"
 "    r.color=float4(v[o+4],v[o+5],v[o+6],v[o+7])*tint;\n"
 "    r.uv=float2(v[o+8],v[o+9]);\n"
 "    float3 n=float3(v[o+10],v[o+11],v[o+12]);\n"
 "    r.normal=int(l.p[0].x)==1?(l.normalMatrix*float4(n,0)).xyz:n;\n"
 "    r.world=(l.modelMatrix*pos).xyz;\n"
 "    return r;\n"
 "}\n"
 "float3 safeNormal(float3 n){return n*rsqrt(max(dot(n,n),0.0001f));}\n"
 "float3 fog(float3 c,float d,float f){return mix(c,float3(.122,.341,.388),(1-exp(-.09f*max(d-.8f,0.f)))*clamp(f,0.f,1.f));}\n"
 "fragment float4 rl_fragment(Out v [[stage_in]],bool front [[front_facing]],\n"
 "    texture2d<float> tex [[texture(0)]],texture2d<float> tex1 [[texture(1)]],\n"
 "    texture2d<float> tex2 [[texture(2)]],texturecube<float> cube [[texture(3)]],\n"
 "    constant Lighting &l [[buffer(0)]]) {\n"
 "    constexpr sampler edge(coord::normalized,address::clamp_to_edge,filter::linear,mip_filter::linear);\n"
 "    constexpr sampler point(coord::normalized,address::clamp_to_edge,filter::nearest);\n"
 "    constexpr sampler repeat(coord::normalized,address::repeat,filter::linear,mip_filter::linear);\n"
 "    int mode=int(l.p[0].x);\n"
 "    float2 uv=v.uv; if(l.p[10].z>0)uv.y=1-uv.y;\n"
 "    float4 base=(l.p[10].w>0?tex.sample(point,uv):(l.p[10].y>0?tex.sample(repeat,uv):tex.sample(edge,uv)))*v.color;\n"
 "    if(mode==6){\n"
 "        float2 x=float2(l.p[3].x,0),y=float2(0,l.p[3].y);\n"
 "        float3 rgb=4*tex.sample(edge,uv).rgb+2*(tex.sample(edge,uv+x).rgb+tex.sample(edge,uv-x).rgb+tex.sample(edge,uv+y).rgb+tex.sample(edge,uv-y).rgb);\n"
 "        rgb+=tex.sample(edge,uv+x+y).rgb+tex.sample(edge,uv+x-y).rgb+tex.sample(edge,uv-x+y).rgb+tex.sample(edge,uv-x-y).rgb;\n"
 "        return float4(rgb*.0625f,1)*v.color;\n"
 "    }\n"
 "    float3 n=safeNormal(v.normal);\n"
 "    if(mode==0)return base;\n"
 "    if(mode==5)return float4(mix(cube.sample(edge,v.local).rgb,float3(.122,.341,.388),l.p[0].y*.9f),1);\n"
 "    if(mode==1){\n"
 "        if(l.p[0].w>0){\n"
 "            float3 head=(l.headInverse*float4(v.local,1)).xyz;\n"
 "            if(all(head>=l.p[7].xyz)&&all(head<=l.p[8].xyz))discard_fragment();\n"
 "        }\n"
 "        if(l.p[0].z>0&&!front)n=-n;\n"
 "        if(l.p[2].w>0){\n"
 "            float2 b=float2(.026,.026);\n"
 "            base=(tex.sample(edge,v.uv)*4+tex.sample(edge,v.uv+float2(b.x,0))+tex.sample(edge,v.uv-float2(b.x,0))+tex.sample(edge,v.uv+float2(0,b.y))+tex.sample(edge,v.uv-float2(0,b.y)))*.125f*v.color;\n"
 "            base.a=1;\n"
 "        }\n"
 "        if(base.a<.004f)discard_fragment();\n"
 "        float sun=max(dot(n,safeNormal(l.p[1].xyz)),0.f);\n"
 "        float sky=clamp(.5f+.5f*n.y,0.f,1.f);\n"
 "        float3 rgb=base.rgb*max(float3(0),1+l.p[2].xyz);\n"
 "        if(l.p[1].w>0){\n"
 "            float lum=dot(rgb,float3(.2126,.7152,.0722));\n"
 "            rgb=mix(rgb,mix(rgb*float3(.48,.76,.9),lum*float3(.40,.75,.96),.54f),l.p[1].w);\n"
 "        }\n"
 "        if(l.p[0].z>0){\n"
 "            rgb*=.72f+.13f*sky+.15f*sun;\n"
 "            rgb=select(1.055f*pow(max(rgb,float3(0)),float3(1.f/2.4f))-.055f,12.92f*rgb,rgb<=.0031308f);\n"
 "        }else rgb*=mix(float3(.58,.65,.73),float3(.80,.83,.84),sky)+sun*float3(.24,.20,.15);\n"
 "        return float4(fog(rgb,v.clipW,l.p[0].y),base.a);\n"
 "    }\n"
 "    if(mode==2){\n"
 "        float3 wp=float3(v.uv.x,v.local.y,v.uv.y);\n"
 "        float detail=smoothstep(.014f,.073f,1/max(v.clipW,.001f));\n"
 "        float grass=mix(.62f,tex.sample(repeat,wp.xz*.19f).r,detail);\n"
 "        float sediment=mix(.67f,tex1.sample(repeat,wp.xz*.13f).r,detail);\n"
 "        float weather=smoothstep(-.27f,.37f,(wp.y-l.p[3].x)*l.p[3].y+.58f*(grass-.62f));\n"
 "        float exposed=smoothstep(.045f,.23f,1-n.y+.08f*(sediment-.65f));\n"
 "        float3 weight=abs(n); weight*=weight; weight*=weight; weight/=max(dot(weight,float3(1)),.0001f);\n"
 "        float3 r=wp*.15f;\n"
 "        float rock=mix(.65f,dot(weight,float3(tex2.sample(repeat,r.zy).r,tex2.sample(repeat,r.xz).r,tex2.sample(repeat,r.xy).r)),detail);\n"
 "        float3 tint=v.color.rgb*1.28f+.045f;\n"
 "        float3 stone=mix(tint,dot(tint,float3(.30,.59,.11))*float3(1.08,1.04,1),.66f);\n"
 "        float3 soil=mix(tint*(.43f+.90f*grass),tint*float3(1.14,1.04,.90)*(.38f+.94f*sediment),weather);\n"
 "        float sun=max(dot(n,float3(.394,.788,.473)),0.f);\n"
 "        float3 lit=mix(soil,stone*(.45f+rock),exposed)*(float3(.77,.80,.84)+sun*float3(.26,.20,.14));\n"
 "        return float4(fog(lit,v.clipW,l.p[0].y),1);\n"
 "    }\n"
 "    if(mode==3){\n"
 "        float2 dims=max(l.p[4].xy,float2(1));\n"
 "        float2 grid=(v.local.xz+n.xz*.40f)/2.5f+float2(.5,1)*dims;\n"
 "        float3 layers=tex1.sample(edge,(floor(grid)+clamp(fract(grid),.125f,.875f))/dims).rgb;\n"
 "        float h=v.local.y;\n"
 "        float fire=h<1.38f?mix(layers.r,layers.g,clamp(h/1.38f,0.f,1.f)):mix(layers.g,layers.b,clamp((h-1.38f)/2.22f,0.f,1.f));\n"
 "        float3 light=float3(.20,.23,.29)+float3(1.24,.86,.51)*fire*l.p[4].z;\n"
 "        if(l.p[4].w>0)light=mix(light,float3(.79,.70,.61),smoothstep(0.f,l.p[4].w*1.7f,-grid.y));\n"
 "        float3 point=float3((grid.x-dims.x*.5f)*2.5f,h,(grid.y-dims.y)*2.5f);\n"
 "        float3 delta=point-l.p[5].xyz;float d=length(delta);\n"
 "        float cone=smoothstep(.82f,.96f,dot(delta/max(d,.01f),l.p[6].xyz));\n"
 "        light+=float3(1.25,1.16,.94)*l.p[5].w*cone*(1-smoothstep(1.f,13.f,d));\n"
 "        return float4(tex.sample(repeat,v.uv).rgb*v.color.rgb*light,base.a);\n"
 "    }\n"
 "    if(mode==4){\n"
 "        float2 p=v.world.xz; float time=l.p[9].w;\n"
 "        float a=dot(p,float2(.72,1.13))+time*1.8f;\n"
 "        float b=dot(p,float2(-1.37,.44))-time*2.1f;\n"
 "        float3 normal=safeNormal(float3(.09f*cos(a)-.07f*cos(b),1,.13f*cos(a)+.04f*cos(b)));\n"
 "        float3 view=safeNormal(l.p[9].xyz-v.world);\n"
 "        float fresnel=pow(1-clamp(abs(dot(normal,view)),0.f,1.f),3.f);\n"
 "        float d=distance(l.p[9].xyz,v.world),sub=l.p[10].x;\n"
 "        float3 rgb=mix(v.color.rgb*(.60f+.65f*(.5f+.5f*sin(a+.65f*sin(b)))),float3(.53,.76,.83),fresnel*.68f);\n"
 "        float haze=1-exp(-mix(.022f,.09f,sub)*max(d-1,0.f));\n"
 "        rgb=mix(rgb,mix(float3(.20,.43,.47),float3(.122,.341,.388),sub),haze*.85f);\n"
 "        float alpha=mix(mix(.30f,.84f,fresnel),.28f+.26f*fresnel,sub);\n"
 "        return float4(clamp(rgb,0.f,1.f),mix(alpha,.92f,haze*.82f));\n"
 "    }\n"
 "    return base;\n"
 "}\n";

static id<MTLRenderPipelineState> Pipeline(id<MTLDevice> device,id<MTLLibrary> library,MTLPixelFormat format,RLMetalBlendMode blend,unsigned mask)
{
    MTLRenderPipelineDescriptor *p=[MTLRenderPipelineDescriptor new];
    p.vertexFunction=[library newFunctionWithName:@"rl_vertex"];
    p.fragmentFunction=[library newFunctionWithName:@"rl_fragment"];
    p.depthAttachmentPixelFormat=MTLPixelFormatDepth32Float;
    p.colorAttachments[0].pixelFormat=format;
    p.colorAttachments[0].writeMask=(mask&1?MTLColorWriteMaskRed:0)|(mask&2?MTLColorWriteMaskGreen:0)|
        (mask&4?MTLColorWriteMaskBlue:0)|(mask&8?MTLColorWriteMaskAlpha:0);
    p.colorAttachments[0].blendingEnabled=blend!=RL_METAL_BLEND_OPAQUE;
    p.colorAttachments[0].sourceRGBBlendFactor=MTLBlendFactorSourceAlpha;
    p.colorAttachments[0].destinationRGBBlendFactor=MTLBlendFactorOneMinusSourceAlpha;
    p.colorAttachments[0].sourceAlphaBlendFactor=MTLBlendFactorOne;
    p.colorAttachments[0].destinationAlphaBlendFactor=MTLBlendFactorOneMinusSourceAlpha;
    if(blend==RL_METAL_BLEND_ADDITIVE){
        p.colorAttachments[0].destinationRGBBlendFactor=MTLBlendFactorOne;
        p.colorAttachments[0].destinationAlphaBlendFactor=MTLBlendFactorOne;
    }else if(blend==RL_METAL_BLEND_MULTIPLIED){
        p.colorAttachments[0].sourceRGBBlendFactor=MTLBlendFactorDestinationColor;
        p.colorAttachments[0].sourceAlphaBlendFactor=MTLBlendFactorDestinationAlpha;
    }else if(blend==RL_METAL_BLEND_ADD_COLORS||blend==RL_METAL_BLEND_SUBTRACT_COLORS){
        p.colorAttachments[0].sourceRGBBlendFactor=MTLBlendFactorOne;
        p.colorAttachments[0].destinationRGBBlendFactor=MTLBlendFactorOne;
        p.colorAttachments[0].destinationAlphaBlendFactor=MTLBlendFactorOne;
        if(blend==RL_METAL_BLEND_SUBTRACT_COLORS){
            p.colorAttachments[0].rgbBlendOperation=MTLBlendOperationSubtract;
            p.colorAttachments[0].alphaBlendOperation=MTLBlendOperationSubtract;
        }
    }else if(blend==RL_METAL_BLEND_PREMULTIPLY){
        p.colorAttachments[0].sourceRGBBlendFactor=MTLBlendFactorOne;
    }else if(blend==RL_METAL_BLEND_EXPOSURE){
        p.colorAttachments[0].sourceRGBBlendFactor=MTLBlendFactorDestinationColor;
        p.colorAttachments[0].destinationRGBBlendFactor=MTLBlendFactorOne;
        p.colorAttachments[0].sourceAlphaBlendFactor=MTLBlendFactorZero;
        p.colorAttachments[0].destinationAlphaBlendFactor=MTLBlendFactorOne;
    }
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
static id<MTLTexture> UploadCube(BennoMetalContext *c,unsigned size,const void *data)
{
    if(!size||size>4096||!data)return nil;
    MTLTextureDescriptor *d=[MTLTextureDescriptor textureCubeDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm size:size mipmapped:NO];
    d.usage=MTLTextureUsageShaderRead;
    d.storageMode=MTLStorageModeShared;
#if TARGET_OS_OSX
    if(!c.device.hasUnifiedMemory)d.storageMode=MTLStorageModeManaged;
#endif
    id<MTLTexture> t=[c.device newTextureWithDescriptor:d];
    for(unsigned i=0;t&&i<6;i++)[t replaceRegion:MTLRegionMake2D(0,0,size,size) mipmapLevel:0 slice:i withBytes:(const uint8_t*)data+(size_t)i*size*size*4 bytesPerRow:(size_t)size*4 bytesPerImage:(size_t)size*size*4];
    return t;
}
RLMetalTexture rlMetalCreateCubemap(RLMetalContext handle,unsigned size,const void *rgbaFaces)
{
    @autoreleasepool {
        BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
        id<MTLTexture> t=c?UploadCube(c,size,rgbaFaces):nil;
        return t?(__bridge_retained void*)t:NULL;
    }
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
        c.streams=[NSMutableArray arrayWithCapacity:3];
        NSError *error=nil;
        id<MTLLibrary> lib=[c.device newLibraryWithSource:shaderSource options:nil error:&error];
        if(!lib){NSLog(@"raylib Metal shader: %@",error);return NULL;}
        NSMutableArray<id<MTLRenderPipelineState>> *rgba=[NSMutableArray array],*bgra=[NSMutableArray array];
        for(int i=RL_METAL_BLEND_ALPHA;i<=RL_METAL_BLEND_PREMULTIPLY;i++){
            id<MTLRenderPipelineState> a=Pipeline(c.device,lib,MTLPixelFormatRGBA8Unorm,(RLMetalBlendMode)i,15);
            id<MTLRenderPipelineState> b=Pipeline(c.device,lib,MTLPixelFormatBGRA8Unorm,(RLMetalBlendMode)i,15);
            if(!a||!b)return NULL;
            [rgba addObject:a];[bgra addObject:b];
        }
        c.rgbaPipelines=rgba;c.bgraPipelines=bgra;c.library=lib;c.maskedPipelines=[NSMutableDictionary dictionary];
        MTLDepthStencilDescriptor *d=[MTLDepthStencilDescriptor new];
        d.depthCompareFunction=MTLCompareFunctionLessEqual; d.depthWriteEnabled=YES;
        c.depthOn=[c.device newDepthStencilStateWithDescriptor:d];
        d.depthWriteEnabled=NO;
        c.depthRead=[c.device newDepthStencilStateWithDescriptor:d];
        d.depthCompareFunction=MTLCompareFunctionAlways;
        c.depthOff=[c.device newDepthStencilStateWithDescriptor:d];
        const uint8_t white[]={255,255,255,255};
        c.white=Upload(c,1,1,white);
        uint8_t cubeWhite[24];memset(cubeWhite,255,sizeof(cubeWhite));c.whiteCube=UploadCube(c,1,cubeWhite);
        if(!c.queue||!c.rgbaPipelines||!c.bgraPipelines||!c.depthOn||!c.depthOff||!c.depthRead||!c.white||!c.whiteCube)return NULL;
        return (__bridge_retained void *)c;
    }
}
void rlMetalDestroy(RLMetalContext handle)
{
    if(!handle)return;
    BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
    // Submitted command buffers retain their resources through completion.
    // Never block UIKit on a suspended GPU while closing or changing renderers.
    rlMetalAbortFrame(handle);
    c.uploads=nil;
#ifdef BENNO_RLMETAL_SDL
    c.layer=nil;
    if(c.view)SDL_Metal_DestroyView(c.view);
#endif
    (void)CFBridgingRelease(handle);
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
    layer.allowsNextDrawableTimeout=YES;
    layer.presentsWithTransaction=NO;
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
    layer.allowsNextDrawableTimeout=YES;
    layer.presentsWithTransaction=NO;
    c.layer=layer;
    return true;
}
static bool FlushUploads(BennoMetalContext *c)
{
    if(!c.uploads)return true;
    if(c.lastUpload&&c.lastUpload.status<MTLCommandBufferStatusCompleted)return false;
    [c.uploads commit];c.lastUpload=c.uploads;c.uploads=nil;
    return true;
}
static bool ReadyForCommand(BennoMetalContext *c)
{
    if(c.command)return true;
    if(c.previousSubmitted&&c.previousSubmitted.status>=MTLCommandBufferStatusCompleted)c.previousSubmitted=nil;
    if(c.lastSubmitted&&c.lastSubmitted.status>=MTLCommandBufferStatusCompleted){
        if(c.lastSubmitted.status==MTLCommandBufferStatusError)NSLog(@"raylib Metal command buffer: %@",c.lastSubmitted.error);
        c.lastSubmitted=nil;
    }
    return !(c.previousSubmitted&&c.lastSubmitted)&&FlushUploads(c);
}
static id<MTLTexture> MatchDepth(BennoMetalContext *c,id<MTLTexture> depth,id<MTLTexture> color)
{
    if(depth.width==color.width&&depth.height==color.height)return depth;
    return Texture(c,(unsigned)color.width,(unsigned)color.height,MTLPixelFormatDepth32Float,MTLTextureUsageRenderTarget,MTLStorageModePrivate);
}
static bool Begin(BennoMetalContext *c,id<MTLTexture> color,id<MTLTexture> depth,const float *clear)
{
    if(!c||!color||!depth||c.encoder||color.width!=depth.width||color.height!=depth.height||!ReadyForCommand(c))return false;
    MTLRenderPassDescriptor *p=[MTLRenderPassDescriptor renderPassDescriptor];
    p.colorAttachments[0].texture=color;
    p.colorAttachments[0].loadAction=clear?MTLLoadActionClear:MTLLoadActionLoad;
    p.colorAttachments[0].storeAction=MTLStoreActionStore;
    if(clear)p.colorAttachments[0].clearColor=MTLClearColorMake(clear[0],clear[1],clear[2],clear[3]);
    p.depthAttachment.texture=depth;
    p.depthAttachment.loadAction=clear?MTLLoadActionClear:MTLLoadActionLoad;
    p.depthAttachment.storeAction=MTLStoreActionStore;p.depthAttachment.clearDepth=1.0;
    if(!c.command)c.command=[c.queue commandBuffer];
    c.encoder=[c.command renderCommandEncoderWithDescriptor:p];
    if(!c.encoder)return false;
    c.passColor=color;c.depth=depth;
    c.rgbaTarget=color.pixelFormat==MTLPixelFormatRGBA8Unorm;
    [c.encoder setRenderPipelineState:(c.rgbaTarget?c.rgbaPipelines:c.bgraPipelines)[RL_METAL_BLEND_ALPHA]];
    [c.encoder setViewport:(MTLViewport){0,0,color.width,color.height,0,1}];
    return true;
}
bool rlMetalHasDrawable(RLMetalContext handle)
{
    BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
    return c.drawable!=nil;
}
void rlMetalEndPass(RLMetalContext handle)
{
    BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
    if(c.encoder)[c.encoder endEncoding];
    c.encoder=nil;c.passColor=nil;c.depth=nil;
}
bool rlMetalBeginFrame(RLMetalContext handle,const float clear[4])
{
    @autoreleasepool {
        BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
        if(!c||!c.layer||c.encoder||!clear||![NSThread isMainThread]||!ReadyForCommand(c))return false;
        if(c.drawable)return Begin(c,c.drawable.texture,c.screenDepth,NULL);
#ifdef BENNO_RLMETAL_SDL
        if(c.window){
            int w=0,h=0;SDL_Metal_GetDrawableSize(c.window,&w,&h);
            if(w<=0||h<=0)return false;
            CGSize size=CGSizeMake(w,h);
            if(!CGSizeEqualToSize(c.layer.drawableSize,size))c.layer.drawableSize=size;
        }
#endif
        id<CAMetalDrawable> drawable=[c.layer nextDrawable];
        if(!drawable)return false;
        c.screenDepth=MatchDepth(c,c.screenDepth,drawable.texture);
        if(!Begin(c,drawable.texture,c.screenDepth,clear))return false;
        c.drawable=drawable;c.renderingOffscreen=false;return true;
    }
}
RLMetalTexture rlMetalCreateRenderTexture(RLMetalContext handle,unsigned w,unsigned h,bool depth)
{
    @autoreleasepool {
        BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
        if(!c)return NULL;
        id<MTLTexture> t=Texture(c,w,h,depth?MTLPixelFormatDepth32Float:MTLPixelFormatRGBA8Unorm,
            MTLTextureUsageRenderTarget|(depth?0:MTLTextureUsageShaderRead),MTLStorageModePrivate);
        return t?(__bridge_retained void*)t:NULL;
    }
}
bool rlMetalBeginTarget(RLMetalContext handle,RLMetalTexture color,RLMetalTexture depth,const float *clear)
{
    @autoreleasepool {
        BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
        id<MTLTexture> t=(__bridge id<MTLTexture>)color,d=(__bridge id<MTLTexture>)depth;
        if(!c||!t||!d||t.device!=c.device||d.device!=c.device||
           t.pixelFormat!=MTLPixelFormatRGBA8Unorm||d.pixelFormat!=MTLPixelFormatDepth32Float||
           !(t.usage&MTLTextureUsageRenderTarget)||!(d.usage&MTLTextureUsageRenderTarget))return false;
        return Begin(c,t,d,clear);
    }
}
bool rlMetalClearFrame(RLMetalContext handle,const float clear[4])
{
    @autoreleasepool {
        BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
        if(!c.encoder||!c.passColor||!clear)return false;
        id<MTLTexture> color=c.passColor,depth=c.depth;
        rlMetalEndPass(handle);
        return Begin(c,color,depth,clear);
    }
}
bool rlMetalBeginOffscreen(RLMetalContext handle,unsigned w,unsigned h,const float clear[4])
{
    @autoreleasepool {
        BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
        if(!c||c.command||c.encoder||!w||!h||!clear||!ReadyForCommand(c))return false;
        id<MTLTexture> color=c.offscreen;
        if(color.width!=w||color.height!=h)
            color=Texture(c,w,h,MTLPixelFormatRGBA8Unorm,MTLTextureUsageRenderTarget|MTLTextureUsageShaderRead,MTLStorageModePrivate);
        c.offscreenDepth=MatchDepth(c,c.offscreenDepth,color);
        if(!Begin(c,color,c.offscreenDepth,clear))return false;
        c.offscreen=color;c.renderingOffscreen=true;return true;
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
RLMetalMesh rlMetalCreateTransientMesh(RLMetalContext handle,const RLMetalVertex *vertices,size_t count,const uint16_t *indices,size_t n)
{
    @autoreleasepool {
        BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
        if(!c||!c.command||!vertices||!count||count>SIZE_MAX/sizeof(*vertices)||n>SIZE_MAX/sizeof(*indices)||(!indices&&n))return NULL;
        for(size_t i=0;i<n;i++)if(indices[i]>=count)return NULL;
        const size_t capacity=8u*1024u*1024u;
        const size_t vb=count*sizeof(*vertices),ib=n*sizeof(*indices);
        BennoMetalStream *stream=nil;
        for(BennoMetalStream *candidate in c.streams)if(candidate.command==c.command){stream=candidate;break;}
        if(!stream){
            for(BennoMetalStream *candidate in c.streams)
                if(!candidate.command||candidate.command.status>=MTLCommandBufferStatusCompleted){stream=candidate;break;}
            if(!stream&&c.streams.count<3){
                stream=[BennoMetalStream new];
                stream.buffer=[c.device newBufferWithLength:capacity options:MTLResourceStorageModeShared];
                if(stream.buffer)[c.streams addObject:stream];else stream=nil;
            }
            if(stream){stream.command=c.command;stream.used=0;}
        }
        size_t vo=stream?MetalSceneStreamOffset(stream.used,vb,capacity):SIZE_MAX;
        size_t io=vo!=SIZE_MAX?MetalSceneStreamOffset(vo+vb,ib,capacity):SIZE_MAX;
        if(vo==SIZE_MAX||io==SIZE_MAX)return rlMetalCreateMesh(handle,vertices,count,indices,n);
        memcpy((uint8_t*)stream.buffer.contents+vo,vertices,vb);
        if(n)memcpy((uint8_t*)stream.buffer.contents+io,indices,ib);
        stream.used=n?io+ib:vo+vb;
        BennoMetalMesh *mesh=[BennoMetalMesh new];
        mesh.vertices=stream.buffer;mesh.vertexOffset=vo;mesh.count=n?n:count;
        if(n){mesh.indices=stream.buffer;mesh.indexOffset=io;}
        return (__bridge_retained void*)mesh;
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
static id<MTLBlitCommandEncoder> UploadEncoder(BennoMetalContext *c)
{
    if(!c||c.command||c.encoder)return nil;
    if(!c.uploads)c.uploads=[c.queue commandBuffer];
    return [c.uploads blitCommandEncoder];
}
bool rlMetalUpdateTextureRegion(RLMetalContext handle,RLMetalTexture texture,unsigned x,unsigned y,unsigned w,unsigned h,const void *rgba)
{
    @autoreleasepool {
        BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
        id<MTLTexture> t=(__bridge id<MTLTexture>)texture;
        if(!c||!t||!rgba||c.command||c.encoder||!w||!h||t.device!=c.device||
           t.pixelFormat!=MTLPixelFormatRGBA8Unorm||x>t.width||y>t.height||w>t.width-x||h>t.height-y||
           t.storageMode==MTLStorageModeMemoryless)return false;
        NSUInteger row=(NSUInteger)w*4,pitch=(row+255)&~(NSUInteger)255;
        id<MTLBuffer> staging=[c.device newBufferWithLength:pitch*h options:MTLResourceStorageModeShared];
        if(!staging)return false;
        for(unsigned y=0;y<h;y++)memcpy((uint8_t*)staging.contents+y*pitch,(const uint8_t*)rgba+y*row,row);
        id<MTLBlitCommandEncoder> blit=UploadEncoder(c);
        if(!blit)return false;
        [blit copyFromBuffer:staging sourceOffset:0 sourceBytesPerRow:pitch sourceBytesPerImage:pitch*h sourceSize:MTLSizeMake(w,h,1)
          toTexture:t destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(x,y,0)];
        if(t.mipmapLevelCount>1)[blit generateMipmapsForTexture:t];
        [blit endEncoding];return true;
    }
}
bool rlMetalUpdateTexture(RLMetalContext handle,RLMetalTexture texture,unsigned w,unsigned h,const void *rgba)
{
    id<MTLTexture> t=(__bridge id<MTLTexture>)texture;
    return t.width==w&&t.height==h&&rlMetalUpdateTextureRegion(handle,texture,0,0,w,h,rgba);
}
RLMetalTexture rlMetalGenerateMipmaps(RLMetalContext handle,RLMetalTexture texture)
{
    @autoreleasepool {
        BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
        id<MTLTexture> src=(__bridge id<MTLTexture>)texture;
        if(!c||!src||c.command||c.encoder||src.device!=c.device||src.textureType!=MTLTextureType2D||
           src.pixelFormat!=MTLPixelFormatRGBA8Unorm||(src.usage&MTLTextureUsageRenderTarget))return NULL;
        MTLTextureDescriptor *d=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:src.pixelFormat width:src.width height:src.height mipmapped:YES];
        d.usage=MTLTextureUsageShaderRead;d.storageMode=MTLStorageModePrivate;
        id<MTLTexture> dst=[c.device newTextureWithDescriptor:d];
        if(!dst)return NULL;
        id<MTLBlitCommandEncoder> blit=UploadEncoder(c);
        if(!blit)return NULL;
        [blit copyFromTexture:src sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0) sourceSize:MTLSizeMake(src.width,src.height,1)
          toTexture:dst destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(0,0,0)];
        [blit generateMipmapsForTexture:dst];[blit endEncoding];
        return (__bridge_retained void*)dst;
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
    RLMetalBlendMode blend=state?state->blend:RL_METAL_BLEND_ALPHA;
    if(blend<RL_METAL_BLEND_ALPHA||blend>RL_METAL_BLEND_PREMULTIPLY)return false;
    unsigned mask=state&&state->colorMaskSet?state->colorMask&15:15;
    id<MTLRenderPipelineState> pipeline=(c.rgbaTarget?c.rgbaPipelines:c.bgraPipelines)[blend];
    if(mask!=15){
        RLMetalBlendMode maskedBlend=mask?blend:RL_METAL_BLEND_OPAQUE;
        NSNumber *key=@((c.rgbaTarget?256:0)+(unsigned)maskedBlend*16+mask);
        pipeline=c.maskedPipelines[key];
        if(!pipeline){
            pipeline=Pipeline(c.device,c.library,c.rgbaTarget?MTLPixelFormatRGBA8Unorm:MTLPixelFormatBGRA8Unorm,maskedBlend,mask);
            if(!pipeline)return false;
            c.maskedPipelines[key]=pipeline;
        }
    }
    [c.encoder setRenderPipelineState:pipeline];
    [c.encoder setFrontFacingWinding:MTLWindingCounterClockwise];
    [c.encoder setCullMode:state&&state->cull==RL_METAL_CULL_BACK?MTLCullModeBack:
        state&&state->cull==RL_METAL_CULL_FRONT?MTLCullModeFront:MTLCullModeNone];
    [c.encoder setTriangleFillMode:state&&state->wireframe?MTLTriangleFillModeLines:MTLTriangleFillModeFill];
    [c.encoder setVertexBuffer:m.vertices offset:m.vertexOffset atIndex:0];
    [c.encoder setVertexBytes:mvp?mvp:identity length:sizeof(identity) atIndex:1];
    [c.encoder setVertexBytes:state?state->tint:white length:sizeof(white) atIndex:2];
    static const RLMetalLighting unlit={0};
    const RLMetalLighting *light=state?&state->lighting:&unlit;
    [c.encoder setVertexBytes:light length:sizeof(*light) atIndex:3];
    [c.encoder setFragmentBytes:light length:sizeof(*light) atIndex:0];
    id<MTLTexture> second=state&&state->secondary?(__bridge id<MTLTexture>)state->secondary:c.white;
    id<MTLTexture> third=state&&state->tertiary?(__bridge id<MTLTexture>)state->tertiary:c.white;
    id<MTLTexture> cube=state&&state->cubemap?(__bridge id<MTLTexture>)state->cubemap:c.whiteCube;
    if(t.textureType!=MTLTextureType2D||second.textureType!=MTLTextureType2D||third.textureType!=MTLTextureType2D||cube.textureType!=MTLTextureTypeCube||t==c.passColor||second==c.passColor||third==c.passColor)return false;
    [c.encoder setFragmentTexture:t atIndex:0];
    [c.encoder setFragmentTexture:second atIndex:1];
    [c.encoder setFragmentTexture:third atIndex:2];
    [c.encoder setFragmentTexture:cube atIndex:3];
    MTLPrimitiveType primitive=lines?MTLPrimitiveTypeLine:MTLPrimitiveTypeTriangle;
    if(m.indices)[c.encoder drawIndexedPrimitives:primitive indexCount:count indexType:MTLIndexTypeUInt16 indexBuffer:m.indices indexBufferOffset:m.indexOffset+first*sizeof(uint16_t)];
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
        if(!c.command)return false;
        rlMetalEndPass(handle);
        if(c.drawable)[c.command presentDrawable:c.drawable];
        [c.command commit];
        if(c.lastSubmitted)c.previousSubmitted=c.lastSubmitted;
        c.lastSubmitted=c.command;
        if(c.renderingOffscreen)c.lastOffscreen=c.command;
        c.drawable=nil; c.command=nil; c.renderingOffscreen=false;return true;
    }
}
void rlMetalAbortFrame(RLMetalContext handle)
{
    @autoreleasepool {
        BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
        if(!c)return;
        rlMetalEndPass(handle);
        for(BennoMetalStream *stream in c.streams)if(stream.command==c.command){stream.command=nil;stream.used=0;}
        c.command=nil;c.drawable=nil;c.renderingOffscreen=false;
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

bool rlMetalReadTexture(RLMetalContext handle,RLMetalTexture texture,void *rgba,size_t capacity)
{
    @autoreleasepool {
        BennoMetalContext *c=(__bridge BennoMetalContext *)handle;
        id<MTLTexture> t=(__bridge id<MTLTexture>)texture;
        if(!c||!t||!rgba||c.command||c.encoder||t.device!=c.device||t.textureType!=MTLTextureType2D||
           t.pixelFormat!=MTLPixelFormatRGBA8Unorm)return false;
        NSUInteger w=t.width,h=t.height,row=w*4,pitch=(row+255)&~(NSUInteger)255;
        if(!w||!h||capacity<row*h)return false;
        if(c.uploads){[c.uploads commit];c.lastUpload=c.uploads;c.uploads=nil;}
        id<MTLBuffer> buffer=[c.device newBufferWithLength:pitch*h options:MTLResourceStorageModeShared];
        if(!buffer)return false;
        id<MTLCommandBuffer> cmd=[c.queue commandBuffer];
        id<MTLBlitCommandEncoder> blit=[cmd blitCommandEncoder];
        if(!blit)return false;
        [blit copyFromTexture:t sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0)
          sourceSize:MTLSizeMake(w,h,1) toBuffer:buffer destinationOffset:0 destinationBytesPerRow:pitch destinationBytesPerImage:pitch*h];
        [blit endEncoding];[cmd commit];[cmd waitUntilCompleted];
        if(cmd.status!=MTLCommandBufferStatusCompleted)return false;
        for(NSUInteger y=0;y<h;y++)memcpy((uint8_t*)rgba+y*row,(uint8_t*)buffer.contents+y*pitch,row);
        return true;
    }
}
