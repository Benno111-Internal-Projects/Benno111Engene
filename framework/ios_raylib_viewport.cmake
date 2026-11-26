# raylib 5.5's SDL2 backend reports a 1x DPI scale and keeps the requested
# window size even when UIKit creates a differently sized fullscreen view.
get_target_property(raylib_src raylib SOURCE_DIR)
set(sdl_backend "${raylib_src}/platforms/rcore_desktop_sdl.c")
file(READ "${sdl_backend}" sdl_source)
if(NOT sdl_source MATCHES "BENNO_IOS_NATIVE_DRAWABLE")
    # Match the pinned backend's complete SDL2 stub so dependency changes fail clearly.
    set(old_dpi [=[    // NOTE: SDL_GetWindowDisplayScale was only added on SDL3
    //       see https://wiki.libsdl.org/SDL3/SDL_GetWindowDisplayScale
    // TODO: Implement the window scale factor calculation manually.
    TRACELOG(LOG_WARNING, "GetWindowScaleDPI() not implemented on target platform");]=])
    set(new_dpi [=[    // BENNO_IOS_NATIVE_DRAWABLE
    if (platform.window != NULL)
    {
        int logicalWidth = 0, logicalHeight = 0, pixelWidth = 0, pixelHeight = 0;
        SDL_GetWindowSize(platform.window, &logicalWidth, &logicalHeight);
        SDL_GL_GetDrawableSize(platform.window, &pixelWidth, &pixelHeight);
        if (logicalWidth > 0 && pixelWidth > 0) scale.x = (float)pixelWidth/logicalWidth;
        if (logicalHeight > 0 && pixelHeight > 0) scale.y = (float)pixelHeight/logicalHeight;
    }]=])
    set(old_size [=[        CORE.Window.render.width = CORE.Window.screen.width;
        CORE.Window.render.height = CORE.Window.screen.height;
        CORE.Window.currentFbo.width = CORE.Window.render.width;]=])
    set(new_size [=[        SDL_GetWindowSize(platform.window, &CORE.Window.screen.width, &CORE.Window.screen.height);
        CORE.Window.render.width = CORE.Window.screen.width;
        CORE.Window.render.height = CORE.Window.screen.height;
        CORE.Window.currentFbo.width = CORE.Window.render.width;]=])
    string(FIND "${sdl_source}" "${old_dpi}" dpi_offset)
    string(FIND "${sdl_source}" "${old_size}" size_offset)
    if(dpi_offset EQUAL -1 OR size_offset EQUAL -1)
        message(FATAL_ERROR "The pinned raylib SDL viewport code changed")
    endif()
    string(REPLACE "${old_dpi}" "${new_dpi}" sdl_source "${sdl_source}")
    string(REPLACE "${old_size}" "${new_size}" sdl_source "${sdl_source}")
    file(WRITE "${sdl_backend}" "${sdl_source}")
endif()
