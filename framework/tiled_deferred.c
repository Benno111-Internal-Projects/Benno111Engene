#if defined(RENDER_FRAMEWORK_IOS)
#include "rl_metal_scene.h"
#endif
#include "tiled_deferred.h"
#include "tiled_light_grid.h"
#include "editor_view.h"
#if defined(RENDER_FRAMEWORK_IOS)
#include <OpenGLES/ES2/gl.h>
#elif defined(RENDER_FRAMEWORK_MOBILE)
#include <GLES2/gl2.h>
#endif
#include "raymath.h"
#include "rlgl.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

static const char *resolveFragment =
"#version 330\n"
"uniform sampler2D texture0;\n"
"uniform sampler2D normalBuffer;\n"
"uniform sampler2D depthBuffer;\n"
"uniform sampler2D tileBuffer;\n"
"uniform mat4 inverseViewProjection;\n"
"uniform vec2 bufferSize;\n"
"uniform int globalEnabled;\n"
"uniform vec3 globalDirection;\n"
"uniform vec3 globalAmbient;\n"
"uniform vec3 globalDirect;\n"
"uniform vec4 lightPositions[32];\n"
"uniform vec4 lightColors[32];\n"
"out vec4 finalColor;\n"
"void main(){\n"
"    ivec2 pixel=ivec2(gl_FragCoord.xy);\n"
"    vec4 a=texelFetch(texture0,pixel,0);\n"
"    if(a.a<0.5) discard;\n"
"    vec4 normalData=texelFetch(normalBuffer,pixel,0);\n"
"    vec3 n=normalize(normalData.rgb*2.0-1.0);\n"
"    float depth=texelFetch(depthBuffer,pixel,0).r;\n"
"    vec2 ndc=(gl_FragCoord.xy/bufferSize)*2.0-1.0;\n"
"    vec4 w=inverseViewProjection*vec4(ndc,depth*2.0-1.0,1.0);\n"
"    vec3 pos=w.xyz/w.w;\n"
"    float sun=max(dot(n,globalEnabled!=0?globalDirection:normalize(vec3(.5,1.0,.6))),0.0);\n"
"    vec3 lit=a.rgb*(globalEnabled!=0?globalAmbient+globalDirect*sun:vec3(normalData.a<0.75?(.75+.25*sun):(.35+.65*sun)));\n"
"    ivec2 tile=pixel/16;\n"
"    for(int group=0;group<2;++group){\n"
"        ivec4 ids=ivec4(texelFetch(tileBuffer,ivec2(tile.x*2+group,tile.y),0)*255.0+0.5);\n"
"        for(int j=0;j<4;++j){\n"
"            int id=ids[j]-1;\n"
"            if(id<0) break;\n"
"            vec3 delta=lightPositions[id].xyz-pos;\n"
"            float radius=lightPositions[id].w,distance=length(delta);\n"
"            float falloff=max(0.0,1.0-distance/radius);\n"
"            float diffuse=max(0.0,dot(n,delta/max(distance,.001)));\n"
"            lit+=a.rgb*lightColors[id].rgb*lightColors[id].a*falloff*falloff*(.15+.85*diffuse);\n"
"        }\n"
"        if(ids.w==0) break;\n"
"    }\n"
"    finalColor=vec4(lit,1.0);\n"
"    gl_FragDepth=depth;\n"
"}\n"
"\n";

static bool DesktopDeferredSupported(void)
{
    int version=rlGetVersion();
    return version==RL_OPENGL_33 || version==RL_OPENGL_43;
}
bool EngineDeferredSupported(void)
{
#if defined(RENDER_FRAMEWORK_IOS)
    if(rlMetalSceneActive())return false;
#endif
    if(DesktopDeferredSupported()) return true;
#if defined(RENDER_FRAMEWORK_MOBILE)
    if(rlGetVersion()==RL_OPENGL_ES_20 || rlGetVersion()==RL_OPENGL_ES_30) {
        GLint range[2]={0},precision=0,uniforms=0,units=0;
        glGetShaderPrecisionFormat(GL_FRAGMENT_SHADER,GL_HIGH_FLOAT,range,&precision);
        glGetIntegerv(GL_MAX_FRAGMENT_UNIFORM_VECTORS,&uniforms);
        glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS,&units);
        return precision>=16 && uniforms>=36 && units>=3;
    }
