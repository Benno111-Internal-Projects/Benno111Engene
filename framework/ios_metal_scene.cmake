# Redirect pinned raylib draw submission, not the GL framebuffer.
get_target_property(raylib_source_dir raylib SOURCE_DIR)
set(sdl_backend "${raylib_source_dir}/platforms/rcore_desktop_sdl.c")
file(READ "${sdl_backend}" source)
if(NOT source MATCHES "BENNO_METAL_NATIVE_SWAP")
    set(old [=[void SwapScreenBuffer(void)
{
    SDL_GL_SwapWindow(platform.window);
}]=])
    set(old_compat [=[// BENNO_METAL_COMPAT_SWAP
#include "rl_metal_compat.h"
void SwapScreenBuffer(void)
{
    rlMetalCompatPresent(platform.window);
    SDL_GL_SwapWindow(platform.window);
}]=])
    set(new [=[// BENNO_METAL_NATIVE_SWAP
#include "rl_metal_scene.h"
void SwapScreenBuffer(void)
{
    if (!rlMetalScenePresent(platform.window)) SDL_GL_SwapWindow(platform.window);
}]=])
    if(source MATCHES "BENNO_METAL_COMPAT_SWAP")
        set(old "${old_compat}")
    endif()
    string(FIND "${source}" "${old}" offset)
    if(offset EQUAL -1)
        message(FATAL_ERROR "Pinned raylib SDL swap changed; cannot install native Metal hook")
    endif()
    string(REPLACE "${old}" "${new}" source "${source}")
    file(WRITE "${sdl_backend}" "${source}")
endif()
set(rlgl "${raylib_source_dir}/rlgl.h")
file(READ "${rlgl}" source)
if(NOT source MATCHES "BENNO_METAL_NATIVE_SUBMISSION")
    set(anchor "#include <stdlib.h>                     // Required for: malloc(), free()")
    string(FIND "${source}" "${anchor}" offset)
    if(offset EQUAL -1)
        message(FATAL_ERROR "Pinned rlgl implementation header changed")
    endif()
    string(REPLACE "${anchor}" "// BENNO_METAL_NATIVE_SUBMISSION\n#include \"rl_metal_scene.h\"\n${anchor}" source "${source}")
    foreach(pair IN ITEMS
        "glDrawArrays;rlMetalSceneDrawArrays"
        "glDrawElements;rlMetalSceneDrawElements"
        "glBufferData;rlMetalSceneBufferData"
        "glBufferSubData;rlMetalSceneBufferSubData"
        "glDeleteBuffers;rlMetalSceneDeleteBuffers"
        "glTexImage2D;rlMetalSceneTexImage2D"
        "glTexSubImage2D;rlMetalSceneTexSubImage2D"
        "glDeleteTextures;rlMetalSceneDeleteTextures"
        "glClearColor;rlMetalSceneClearColor"
        "glClear;rlMetalSceneClear"
        "glReadPixels;rlMetalSceneReadPixels")
        list(GET pair 0 from)
        list(GET pair 1 to)
        string(FIND "${source}" "${from}(" offset)
        if(offset EQUAL -1)
            message(FATAL_ERROR "Pinned rlgl call missing: ${from}")
        endif()
        string(REPLACE "${from}(" "${to}(" source "${source}")
    endforeach()
    string(REPLACE "    glDrawArraysInstanced(GL_TRIANGLES, 0, count, instances);"
        "    if (rlMetalSceneActive()) rlMetalSceneSkip(); else glDrawArraysInstanced(GL_TRIANGLES, 0, count, instances);" source "${source}")
    string(REPLACE "    glDrawElementsInstanced(GL_TRIANGLES, count, GL_UNSIGNED_SHORT, (const unsigned short *)bufferPtr, instances);"
        "    if (rlMetalSceneActive()) rlMetalSceneSkip(); else glDrawElementsInstanced(GL_TRIANGLES, count, GL_UNSIGNED_SHORT, (const unsigned short *)bufferPtr, instances);" source "${source}")
    file(WRITE "${rlgl}" "${source}")
endif()
