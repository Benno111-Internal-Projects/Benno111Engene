// Experimental raylib 5.5 API implementation. No GL calls or GL context.
#include "raylib_metal_api.h"
#include "rlgl.h"
#define RAYMATH_STATIC_INLINE
#include "raymath.h"
#include "rl_metal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef BENNO_RLMETAL_SDL
#include <SDL.h>
#include <SDL_metal.h>
#endif

enum { MAX_TEXTURES=1024, BATCH=6144, STACK=32 };
static struct {
    RLMetalContext context;
    RLMetalTexture textures[MAX_TEXTURES];
    RLMetalVertex batch[BATCH], primitive[4], vertex;
    size_t count, pending;
    int mode, matrixMode, width, height, renderWidth, renderHeight;
    Matrix projection, modelview, stack[2][STACK];
    int stackSize[2];
    unsigned texture;
    bool depth, frame, started, ok, closed, headless;
    Color clear;
#ifdef BENNO_RLMETAL_SDL
    SDL_Window *window;
    Uint64 clock;
    double target, elapsed, delta;
#endif
} S;

static void Fail(const char *reason)
{
    if(S.ok) fprintf(stderr,"Metal raylib: %s\n",reason);
    S.ok=false;
}
static void Setup2D(void)
{
    S.projection=MatrixOrtho(0,S.width,S.height,0,-1,1);
    S.modelview=MatrixIdentity(); S.depth=false; S.matrixMode=RL_MODELVIEW;
}
static bool Init(int w,int h)
{
    if(S.context||w<=0||h<=0)return false;
    memset(&S,0,sizeof(S));
    S.context=rlMetalCreate();
    if(!S.context)return false;
    S.width=S.renderWidth=w; S.height=S.renderHeight=h;
    S.ok=true; S.texture=1;
    S.vertex.color[0]=S.vertex.color[1]=S.vertex.color[2]=S.vertex.color[3]=1;
    Setup2D();
    return true;
}
bool MetalRaylibInitOffscreen(int w,int h){if(!Init(w,h))return false;S.headless=true;return true;}
bool MetalRaylibFrameOK(void){return S.ok;}
bool MetalRaylibReadPixels(void *p,size_t n){return S.headless&&!S.frame&&S.ok&&rlMetalReadPixels(S.context,p,n);}
void InitWindow(int w,int h,const char *title)
{
#ifdef BENNO_RLMETAL_SDL
    if(S.context)return;
    if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_EVENTS|SDL_INIT_TIMER)!=0)return;
    if(w<=0||h<=0){SDL_DisplayMode dm;if(SDL_GetCurrentDisplayMode(0,&dm)!=0){SDL_Quit();return;}w=dm.w;h=dm.h;}
    SDL_Window *win=SDL_CreateWindow(title,SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,w,h,SDL_WINDOW_METAL|SDL_WINDOW_ALLOW_HIGHDPI|SDL_WINDOW_RESIZABLE);
    if(!win){SDL_Quit();return;}
    if(!Init(w,h)){SDL_DestroyWindow(win);SDL_Quit();return;}
    S.window=win;
    if(!rlMetalAttachWindow(S.context,win)){CloseWindow();return;}
    S.clock=SDL_GetPerformanceCounter();
#else
    (void)title;MetalRaylibInitOffscreen(w,h);
