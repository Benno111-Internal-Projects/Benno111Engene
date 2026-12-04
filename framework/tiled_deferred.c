#include "tiled_deferred.h"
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
"    float sun=max(dot(n,normalize(vec3(.5,1.0,.6))),0.0);\n"
"    vec3 lit=a.rgb*(normalData.a<0.75?(.75+.25*sun):(.35+.65*sun));\n"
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
"    }\n"
"    finalColor=vec4(lit,1.0);\n"
"    gl_FragDepth=depth;\n"
"}\n"
"\n";

bool EngineDeferredSupported(void)
{
    int version=rlGetVersion();
    return version==RL_OPENGL_33 || version==RL_OPENGL_43;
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
    if(r->gbuffer.texture.id) rlUnloadTexture(r->gbuffer.texture.id);
    if(r->normal.id) rlUnloadTexture(r->normal.id);
    // raylib owns and releases the attached depth texture with the framebuffer.
    if(r->gbuffer.id) rlUnloadFramebuffer(r->gbuffer.id);
    else if(r->gbuffer.depth.id) rlUnloadTexture(r->gbuffer.depth.id);
    if(r->tileTexture.id) UnloadTexture(r->tileTexture);
    free(r->tiles);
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
static bool Prepare(EngineDeferred *r,int w,int h)
{
    if(r->failed||w<=0||h<=0||w>8192||h>8192) return false;
    if(r->width==w&&r->height==h&&r->gbuffer.id) return true;
    ReleaseBuffers(r);
    if(!r->resolve.id) r->resolve=LoadShaderFromMemory(NULL,resolveFragment);
    if(!IsShaderValid(r->resolve)||r->resolve.id==rlGetShaderIdDefault()) goto fail;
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
    if(!r->tiles) goto fail;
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
    if(!EngineDeferredSupported()||rlGetActiveFramebuffer()!=0||camera.projection!=CAMERA_PERSPECTIVE||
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
    float f=1.0f/tanf(camera.fovy*DEG2RAD*.5f),aspect=(float)r->width/r->height;
    for(int i=0;i<count;++i){
        float radius=lights[i].radius;
        if(!(radius>0)) continue;
        Vector3 p=Vector3Transform(lights[i].position,view);
        float depth=-p.z;
        if(depth+radius<=0) continue;
        int x0=0,y0=0,x1=r->cols-1,y1=r->rows-1;
        if(depth-radius>0.01f){
            float left=1e20f,right=-1e20f,bottom=1e20f,top=-1e20f;
            for(int z=-1;z<=1;z+=2)for(int y=-1;y<=1;y+=2)for(int x=-1;x<=1;x+=2){
                float d=depth+z*radius;
                float px=(p.x+x*radius)*f/(d*aspect),py=(p.y+y*radius)*f/d;
                left=fminf(left,px);right=fmaxf(right,px);bottom=fminf(bottom,py);top=fmaxf(top,py);
            }
            if(right<-1||left>1||top<-1||bottom>1)continue;
            x0=(int)(Clamp(left*.5f+.5f,0,1)*r->width/16);
            x1=(int)(Clamp(right*.5f+.5f,0,1)*r->width/16);
            y0=(int)(Clamp(bottom*.5f+.5f,0,1)*r->height/16);
            y1=(int)(Clamp(top*.5f+.5f,0,1)*r->height/16);
            if(x1>=r->cols)x1=r->cols-1;if(y1>=r->rows)y1=r->rows-1;
        }
        for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){
            unsigned char *tile=r->tiles+((size_t)y*r->cols+x)*ENGINE_TILE_LIGHTS;
            for(int j=0;j<ENGINE_TILE_LIGHTS;++j)if(!tile[j]){tile[j]=(unsigned char)(i+1);break;}
        }
    }
    UpdateTexture(r->tileTexture,r->tiles);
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
    SetShaderValueMatrix(s,GetShaderLocation(s,"inverseViewProjection"),r->inverseViewProjection);
    SetShaderValue(s,GetShaderLocation(s,"bufferSize"),&size,SHADER_UNIFORM_VEC2);
    SetShaderValueV(s,GetShaderLocation(s,"lightPositions[0]"),positions,SHADER_UNIFORM_VEC4,ENGINE_DEFERRED_LIGHTS);
    SetShaderValueV(s,GetShaderLocation(s,"lightColors[0]"),colors,SHADER_UNIFORM_VEC4,ENGINE_DEFERRED_LIGHTS);
    SetShaderValueTexture(s,GetShaderLocation(s,"normalBuffer"),r->normal);
    SetShaderValueTexture(s,GetShaderLocation(s,"depthBuffer"),r->gbuffer.depth);
    SetShaderValueTexture(s,GetShaderLocation(s,"tileBuffer"),r->tileTexture);
    rlEnableDepthTest();rlEnableDepthMask();
    DrawTexturePro(r->gbuffer.texture,(Rectangle){0,0,(float)r->width,-(float)r->height},
                   (Rectangle){0,0,(float)GetScreenWidth(),(float)GetScreenHeight()},(Vector2){0},0,WHITE);
    rlDrawRenderBatchActive();
    rlDisableDepthTest();
    EndShaderMode();
}