#endif
    return false;
}
void EngineDeferredGeometry(Shader shader,bool enabled)
{
    if (!EngineDeferredSupported() || !IsShaderValid(shader)) return;
    int value=enabled?1:0;
    int loc=GetShaderLocation(shader,"deferredGeometry");
    if(loc>=0) SetShaderValue(shader,loc,&value,SHADER_UNIFORM_INT);
}
static void ReleaseBuffers(EngineDeferred *r)
{
    if(r->mobile) {
        EngineUnloadRenderTarget(&r->gbuffer);
        EngineUnloadRenderTarget(&r->mobileNormal);
    } else {
        if(r->gbuffer.texture.id) rlUnloadTexture(r->gbuffer.texture.id);
        if(r->normal.id) rlUnloadTexture(r->normal.id);
        // raylib releases the attached depth texture with the framebuffer.
        if(r->gbuffer.id) rlUnloadFramebuffer(r->gbuffer.id);
        else if(r->gbuffer.depth.id) rlUnloadTexture(r->gbuffer.depth.id);
    }
    if(r->tileTexture.id) UnloadTexture(r->tileTexture);
    free(r->tiles);
    free(r->uploadedTiles);
    r->uploadedTiles=NULL;
    r->tiles=NULL;r->gbuffer=(RenderTexture2D){0};r->normal=(Texture2D){0};r->tileTexture=(Texture2D){0};
    r->width=r->height=0;
}
void EngineDeferredClose(EngineDeferred *r)
{
    ReleaseBuffers(r);
    if(IsShaderValid(r->resolve)&&r->resolve.id!=rlGetShaderIdDefault()) UnloadShader(r->resolve);
    *r=(EngineDeferred){0};
}
static Texture2D BufferTexture(int w,int h,const void *data)
{
    return (Texture2D){rlLoadTexture(data,w,h,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8,1),w,h,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
}
// Uniform locations belong to the linked program, not the framebuffer size.
static void CacheResolveLocations(EngineDeferred *r)
{
    r->resolveLoc.bufferSize=GetShaderLocation(r->resolve,"bufferSize");
    r->resolveLoc.globalEnabled=GetShaderLocation(r->resolve,"globalEnabled");
    r->resolveLoc.globalDirection=GetShaderLocation(r->resolve,"globalDirection");
    r->resolveLoc.globalAmbient=GetShaderLocation(r->resolve,"globalAmbient");
    r->resolveLoc.globalDirect=GetShaderLocation(r->resolve,"globalDirect");
    r->resolveLoc.lightPositions=GetShaderLocation(r->resolve,"lightPositions[0]");
    r->resolveLoc.lightColors=GetShaderLocation(r->resolve,"lightColors[0]");
    r->resolveLoc.normalBuffer=GetShaderLocation(r->resolve,"normalBuffer");
    r->resolveLoc.tileBuffer=GetShaderLocation(r->resolve,"tileBuffer");
    if(r->mobile){
        r->resolveLoc.tileSize=GetShaderLocation(r->resolve,"tileSize");
        r->resolveLoc.cameraPosition=GetShaderLocation(r->resolve,"cameraPosition");
        r->resolveLoc.cameraForward=GetShaderLocation(r->resolve,"cameraForward");
        r->resolveLoc.cameraRight=GetShaderLocation(r->resolve,"cameraRight");
        r->resolveLoc.cameraUp=GetShaderLocation(r->resolve,"cameraUp");
        r->resolveLoc.rayScale=GetShaderLocation(r->resolve,"rayScale");
        r->resolveLoc.farPlane=GetShaderLocation(r->resolve,"farPlane");
    }else{
        r->resolveLoc.inverseViewProjection=GetShaderLocation(r->resolve,"inverseViewProjection");
        r->resolveLoc.depthBuffer=GetShaderLocation(r->resolve,"depthBuffer");
    }
}
static void UploadGlobalLight(EngineDeferred *r)
{
    int enabled=r->globalLight.enabled?1:0;
    SetShaderValue(r->resolve,r->resolveLoc.globalEnabled,&enabled,SHADER_UNIFORM_INT);
    if(enabled){
        Vector3 direction=Vector3Normalize(r->globalLight.direction);
        SetShaderValue(r->resolve,r->resolveLoc.globalDirection,&direction,SHADER_UNIFORM_VEC3);
        SetShaderValue(r->resolve,r->resolveLoc.globalAmbient,&r->globalLight.ambient,SHADER_UNIFORM_VEC3);
        SetShaderValue(r->resolve,r->resolveLoc.globalDirect,&r->globalLight.direct,SHADER_UNIFORM_VEC3);
    }
}
static bool Prepare(EngineDeferred *r,int w,int h)
{
    if(r->failed||w<=0||h<=0||w>8192||h>8192) return false;
    if(r->width==w&&r->height==h&&r->gbuffer.id) return true;
    ReleaseBuffers(r);
    bool newResolve=!r->resolve.id;
    if(newResolve) r->resolve=LoadShaderFromMemory(NULL,resolveFragment);
    if(!IsShaderValid(r->resolve)||r->resolve.id==rlGetShaderIdDefault()) goto fail;
    if(newResolve)CacheResolveLocations(r);
    r->gbuffer.id=rlLoadFramebuffer();
    r->gbuffer.texture=BufferTexture(w,h,NULL);
    r->normal=BufferTexture(w,h,NULL);
    if(!r->gbuffer.id||!r->gbuffer.texture.id||!r->normal.id) goto fail;
    r->gbuffer.depth=(Texture2D){.id=rlLoadTextureDepth(w,h,false),.width=w,.height=h,.mipmaps=1};
    if(!r->gbuffer.depth.id) goto fail;
    rlFramebufferAttach(r->gbuffer.id,r->gbuffer.depth.id,RL_ATTACHMENT_DEPTH,RL_ATTACHMENT_TEXTURE2D,0);
    rlFramebufferAttach(r->gbuffer.id,r->gbuffer.texture.id,RL_ATTACHMENT_COLOR_CHANNEL0,RL_ATTACHMENT_TEXTURE2D,0);
    rlFramebufferAttach(r->gbuffer.id,r->normal.id,RL_ATTACHMENT_COLOR_CHANNEL1,RL_ATTACHMENT_TEXTURE2D,0);
    if(!rlFramebufferComplete(r->gbuffer.id)) goto fail;
    r->cols=(w+15)/16;r->rows=(h+15)/16;
    r->tiles=calloc((size_t)r->cols*r->rows,ENGINE_TILE_LIGHTS);
    r->uploadedTiles=calloc((size_t)r->cols*r->rows,ENGINE_TILE_LIGHTS);
    if(!r->tiles||!r->uploadedTiles) goto fail;
    r->tileTexture=BufferTexture(r->cols*2,r->rows,r->tiles);
    if(!r->tileTexture.id) goto fail;
    r->width=w;r->height=h;
    return true;
fail:
    EngineDeferredClose(r);r->failed=true;
    TraceLog(LOG_WARNING,"Tiled deferred unavailable; using forward rendering");
    return false;
}
bool EngineDeferredBegin(EngineDeferred *r,Camera3D camera)
{
    if(!DesktopDeferredSupported()||rlGetActiveFramebuffer()!=0||camera.projection!=CAMERA_PERSPECTIVE||
       !Prepare(r,GetRenderWidth(),GetRenderHeight())) return false;
    BeginTextureMode(r->gbuffer);
    rlActiveDrawBuffers(2);
    ClearBackground((Color){0,0,0,0});
    rlDisableColorBlend();
    BeginMode3D(camera);
    r->inverseViewProjection=MatrixInvert(MatrixMultiply(rlGetMatrixModelview(),rlGetMatrixProjection()));
    r->active=true;
    return true;
}
static void BinLights(EngineDeferred *r,Camera3D camera,const EnginePointLight *lights,int count)
{
    memset(r->tiles,0,(size_t)r->cols*r->rows*ENGINE_TILE_LIGHTS);
    Matrix view=MatrixLookAt(camera.position,camera.target,camera.up);
    float focal=1.0f/tanf(camera.fovy*DEG2RAD*.5f);
    for(int i=0;i<count;++i){
        Vector3 p=Vector3Transform(lights[i].position,view);
        EngineBinViewLight(r->tiles,r->width,r->height,p.x,p.y,-p.z,lights[i].radius,focal,i+1);
    }
    size_t bytes=(size_t)r->cols*r->rows*ENGINE_TILE_LIGHTS;
    if(EngineCommitTileGrid(&r->tiles,&r->uploadedTiles,bytes))
        UpdateTexture(r->tileTexture,r->uploadedTiles);
}
void EngineDeferredEnd(EngineDeferred *r,Camera3D camera,const EnginePointLight *lights,int count)
{
    if(!r->active)return;
    EndMode3D();
    EndTextureMode();
    r->active=false;
    rlEnableColorBlend();
    if(count<0||!lights)count=0;
    if(count>ENGINE_DEFERRED_LIGHTS)count=ENGINE_DEFERRED_LIGHTS;
    BinLights(r,camera,lights,count);
    Vector4 positions[ENGINE_DEFERRED_LIGHTS]={{0}},colors[ENGINE_DEFERRED_LIGHTS]={{0}};
    for(int i=0;i<count;++i){
        positions[i]=(Vector4){lights[i].position.x,lights[i].position.y,lights[i].position.z,lights[i].radius};
        colors[i]=(Vector4){lights[i].color.x,lights[i].color.y,lights[i].color.z,lights[i].intensity};
    }
    Shader s=r->resolve;
    Vector2 size={(float)r->width,(float)r->height};
    BeginShaderMode(s);
    UploadGlobalLight(r);
    SetShaderValueMatrix(s,r->resolveLoc.inverseViewProjection,r->inverseViewProjection);
    SetShaderValue(s,r->resolveLoc.bufferSize,&size,SHADER_UNIFORM_VEC2);
    SetShaderValueV(s,r->resolveLoc.lightPositions,positions,SHADER_UNIFORM_VEC4,ENGINE_DEFERRED_LIGHTS);
    SetShaderValueV(s,r->resolveLoc.lightColors,colors,SHADER_UNIFORM_VEC4,ENGINE_DEFERRED_LIGHTS);
    SetShaderValueTexture(s,r->resolveLoc.normalBuffer,r->normal);
    SetShaderValueTexture(s,r->resolveLoc.depthBuffer,r->gbuffer.depth);
    SetShaderValueTexture(s,r->resolveLoc.tileBuffer,r->tileTexture);
    rlEnableDepthTest();rlEnableDepthMask();
    DrawTexturePro(r->gbuffer.texture,(Rectangle){0,0,(float)r->width,-(float)r->height},
                   (Rectangle){0,0,(float)GetScreenWidth(),(float)GetScreenHeight()},(Vector2){0},0,WHITE);
    rlDrawRenderBatchActive();
    rlDisableDepthTest();
    EndShaderMode();
}

static void SetGeometryPass(const Shader *shaders,int count,int mode,float farPlane)
{
    for(int i=0;i<count;++i) {
        int loc=GetShaderLocation(shaders[i],"deferredGeometry");
        if(loc>=0) SetShaderValue(shaders[i],loc,&mode,SHADER_UNIFORM_INT);
        if(mode!=0) {
            loc=GetShaderLocation(shaders[i],"deferredFar");
            if(loc>=0) SetShaderValue(shaders[i],loc,&farPlane,SHADER_UNIFORM_FLOAT);
        }
    }
}
#if defined(RENDER_FRAMEWORK_MOBILE)
enum { MOBILE_DEFERRED_LIGHTS=8 };
static const char *mobileVertex =
"#version 100\n"
"precision highp float;\n"
"attribute vec3 vertexPosition;\n"
"attribute vec2 vertexTexCoord;\n"
"uniform mat4 mvp;\n"
"varying highp vec2 deferredUv;\n"
"void main(){deferredUv=vertexTexCoord;gl_Position=mvp*vec4(vertexPosition,1.0);}\n";
static const char *mobileFragment =
"#version 100\n"
"precision highp float;\n"
"varying highp vec2 deferredUv;\n"
"uniform sampler2D texture0;\n"
"uniform sampler2D normalBuffer;\n"
"uniform sampler2D tileBuffer;\n"
"uniform vec2 bufferSize;\n"
"uniform int globalEnabled;\n"
"uniform vec3 globalDirection;\n"
"uniform vec3 globalAmbient;\n"
"uniform vec3 globalDirect;\n"
"uniform vec2 tileSize;\n"
"uniform vec3 cameraPosition;\n"
"uniform vec3 cameraForward;\n"
"uniform vec3 cameraRight;\n"
"uniform vec3 cameraUp;\n"
"uniform vec2 rayScale;\n"
"uniform float farPlane;\n"
"uniform vec4 lightPositions[8];\n"
"uniform vec4 lightColors[8];\n"
"vec3 decodeNormal(vec2 e){\n"
"    vec2 p=e*2.0-1.0;\n"
"    vec3 n=vec3(p,1.0-abs(p.x)-abs(p.y));\n"
"    if(n.z<0.0)n.xy=(1.0-abs(n.yx))*(step(vec2(0.0),n.xy)*2.0-1.0);\n"
"    return normalize(n);\n"
"}\n"
"void main(){\n"
"    vec2 pixel=min(floor(deferredUv*bufferSize),bufferSize-1.0);\n"
"    vec2 uv=(pixel+0.5)/bufferSize;\n"
"    vec4 a=texture2D(texture0,uv);\n"
"    if(a.a<0.5)discard;\n"
"    vec4 packedData=texture2D(normalBuffer,uv);\n"
"    vec3 n=decodeNormal(packedData.rg);\n"
"    vec2 bytes=floor(packedData.ba*255.0+0.5);\n"
"    float depth=(bytes.x*256.0+bytes.y)*farPlane/65535.0;\n"
"    vec2 ndc=uv*2.0-1.0;\n"
"    vec3 pos=cameraPosition+depth*(cameraForward+cameraRight*ndc.x*rayScale.x+cameraUp*ndc.y*rayScale.y);\n"
"    float sun=max(dot(n,globalEnabled!=0?globalDirection:normalize(vec3(.5,1.0,.6))),0.0);\n"
"    vec3 lit=a.rgb*(globalEnabled!=0?globalAmbient+globalDirect*sun:vec3(.58,.65,.73)+sun*vec3(.24,.20,.15));\n"
"    vec2 tile=floor(pixel/16.0);\n"
"    vec4 ids0=floor(texture2D(tileBuffer,(vec2(tile.x*2.0,tile.y)+0.5)/tileSize)*255.0+0.5);\n"
"    vec4 ids1=floor(texture2D(tileBuffer,(vec2(tile.x*2.0+1.0,tile.y)+0.5)/tileSize)*255.0+0.5);\n"
"    // Constant-bounded loop keeps uniform-array indexing valid on GLSL ES 100.\n"
"    for(int i=0;i<8;i++){\n"
"        vec4 id=vec4(float(i+1));\n"
"        if(any(equal(ids0,id))||any(equal(ids1,id))){\n"
"            vec3 delta=lightPositions[i].xyz-pos;\n"
"            float distance=length(delta);\n"
"            float falloff=max(0.0,1.0-distance/max(.001,lightPositions[i].w));\n"
"            float diffuse=max(0.0,dot(n,delta/max(distance,.001)));\n"
"            lit+=a.rgb*lightColors[i].rgb*lightColors[i].a*falloff*falloff*(.15+.85*diffuse);\n"
"        }\n"
"    }\n"
"    gl_FragColor=vec4(lit,1.0);\n"
"}\n";
static bool PrepareMobile(EngineDeferred *r,int w,int h)
{
    if(r->failed||w<=0||h<=0||w>8192||h>8192)return false;
    if(r->mobile&&r->width==w&&r->height==h&&r->gbuffer.id&&r->mobileNormal.id)return true;
    ReleaseBuffers(r);
    r->mobile=true;
    bool newResolve=!r->resolve.id;
    if(newResolve)r->resolve=LoadShaderFromMemory(mobileVertex,mobileFragment);
    if(!IsShaderValid(r->resolve)||r->resolve.id==rlGetShaderIdDefault())goto fail;
    if(newResolve)CacheResolveLocations(r);
    r->gbuffer=EngineLoadRenderTarget(w,h);
    r->mobileNormal=EngineLoadRenderTarget(w,h);
    if(!IsRenderTextureValid(r->gbuffer)||!IsRenderTextureValid(r->mobileNormal))goto fail;
    SetTextureFilter(r->gbuffer.texture,TEXTURE_FILTER_POINT);
    SetTextureFilter(r->mobileNormal.texture,TEXTURE_FILTER_POINT);
    r->cols=(w+15)/16;r->rows=(h+15)/16;
    r->tiles=calloc((size_t)r->cols*r->rows,ENGINE_TILE_LIGHTS);
    r->uploadedTiles=calloc((size_t)r->cols*r->rows,ENGINE_TILE_LIGHTS);
    if(!r->tiles||!r->uploadedTiles)goto fail;
    r->tileTexture=BufferTexture(r->cols*2,r->rows,r->tiles);
    if(!r->tileTexture.id)goto fail;
    SetTextureFilter(r->tileTexture,TEXTURE_FILTER_POINT);
    r->width=w;r->height=h;
    return true;
fail:
    EngineDeferredClose(r);r->failed=true;
    TraceLog(LOG_WARNING,"Mobile tiled deferred unavailable; using forward rendering");
    return false;
}
static void MobileGeometry(EngineDeferred *r,RenderTexture2D target,Camera3D camera,
                           const Shader *shaders,int shaderCount,int mode,float farPlane,
                           EngineDeferredDrawOpaque draw,void *user)
{
    EngineRenderPass pass;
    (void)r;
    EngineBeginRenderTarget(&pass,target);
    // Hardware dithering can corrupt the low byte of packed depth.
    GLboolean dither=glIsEnabled(GL_DITHER);
    glDisable(GL_DITHER);
    ClearBackground((Color){0,0,0,0});
    rlDisableColorBlend();
    BeginMode3D(camera);
    SetGeometryPass(shaders,shaderCount,mode,farPlane);
    draw(user);
    rlDrawRenderBatchActive();
    SetGeometryPass(shaders,shaderCount,0,farPlane);
    EndMode3D();
    EngineEndRenderTarget(&pass);
    if(dither)glEnable(GL_DITHER);
    rlEnableColorBlend();
}
static void MobileResolve(EngineDeferred *r,Camera3D camera,const EnginePointLight *lights,int count,float farPlane)
{
    if(count>MOBILE_DEFERRED_LIGHTS)count=MOBILE_DEFERRED_LIGHTS;
    BinLights(r,camera,lights,count);
    Vector4 positions[MOBILE_DEFERRED_LIGHTS]={{0}},colors[MOBILE_DEFERRED_LIGHTS]={{0}};
    for(int i=0;i<count;++i){
        positions[i]=(Vector4){lights[i].position.x,lights[i].position.y,lights[i].position.z,lights[i].radius};
        colors[i]=(Vector4){lights[i].color.x,lights[i].color.y,lights[i].color.z,lights[i].intensity};
    }
    Vector3 forward=Vector3Normalize(Vector3Subtract(camera.target,camera.position));
    Vector3 right=Vector3Normalize(Vector3CrossProduct(forward,camera.up));
    Vector3 up=Vector3CrossProduct(right,forward);
    float tangent=tanf(camera.fovy*DEG2RAD*.5f);
    Vector2 size={(float)r->width,(float)r->height},tileSize={(float)r->cols*2,(float)r->rows};
    Vector2 rayScale={tangent*size.x/size.y,tangent};
    Shader s=r->resolve;
    BeginShaderMode(s);
    UploadGlobalLight(r);
    SetShaderValue(s,r->resolveLoc.bufferSize,&size,SHADER_UNIFORM_VEC2);
    SetShaderValue(s,r->resolveLoc.tileSize,&tileSize,SHADER_UNIFORM_VEC2);
    SetShaderValue(s,r->resolveLoc.cameraPosition,&camera.position,SHADER_UNIFORM_VEC3);
    SetShaderValue(s,r->resolveLoc.cameraForward,&forward,SHADER_UNIFORM_VEC3);
    SetShaderValue(s,r->resolveLoc.cameraRight,&right,SHADER_UNIFORM_VEC3);
    SetShaderValue(s,r->resolveLoc.cameraUp,&up,SHADER_UNIFORM_VEC3);
    SetShaderValue(s,r->resolveLoc.rayScale,&rayScale,SHADER_UNIFORM_VEC2);
    SetShaderValue(s,r->resolveLoc.farPlane,&farPlane,SHADER_UNIFORM_FLOAT);
    SetShaderValueV(s,r->resolveLoc.lightPositions,positions,SHADER_UNIFORM_VEC4,MOBILE_DEFERRED_LIGHTS);
    SetShaderValueV(s,r->resolveLoc.lightColors,colors,SHADER_UNIFORM_VEC4,MOBILE_DEFERRED_LIGHTS);
    SetShaderValueTexture(s,r->resolveLoc.normalBuffer,r->mobileNormal.texture);
    SetShaderValueTexture(s,r->resolveLoc.tileBuffer,r->tileTexture);
    rlDisableDepthTest();
    DrawTexturePro(r->gbuffer.texture,(Rectangle){0,0,size.x,-size.y},
                   (Rectangle){0,0,(float)GetScreenWidth(),(float)GetScreenHeight()},(Vector2){0},0,WHITE);
    rlDrawRenderBatchActive();
    EndShaderMode();
}
#endif

bool EngineDeferredRender(EngineDeferred *r,Camera3D camera,const EnginePointLight *lights,int count,
                          const Shader *shaders,int shaderCount,EngineDeferredDrawOpaque draw,void *user)
{
    if(!r||!draw||!shaders||shaderCount<=0||camera.projection!=CAMERA_PERSPECTIVE||
       !EngineDeferredSupported()||r->failed)return false;
    for(int i=0;i<shaderCount;++i)
        if(!IsShaderValid(shaders[i])||GetShaderLocation(shaders[i],"deferredGeometry")<0)return false;
    if(!lights||count<0)count=0;
    float farPlane=(float)rlGetCullDistanceFar();
    if(!(farPlane>0))return false;
    if(DesktopDeferredSupported()){
        if(!EngineDeferredBegin(r,camera))return false;
        SetGeometryPass(shaders,shaderCount,1,farPlane);
        draw(user);
        rlDrawRenderBatchActive();
        SetGeometryPass(shaders,shaderCount,0,farPlane);
        EngineDeferredEnd(r,camera,lights,count);
        return true;
    }
#if defined(RENDER_FRAMEWORK_MOBILE)
    // The iOS drawable is a nonzero native framebuffer; capture/restore it via
    // the engine render-target API instead of assuming framebuffer zero.
    GLint viewport[4]={0};
    glGetIntegerv(GL_VIEWPORT,viewport);
    if(!PrepareMobile(r,viewport[2],viewport[3]))return false;
    MobileGeometry(r,r->gbuffer,camera,shaders,shaderCount,1,farPlane,draw,user);
    MobileGeometry(r,r->mobileNormal,camera,shaders,shaderCount,2,farPlane,draw,user);
    MobileResolve(r,camera,lights,count,farPlane);
    // GLES2 does not guarantee fragment-depth output or depth blits. Replay
    // opaque geometry with color writes disabled to restore native depth.
    BeginMode3D(camera);
    rlDrawRenderBatchActive();
    GLboolean previousMask[4];
    glGetBooleanv(GL_COLOR_WRITEMASK,previousMask);
    glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
    SetGeometryPass(shaders,shaderCount,3,farPlane);
    draw(user);
    rlDrawRenderBatchActive();
    SetGeometryPass(shaders,shaderCount,0,farPlane);
    glColorMask(previousMask[0],previousMask[1],previousMask[2],previousMask[3]);
    EndMode3D();
    return true;
#else
    return false;
#endif
}