#endif
}
void CloseWindow(void)
{
    if(!S.context)return;
    if(S.frame)EndDrawing();
    for(unsigned i=2;i<MAX_TEXTURES;i++)if(S.textures[i])rlMetalDestroyTexture(S.textures[i]);
    rlMetalDestroy(S.context);
#ifdef BENNO_RLMETAL_SDL
    if(S.window){SDL_DestroyWindow(S.window);SDL_Quit();}
#endif
    memset(&S,0,sizeof(S));
}
bool IsWindowReady(void){return S.context!=NULL;}
bool WindowShouldClose(void){return !S.context||S.closed||!S.ok;}
int GetScreenWidth(void){return S.width;}
int GetScreenHeight(void){return S.height;}
int GetRenderWidth(void){return S.renderWidth;}
int GetRenderHeight(void){return S.renderHeight;}
void SetTargetFPS(int fps){
#ifdef BENNO_RLMETAL_SDL
    S.target=fps>0?1.0/fps:0;
#else
    (void)fps;
#endif
}
float GetFrameTime(void){
#ifdef BENNO_RLMETAL_SDL
    return (float)S.delta;
#else
    return 0;
#endif
}
double GetTime(void){
#ifdef BENNO_RLMETAL_SDL
    return S.elapsed;
#else
    return 0;
#endif
}
void BeginDrawing(void)
{
    if(!S.context||S.frame){Fail("invalid BeginDrawing");return;}
#ifdef BENNO_RLMETAL_SDL
    if(S.window){
        int w=0,h=0,rw=0,rh=0;
        SDL_GetWindowSize(S.window,&w,&h); SDL_Metal_GetDrawableSize(S.window,&rw,&rh);
        if(w>0&&h>0&&rw>0&&rh>0){S.width=w;S.height=h;S.renderWidth=rw;S.renderHeight=rh;}
    }
#endif
    S.frame=true; S.started=false; S.clear=BLACK; S.count=S.pending=0; S.mode=0;
    S.stackSize[0]=S.stackSize[1]=0; Setup2D();
}
static bool Start(void)
{
    if(!S.frame||!S.ok)return false;
    if(S.started)return true;
    float c[]={S.clear.r/255.f,S.clear.g/255.f,S.clear.b/255.f,S.clear.a/255.f};
    S.started=S.headless?rlMetalBeginOffscreen(S.context,S.renderWidth,S.renderHeight,c):rlMetalBeginFrame(S.context,c);
    if(!S.started)Fail("unable to acquire Metal render pass");
    return S.started;
}
void ClearBackground(Color c)
{
    if(!S.frame||S.started||S.count||S.pending){Fail("ClearBackground must precede draws in this backend");return;}
    S.clear=c;
}
static void Submit(void)
{
    if(!S.count)return;
    if(Start()){
        RLMetalMesh mesh=rlMetalCreateMesh(S.context,S.batch,S.count,NULL,0);
        Matrix m=MatrixMultiply(S.modelview,S.projection);
        float16 packed=MatrixToFloatV(m);
        RLMetalTexture t=S.texture>1?S.textures[S.texture]:NULL;
        if(!mesh||!rlMetalDraw(S.context,mesh,t,0,S.count,packed.v,S.depth))Fail("batch submission failed");
        if(mesh)rlMetalDestroyMesh(mesh);
    }
    S.count=0;
}
static void Flush(void)
{
    if(S.pending){Fail("incomplete primitive");S.pending=0;}
    Submit();
}
void EndDrawing(void)
{
    if(!S.frame){Fail("EndDrawing without BeginDrawing");return;}
    Flush();
    if(Start()&&!rlMetalEndFrame(S.context))Fail("end frame failed");
    else if(S.started&&!S.ok)rlMetalEndFrame(S.context);
    S.frame=false; S.started=false; S.mode=0;
#ifdef BENNO_RLMETAL_SDL
    if(S.window){
        SDL_Event e;while(SDL_PollEvent(&e))if(e.type==SDL_QUIT||(e.type==SDL_KEYDOWN&&e.key.keysym.sym==SDLK_ESCAPE))S.closed=true;
        Uint64 now=SDL_GetPerformanceCounter(); double freq=(double)SDL_GetPerformanceFrequency();
        double dt=(now-S.clock)/freq;
        if(S.target>dt)SDL_Delay((Uint32)((S.target-dt)*1000.0));
        now=SDL_GetPerformanceCounter(); S.delta=(now-S.clock)/freq;S.clock=now;S.elapsed+=S.delta;
    }
#endif
}
void BeginMode3D(Camera3D c)
{
    Flush();
    double aspect=(double)S.width/S.height;
    if(c.projection==CAMERA_ORTHOGRAPHIC){
        double y=c.fovy*.5,x=y*aspect;
        S.projection=MatrixOrtho(-x,x,-y,y,.01,1000);
    }else S.projection=MatrixPerspective(c.fovy*DEG2RAD,aspect,.01,1000);
    S.modelview=MatrixLookAt(c.position,c.target,c.up);S.depth=true;
}
void EndMode3D(void){Flush();Setup2D();}
void rlBegin(int mode)
{
    if(mode!=RL_LINES&&mode!=RL_TRIANGLES&&mode!=RL_QUADS){Fail("unsupported primitive mode");return;}
    if(S.pending){Fail("nested or incomplete primitive");return;}
    S.mode=mode;
}
void rlEnd(void){if(S.pending){Fail("incomplete primitive");S.pending=0;}S.mode=0;}
static void Append(const RLMetalVertex *v,size_t n)
{
    if(S.count+n>BATCH)Submit();
    memcpy(S.batch+S.count,v,n*sizeof(*v));S.count+=n;
}
static void Line(RLMetalVertex a,RLMetalVertex b)
{
    // Transform to clip space and expand to a one-pixel quad, preserving w.
    Matrix m=MatrixMultiply(S.modelview,S.projection);
    float16 q=MatrixToFloatV(m);
    RLMetalVertex v[2]={a,b};
    for(int i=0;i<2;i++){
        float p[4]={v[i].position[0],v[i].position[1],v[i].position[2],1};
        for(int j=0;j<4;j++)v[i].position[j]=q.v[j]*p[0]+q.v[4+j]*p[1]+q.v[8+j]*p[2]+q.v[12+j]*p[3];
    }
    if(v[0].position[3]<=0.00001f||v[1].position[3]<=0.00001f)return;
    float aw=v[0].position[3],bw=v[1].position[3];
    float dx=(v[1].position[0]/bw-v[0].position[0]/aw)*S.renderWidth;
    float dy=(v[1].position[1]/bw-v[0].position[1]/aw)*S.renderHeight;
    float len=sqrtf(dx*dx+dy*dy);if(len<1e-6f)return;
    float x=-dy/len/S.renderWidth,y=dx/len/S.renderHeight;
    RLMetalVertex corners[4]={v[0],v[0],v[1],v[1]};
    for(int i=0;i<4;i++){float sign=(i==0||i==2)?1:-1;corners[i].position[0]+=sign*x*corners[i].position[3];corners[i].position[1]+=sign*y*corners[i].position[3];}
    RLMetalVertex tris[]={corners[0],corners[1],corners[2],corners[2],corners[1],corners[3]};
    Submit();Matrix p=S.projection,view=S.modelview;S.projection=S.modelview=MatrixIdentity();
    Append(tris,6);Submit();S.projection=p;S.modelview=view;
}
void rlVertex3f(float x,float y,float z)
{
    if(!S.mode||!S.frame){Fail("vertex outside primitive or frame");return;}
    S.vertex.position[0]=x;S.vertex.position[1]=y;S.vertex.position[2]=z;S.vertex.position[3]=1;
    S.primitive[S.pending++]=S.vertex;
    int need=S.mode==RL_LINES?2:S.mode==RL_TRIANGLES?3:4;
    if(S.pending!=(size_t)need)return;
    if(need==2)Line(S.primitive[0],S.primitive[1]);
    else if(need==3)Append(S.primitive,3);
    else {RLMetalVertex *p=S.primitive;RLMetalVertex tri[]={p[0],p[1],p[2],p[0],p[2],p[3]};Append(tri,6);}
    S.pending=0;
}
void rlVertex2f(float x,float y){rlVertex3f(x,y,0);}
void rlVertex2i(int x,int y){rlVertex3f(x,y,0);}
void rlTexCoord2f(float x,float y){S.vertex.uv[0]=x;S.vertex.uv[1]=y;}
void rlNormal3f(float x,float y,float z){(void)x;(void)y;(void)z;} // default unlit shader
void rlColor4f(float r,float g,float b,float a){S.vertex.color[0]=r;S.vertex.color[1]=g;S.vertex.color[2]=b;S.vertex.color[3]=a;}
void rlColor3f(float r,float g,float b){rlColor4f(r,g,b,1);}
void rlColor4ub(unsigned char r,unsigned char g,unsigned char b,unsigned char a){rlColor4f(r/255.f,g/255.f,b/255.f,a/255.f);}
void rlDrawRenderBatchActive(void){Flush();}
bool rlCheckRenderBatchLimit(int n){if(n<0||n>BATCH){Fail("primitive exceeds batch capacity");return true;}if(S.count+(size_t)n>BATCH){Flush();return true;}return false;}
void rlSetTexture(unsigned id)
{
    if(!id)id=1;
    if(id>=MAX_TEXTURES||(id>1&&!S.textures[id])){Fail("unknown texture");return;}
    if(S.texture!=id){Flush();S.texture=id;}
}
unsigned int rlGetTextureIdDefault(void){return 1;}
int rlGetFramebufferWidth(void){return S.renderWidth;}
int rlGetFramebufferHeight(void){return S.renderHeight;}
void rlEnableDepthTest(void){Flush();S.depth=true;}
void rlDisableDepthTest(void){Flush();S.depth=false;}
Matrix rlGetMatrixModelview(void){return S.modelview;}
Matrix rlGetMatrixProjection(void){return S.projection;}
Matrix rlGetMatrixTransform(void){return MatrixIdentity();}
void rlSetMatrixModelview(Matrix m){Flush();S.modelview=m;}
void rlSetMatrixProjection(Matrix m){Flush();S.projection=m;}
static Matrix *Current(void){return S.matrixMode==RL_PROJECTION?&S.projection:&S.modelview;}
void rlMatrixMode(int mode){if(mode!=RL_MODELVIEW&&mode!=RL_PROJECTION){Fail("unsupported matrix mode");return;}S.matrixMode=mode;}
void rlPushMatrix(void){int i=S.matrixMode==RL_PROJECTION; if(S.stackSize[i]>=STACK){Fail("matrix stack overflow");return;}S.stack[i][S.stackSize[i]++]=*Current();}
void rlPopMatrix(void){int i=S.matrixMode==RL_PROJECTION;Flush();if(!S.stackSize[i]){Fail("matrix stack underflow");return;}*Current()=S.stack[i][--S.stackSize[i]];}
void rlLoadIdentity(void){Flush();*Current()=MatrixIdentity();}
static void Multiply(Matrix m){Flush();*Current()=MatrixMultiply(m,*Current());}
void rlTranslatef(float x,float y,float z){Multiply(MatrixTranslate(x,y,z));}
void rlRotatef(float a,float x,float y,float z){Multiply(MatrixRotate((Vector3){x,y,z},a*DEG2RAD));}
void rlScalef(float x,float y,float z){Multiply(MatrixScale(x,y,z));}
void rlMultMatrixf(const float *m){if(!m){Fail("null matrix");return;}Matrix a={m[0],m[4],m[8],m[12],m[1],m[5],m[9],m[13],m[2],m[6],m[10],m[14],m[3],m[7],m[11],m[15]};Multiply(a);}
void rlOrtho(double l,double r,double b,double t,double n,double f){Multiply(MatrixOrtho(l,r,b,t,n,f));}
void rlFrustum(double l,double r,double b,double t,double n,double f){Multiply(MatrixFrustum(l,r,b,t,n,f));}
Texture2D LoadTextureFromImage(Image image)
{
    if(!S.context||!image.data||image.width<=0||image.height<=0||image.format!=PIXELFORMAT_UNCOMPRESSED_R8G8B8A8)return (Texture2D){0};
    for(unsigned i=2;i<MAX_TEXTURES;i++)if(!S.textures[i]){
        S.textures[i]=rlMetalCreateTexture(S.context,image.width,image.height,image.data);
        if(S.textures[i])return (Texture2D){i,image.width,image.height,1,image.format};
        break;
    }
    return (Texture2D){0};
}
bool IsTextureValid(Texture2D t){return t.id==1||(t.id>1&&t.id<MAX_TEXTURES&&S.textures[t.id]);}
void UnloadTexture(Texture2D t){if(t.id>1&&t.id<MAX_TEXTURES&&S.textures[t.id]){if(S.texture==t.id)rlSetTexture(1);rlMetalDestroyTexture(S.textures[t.id]);S.textures[t.id]=NULL;}}
void DrawTexturePro(Texture2D t,Rectangle src,Rectangle dst,Vector2 origin,float rotation,Color tint)
{
    if(!IsTextureValid(t)||t.width<=0||t.height<=0)return;
    float u=src.x/t.width,v=src.y/t.height,u2=(src.x+fabsf(src.width))/t.width,v2=(src.y+fabsf(src.height))/t.height;
    if(src.width<0){float a=u;u=u2;u2=a;}if(src.height<0){float a=v;v=v2;v2=a;}
    Vector2 p[]={{-origin.x,-origin.y},{-origin.x,dst.height-origin.y},{dst.width-origin.x,dst.height-origin.y},{dst.width-origin.x,-origin.y}};
    Vector2 uv[]={{u,v},{u,v2},{u2,v2},{u2,v}};
    float a=rotation*DEG2RAD,s=sinf(a),c=cosf(a);
    rlSetTexture(t.id);rlBegin(RL_QUADS);rlColor4ub(tint.r,tint.g,tint.b,tint.a);
    for(int i=0;i<4;i++){rlTexCoord2f(uv[i].x,uv[i].y);rlVertex2f(dst.x+p[i].x*c-p[i].y*s,dst.y+p[i].x*s+p[i].y*c);}
    rlEnd();rlSetTexture(1);
}
void DrawTextureV(Texture2D t,Vector2 p,Color c){DrawTexturePro(t,(Rectangle){0,0,t.width,t.height},(Rectangle){p.x,p.y,t.width,t.height},(Vector2){0},0,c);}
void DrawTexture(Texture2D t,int x,int y,Color c){DrawTextureV(t,(Vector2){x,y},c);}
void DrawTextureEx(Texture2D t,Vector2 p,float r,float s,Color c){DrawTexturePro(t,(Rectangle){0,0,t.width,t.height},(Rectangle){p.x,p.y,t.width*s,t.height*s},(Vector2){0},r,c);}
void DrawTextureRec(Texture2D t,Rectangle src,Vector2 p,Color c){DrawTexturePro(t,src,(Rectangle){p.x,p.y,fabsf(src.width),fabsf(src.height)},(Vector2){0},0,c);}
