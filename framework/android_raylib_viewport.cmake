# Keep raylib's screen, surface, projection, and touch coordinates in sync
# when the caller requests an Android window with its native dimensions.
get_target_property(raylib_src raylib SOURCE_DIR)
set(android_backend "${raylib_src}/platforms/rcore_android.c")
file(READ "${android_backend}" android_source)

function(replace_android_viewport_source old new)
    string(FIND "${android_source}" "${old}" offset)
    if(offset EQUAL -1)
        message(FATAL_ERROR "The pinned raylib Android viewport code changed")
    endif()
    string(REPLACE "${old}" "${new}" result "${android_source}")
    set(android_source "${result}" PARENT_SCOPE)
endfunction()

if(NOT android_source MATCHES "bennoNativeFramebuffer")
    replace_android_viewport_source(
        [=[static PlatformData platform = { 0 };   // Platform specific data]=]
        [=[static PlatformData platform = { 0 };   // Platform specific data
static bool bennoNativeFramebuffer;]=])
    replace_android_viewport_source(
        [=[    if (CORE.Window.screen.width <= CORE.Window.screen.height)]=]
        [=[    bennoNativeFramebuffer = CORE.Window.screen.width == 0 && CORE.Window.screen.height == 0;
    if (bennoNativeFramebuffer) { /* The activity sets the orientation. */ }
    else if (CORE.Window.screen.width <= CORE.Window.screen.height)]=])
    replace_android_viewport_source(
        [=[    SetupFramebuffer(CORE.Window.display.width, CORE.Window.display.height);]=]
        [=[    if (bennoNativeFramebuffer) CORE.Window.screen = CORE.Window.display;
    SetupFramebuffer(CORE.Window.display.width, CORE.Window.display.height);]=])
    replace_android_viewport_source(
        [=[    ANativeWindow_setBuffersGeometry(platform.app->window, CORE.Window.render.width, CORE.Window.render.height, displayFormat);]=]
        [=[    ANativeWindow_setBuffersGeometry(platform.app->window,
        bennoNativeFramebuffer ? 0 : CORE.Window.render.width,
        bennoNativeFramebuffer ? 0 : CORE.Window.render.height, displayFormat);]=])
    replace_android_viewport_source(
        [=[        CORE.Window.render.width = CORE.Window.screen.width;
        CORE.Window.render.height = CORE.Window.screen.height;]=]
        [=[        if (bennoNativeFramebuffer)
        {
            EGLint width, height;
            if (eglQuerySurface(platform.device, platform.surface, EGL_WIDTH, &width) &&
                eglQuerySurface(platform.device, platform.surface, EGL_HEIGHT, &height) &&
                width > 0 && height > 0)
            {
                CORE.Window.screen.width = width;
                CORE.Window.screen.height = height;
                CORE.Window.display = CORE.Window.screen;
            }
        }
        CORE.Window.render.width = CORE.Window.screen.width;
        CORE.Window.render.height = CORE.Window.screen.height;]=])
    replace_android_viewport_source(
        [=[// ANDROID: Process activity lifecycle commands
]=]
        [=[static void UpdateNativeSurfaceViewport(void)
{
    if (!bennoNativeFramebuffer || platform.contextRebindRequired || !CORE.Window.ready ||
        platform.surface == EGL_NO_SURFACE) return;

    EGLint width, height;
    if (!eglQuerySurface(platform.device, platform.surface, EGL_WIDTH, &width) ||
        !eglQuerySurface(platform.device, platform.surface, EGL_HEIGHT, &height) ||
        width <= 0 || height <= 0 ||
        (width == CORE.Window.screen.width && height == CORE.Window.screen.height)) return;

    CORE.Window.screen.width = width;
    CORE.Window.screen.height = height;
    CORE.Window.display = CORE.Window.screen;
    CORE.Window.currentFbo = CORE.Window.screen;
    rlSetFramebufferWidth(width);
    rlSetFramebufferHeight(height);
    SetupViewport(width, height);
    CORE.Window.resizedLastFrame = true;
}

// ANDROID: Process activity lifecycle commands
]=])
    replace_android_viewport_source(
        [=[                        CORE.Window.render.width + CORE.Window.renderOffset.x,
                        CORE.Window.render.height + CORE.Window.renderOffset.y,]=]
        [=[                        bennoNativeFramebuffer ? 0 : CORE.Window.render.width + CORE.Window.renderOffset.x,
                        bennoNativeFramebuffer ? 0 : CORE.Window.render.height + CORE.Window.renderOffset.y,]=])
    replace_android_viewport_source(
        [=[                    platform.contextRebindRequired = false;]=]
        [=[                    platform.contextRebindRequired = false;
                    UpdateNativeSurfaceViewport();]=])
    replace_android_viewport_source(
        [=[        case APP_CMD_CONFIG_CHANGED:]=]
        [=[        case APP_CMD_WINDOW_RESIZED:
        case APP_CMD_CONTENT_RECT_CHANGED:
            UpdateNativeSurfaceViewport();
            break;
        case APP_CMD_CONFIG_CHANGED:]=])

endif()

# Apply this upgrade to fresh raylib sources and existing patched build trees.
if(NOT android_source MATCHES "bennoViewportAfterSwap")
    replace_android_viewport_source(
        [=[// Swap back buffer with front buffer (screen drawing)
void SwapScreenBuffer(void)
{
    eglSwapBuffers(platform.device, platform.surface);
}]=]
        [=[static void UpdateNativeSurfaceViewport(void); // bennoViewportAfterSwap

// Swap back buffer with front buffer (screen drawing)
void SwapScreenBuffer(void)
{
    if (eglSwapBuffers(platform.device, platform.surface))
        UpdateNativeSurfaceViewport();
}]=])
    replace_android_viewport_source(
        [=[    CORE.Window.currentFbo = CORE.Window.screen;
    rlSetFramebufferWidth(width);]=]
        [=[    CORE.Window.currentFbo = CORE.Window.screen;
    CORE.Window.renderOffset.x = CORE.Window.renderOffset.y = 0;
    CORE.Window.screenScale = MatrixIdentity();
    rlSetFramebufferWidth(width);]=])
    replace_android_viewport_source(
        [=[        case APP_CMD_CONTENT_RECT_CHANGED:
            UpdateNativeSurfaceViewport();]=]
        [=[        case APP_CMD_CONTENT_RECT_CHANGED:
        case APP_CMD_WINDOW_REDRAW_NEEDED:
            UpdateNativeSurfaceViewport();]=])
    file(WRITE "${android_backend}" "${android_source}")
endif()
