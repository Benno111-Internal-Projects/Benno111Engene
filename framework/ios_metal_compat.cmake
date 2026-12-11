# raylib 5.5 SDL platform: insert after the last batch flush, before GL swap.
# Preserve SDL's ordinary swap for native drawable lifecycle and fallback.
get_target_property(raylib_source_dir raylib SOURCE_DIR)
set(sdl_backend "${raylib_source_dir}/platforms/rcore_desktop_sdl.c")
file(READ "${sdl_backend}" source)
if(NOT source MATCHES "BENNO_METAL_COMPAT_SWAP")
    set(old [=[void SwapScreenBuffer(void)
{
    SDL_GL_SwapWindow(platform.window);
}]=])
    set(new [=[// BENNO_METAL_COMPAT_SWAP
#include "rl_metal_compat.h"
void SwapScreenBuffer(void)
{
    rlMetalCompatPresent(platform.window);
    SDL_GL_SwapWindow(platform.window);
}]=])
    string(FIND "${source}" "${old}" offset)
    if(offset EQUAL -1)
        message(FATAL_ERROR "Pinned raylib SDL swap changed; cannot install Metal compatibility hook")
    endif()
    string(REPLACE "${old}" "${new}" source "${source}")
    file(WRITE "${sdl_backend}" "${source}")
endif()
