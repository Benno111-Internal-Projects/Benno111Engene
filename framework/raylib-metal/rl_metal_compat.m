#import <UIKit/UIKit.h>
#import <QuartzCore/CAMetalLayer.h>
#import <QuartzCore/CATransaction.h>
#import <QuartzCore/CAMediaTiming.h>
#include <OpenGLES/ES2/gl.h>
#include <SDL.h>
#include <SDL_syswm.h>
#include <stdlib.h>
#include "rl_metal.h"
#include "rl_metal_compat.h"
#include "rl_metal_compat_policy.h"

static RLMetalContext context;
static RLMetalMesh quad;
static RLMetalTexture frameTexture;
static CAMetalLayer *overlay;
static SDL_Window *owner;
static uint8_t *pixels;
static size_t capacity;
static unsigned failures,textureWidth,textureHeight;
static RLMetalCompatStatus status;
static RLMetalCompatStats stats;

static double Now(void)
{
    return CACurrentMediaTime()*1000.0;
}
static void Release(void)
{
    // Wait for GPU work before removing the layer and releasing resources.
    if(context)rlMetalDestroy(context);
    context=NULL;
    if(quad)rlMetalDestroyMesh(quad);
    if(frameTexture)rlMetalDestroyTexture(frameTexture);
    quad=NULL;frameTexture=NULL;
    [overlay removeFromSuperlayer];overlay=nil;
    free(pixels);pixels=NULL;capacity=0;
    owner=NULL;textureWidth=textureHeight=failures=0;
}
void rlMetalCompatStop(void)
{
    @autoreleasepool {
        Release();status=RL_METAL_COMPAT_DISABLED;stats=(RLMetalCompatStats){0};
    }
}
RLMetalCompatStatus rlMetalCompatGetStatus(void){return status;}
RLMetalCompatStats rlMetalCompatGetStats(void){return stats;}
bool rlMetalCompatStart(void)
{
    @autoreleasepool {
        rlMetalCompatStop();
        if(![NSThread isMainThread]||!SDL_GL_GetCurrentContext())return false;
        SDL_Window *window=SDL_GL_GetCurrentWindow();
        SDL_SysWMinfo info;SDL_VERSION(&info.version);
        if(!window||!SDL_GetWindowWMInfo(window,&info)||info.subsystem!=SDL_SYSWM_UIKIT||
           !info.info.uikit.window||!info.info.uikit.framebuffer)return false;
        UIView *view=info.info.uikit.window.rootViewController.view;
        if(!view||!view.layer)return false;
        context=rlMetalCreate();
        overlay=[CAMetalLayer layer];
        if(!context||!overlay||!rlMetalAttachLayer(context,(__bridge void*)overlay)){
            Release();return false;
        }
        // OpenGL readback is bottom-up: map the first row to the bottom
        // of the screen. No copy or vertical flip of the CPU array is needed.
        const RLMetalVertex v[]={
            {{-1,-1,0,1},{1,1,1,1},{0,0}},{{1,-1,0,1},{1,1,1,1},{1,0}},
            {{1,1,0,1},{1,1,1,1},{1,1}},{{-1,1,0,1},{1,1,1,1},{0,1}}
        };
        const uint16_t indices[]={0,1,2,0,2,3};
        quad=rlMetalCreateMesh(context,v,4,indices,6);
        if(!quad){Release();return false;}
        // This is a layer, not a second UIView or SDL window, so the existing
        // touch/input and UIKit controller continue to own the full game.
        overlay.opaque=YES;
        overlay.hidden=YES;
        overlay.zPosition=1000;
        overlay.contentsScale=view.contentScaleFactor;
        overlay.frame=view.bounds;
        [view.layer addSublayer:overlay];
        owner=window;status=RL_METAL_COMPAT_ACTIVE;
        SDL_Log("Renderer: Metal compatibility (OpenGL ES scene + Metal presentation)");
        return true;
    }
}
static void Failed(const char *reason)
{
    overlay.hidden=YES; // Never keep a stale Metal frame over the working GL view.
    if(++failures==1)SDL_LogWarn(SDL_LOG_CATEGORY_RENDER,"Metal compatibility: %s",reason);
    if(rlMetalCompatShouldFallback(failures)){
        SDL_LogError(SDL_LOG_CATEGORY_RENDER,"Metal compatibility stopped; continuing with OpenGL ES");
        Release();status=RL_METAL_COMPAT_FALLBACK;
    }
}
void rlMetalCompatPresent(SDL_Window *window)
{
    if(status!=RL_METAL_COMPAT_ACTIVE)return;
    @autoreleasepool {
        if(![NSThread isMainThread]||window!=owner||SDL_GL_GetCurrentWindow()!=window||
           !SDL_GL_GetCurrentContext()){Failed("current GL window changed");return;}
        if(UIApplication.sharedApplication.applicationState!=UIApplicationStateActive){
            overlay.hidden=YES;return;
        }
        SDL_SysWMinfo info;SDL_VERSION(&info.version);
        if(!SDL_GetWindowWMInfo(window,&info)||info.subsystem!=SDL_SYSWM_UIKIT||
           !info.info.uikit.framebuffer||info.info.uikit.resolveFramebuffer){
            // Do not read an unresolved multisampled framebuffer.
            Failed("drawable missing or multisampled");return;
        }
        UIView *view=info.info.uikit.window.rootViewController.view;
        int w=0,h=0;SDL_GL_GetDrawableSize(window,&w,&h);
        if(!view||w<=0||h<=0){overlay.hidden=YES;return;}
        // UIKit can report new drawable dimensions before its renderbuffer
        // has been resized. Skip that transient frame rather than read it.
        GLint previousRenderbuffer=0,actualW=0,actualH=0;
        glGetIntegerv(GL_RENDERBUFFER_BINDING,&previousRenderbuffer);
        glBindRenderbuffer(GL_RENDERBUFFER,info.info.uikit.colorbuffer);
        glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_WIDTH,&actualW);
        glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_HEIGHT,&actualH);
        glBindRenderbuffer(GL_RENDERBUFFER,(GLuint)previousRenderbuffer);
        if(actualW!=w||actualH!=h){overlay.hidden=YES;return;}
        size_t bytes=rlMetalCompatPixelBytes(w,h);
        if(!bytes){Failed("unsupported drawable size");return;}
        if(bytes>capacity){
            void *next=realloc(pixels,bytes);
            if(!next){Failed("staging allocation failed");return;}
            pixels=next;capacity=bytes;
        }
        const double start=Now();
        GLint framebuffer=0,pack=4;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING,&framebuffer);
        glGetIntegerv(GL_PACK_ALIGNMENT,&pack);
        glBindFramebuffer(GL_FRAMEBUFFER,info.info.uikit.framebuffer);
        bool complete=glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
        // Preserve the GL state used by the normal renderer.
        if(complete){
            glPixelStorei(GL_PACK_ALIGNMENT,1);
            glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
        }
        GLenum error=glGetError();
        glPixelStorei(GL_PACK_ALIGNMENT,pack);
        glBindFramebuffer(GL_FRAMEBUFFER,(GLuint)framebuffer);
        if(!complete||error!=GL_NO_ERROR){Failed("GL framebuffer readback failed");return;}
        rlMetalCompatOpaque(pixels,bytes);
        const double copied=Now();
        if(overlay.superlayer!=view.layer){
            [overlay removeFromSuperlayer];[view.layer addSublayer:overlay];
        }
        [CATransaction begin];[CATransaction setDisableActions:YES];
        overlay.frame=view.bounds;
        overlay.contentsScale=view.contentScaleFactor;
        overlay.drawableSize=CGSizeMake(w,h);
        overlay.hidden=NO;
        [CATransaction commit];
        if(!frameTexture||textureWidth!=(unsigned)w||textureHeight!=(unsigned)h){
            if(frameTexture)rlMetalDestroyTexture(frameTexture);
            frameTexture=rlMetalCreateTexture(context,(unsigned)w,(unsigned)h,pixels);
            textureWidth=(unsigned)w;textureHeight=(unsigned)h;
            if(!frameTexture){overlay.hidden=YES;Failed("Metal texture allocation failed");return;}
        }else if(!rlMetalUpdateTexture(context,frameTexture,(unsigned)w,(unsigned)h,pixels)){
            overlay.hidden=YES;Failed("Metal texture upload failed");return;
        }
        const float black[]={0,0,0,1};
        if(!rlMetalBeginFrame(context,black)){overlay.hidden=YES;Failed("Metal drawable unavailable");return;}
        bool drawn=rlMetalDraw(context,quad,frameTexture,0,6,NULL,false);
        bool ended=rlMetalEndFrame(context);
        if(!drawn||!ended){overlay.hidden=YES;Failed("Metal composite failed");return;}
        failures=0;
        const double finish=Now();
        stats.frames++;stats.width=(unsigned)w;stats.height=(unsigned)h;
        stats.readbackMs=copied-start;stats.submitMs=finish-copied;stats.totalMs=finish-start;
        if(stats.frames%120==0)SDL_Log("Metal compatibility: %ux%u copy %.2f ms, Metal upload/submit %.2f ms, bridge %.2f ms (not native scene GPU time)",
            stats.width,stats.height,stats.readbackMs,stats.submitMs,stats.totalMs);
    }
}
