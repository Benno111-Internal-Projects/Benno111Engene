#include "window.h"
#include "raylib.h"
#include "rlgl.h"

#if defined(RENDER_FRAMEWORK_IOS)
#include <OpenGLES/ES2/gl.h>
#include <SDL.h>
#include <SDL_syswm.h>
#include "rl_metal_scene.h"
#endif

#if defined(_WIN32)
bool EngineApplyNativeIcon(void *handle, int resourceId);
#endif

bool EngineSetWindowIconResource(int resourceId)
{
#if defined(_WIN32)
    return IsWindowReady() && EngineApplyNativeIcon(GetWindowHandle(),resourceId);
#else
    (void)resourceId;
    return false;
#endif
}

bool CanToggleGameFullscreen(void)
{
#if defined(RENDER_FRAMEWORK_MOBILE)
    return false;
#else
    return IsWindowReady();
#endif
}

void ToggleGameFullscreen(void)
{
    if (CanToggleGameFullscreen()) ToggleBorderlessWindowed();
}

void PrepareWindowFrame(void)
{
#if defined(RENDER_FRAMEWORK_IOS)
    if(rlGetVersion()==RL_METAL){
        rlMetalScenePumpBeforeFrame();
        int w=GetRenderWidth(),h=GetRenderHeight();
        rlDisableFramebuffer();
        if(w>0&&h>0){
            rlViewport(0,0,w,h);
            rlSetFramebufferWidth(w);rlSetFramebufferHeight(h);
            rlMatrixMode(RL_PROJECTION);rlLoadIdentity();
            rlOrtho(0,GetScreenWidth(),GetScreenHeight(),0,0,1);
            rlMatrixMode(RL_MODELVIEW);
        }
        rlColorMask(true,true,true,true);
        rlEnableColorBlend();rlSetBlendMode(RL_BLEND_ALPHA);
        rlEnableDepthMask();rlDisableScissorTest();rlDisableDepthTest();
        return;
    }
    // UIKit presents a nonzero framebuffer and color renderbuffer. Raylib's
    // offscreen helpers can leave framebuffer 0 bound; restore the current drawable.
    SDL_Window *window = SDL_GL_GetCurrentWindow();
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (window && SDL_GetWindowWMInfo(window, &info) && info.subsystem == SDL_SYSWM_UIKIT &&
        info.info.uikit.framebuffer && info.info.uikit.colorbuffer)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, info.info.uikit.framebuffer);
        glBindRenderbuffer(GL_RENDERBUFFER, info.info.uikit.colorbuffer);
        int width, height;
        SDL_GL_GetDrawableSize(window, &width, &height);
        if (width > 0 && height > 0)
        {
            // Keep physical framebuffer dimensions synchronized with the
            // native viewport, while 2D coordinates remain UIKit points.
            rlViewport(0, 0, width, height);
            rlSetFramebufferWidth(width);
            rlSetFramebufferHeight(height);
            int logicalWidth = GetScreenWidth(), logicalHeight = GetScreenHeight();
            if (logicalWidth > 0 && logicalHeight > 0)
            {
                rlMatrixMode(RL_PROJECTION);
                rlLoadIdentity();
                rlOrtho(0, logicalWidth, logicalHeight, 0, 0, 1);
                rlMatrixMode(RL_MODELVIEW);
            }
        }
        // A previous offscreen or transparent pass may have changed these.
        // Establish the native frame's color state before any new draw.
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        rlEnableColorBlend();
        rlSetBlendMode(RL_BLEND_ALPHA);
        rlEnableBackfaceCulling();
    }
#endif
    if (rlGetVersion() == RL_OPENGL_ES_20)
    {
        // Raylib 5.5 binds the default batch's normal stream even when
        // its shader omits that attribute and no VAO is available.
        int *locations = rlGetShaderLocsDefault();
        if (locations[SHADER_LOC_VERTEX_NORMAL] < 0)
            locations[SHADER_LOC_VERTEX_NORMAL] = RL_DEFAULT_SHADER_ATTRIB_LOCATION_NORMAL;
    }
    // A depth clear honors the write mask and scissor left by the previous pass.
    rlEnableDepthMask();
    rlDisableScissorTest();
    rlDisableDepthTest();
}
