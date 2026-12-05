if(ANDROID)
    set(PLATFORM Android CACHE STRING "raylib platform" FORCE)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
elseif(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    if(CMAKE_VERSION VERSION_LESS 3.24)
        message(FATAL_ERROR "The iOS build requires CMake 3.24 or newer")
    endif()
    set(PLATFORM SDL CACHE STRING "raylib platform" FORCE)
    set(OPENGL_VERSION "ES 2.0" CACHE STRING "raylib graphics API" FORCE)

    include(FetchContent)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    # SDL 2.32.10 probes these libc symbols individually. Use the known iOS
    # SDK results so Xcode can skip the matching configure-time compilations.
    foreach(symbol IN ITEMS
            STRTOD MALLOC CALLOC REALLOC FREE GETENV SETENV PUTENV UNSETENV
            BSEARCH QSORT ABS BCOPY MEMSET MEMCPY MEMMOVE MEMCMP STRLEN STRLCPY STRLCAT
            INDEX RINDEX STRCHR STRRCHR STRSTR STRTOK_R STRTOL STRTOUL STRTOLL STRTOULL
            ATOI ATOF STRCMP STRNCMP STRCASECMP)
        set(HAVE_${symbol} 1)
    endforeach()
    foreach(symbol IN ITEMS _STRREV _STRUPR _STRLWR ITOA _LTOA _UITOA _ULTOA _I64TOA _UI64TOA _STRICMP)
        set(HAVE_${symbol} 0)
    endforeach()

    FetchContent_Declare(SDL2
        URL https://codeload.github.com/libsdl-org/SDL/tar.gz/refs/tags/release-2.32.10
        URL_HASH SHA256=03f9d7c191a837525c9cda6406af2f2e48be02b5e7eb03d949cc9f1e9ca41c8b
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        OVERRIDE_FIND_PACKAGE)
    FetchContent_MakeAvailable(SDL2)
endif()

# Always use the audited, pinned source so the security backport applies.
# An arbitrary installed raylib 5.5 may lack the fixes.
if(NOT TARGET raylib)
    include(FetchContent)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW)
    endif()
    FetchContent_Declare(raylib
        URL https://codeload.github.com/raysan5/raylib/tar.gz/refs/tags/5.5
        URL_HASH SHA256=aea98ecf5bc5c5e0b789a76de0083a21a70457050ea4cc2aec7566935f5e258e)
    FetchContent_MakeAvailable(raylib)
else()
    message(FATAL_ERROR "Use the framework's pinned raylib source; external targets cannot be verified for the font security backport")
endif()
include("${CMAKE_CURRENT_LIST_DIR}/raylib_font_security.cmake")

if(ANDROID)
    include("${CMAKE_CURRENT_LIST_DIR}/android_raylib_viewport.cmake")
elseif(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    include("${CMAKE_CURRENT_LIST_DIR}/ios_raylib_viewport.cmake")
    # On iOS, miniaudio uses Objective-C AVAudioSession inside raylib's raudio.c.
    get_target_property(raylib_source_dir raylib SOURCE_DIR)
    set_source_files_properties("${raylib_source_dir}/raudio.c"
        TARGET_DIRECTORY raylib PROPERTIES LANGUAGE OBJC)
    target_link_libraries(raylib
        "$<LINK_LIBRARY:FRAMEWORK,AVFoundation>"
        "$<LINK_LIBRARY:FRAMEWORK,AudioToolbox>")
endif()

add_library(render-framework STATIC
    render.c tiled_deferred.c editor_view.c model_assets.c camera.c physics.c input.c ui.c dynamic_buffer.c
    scene.c lod.c occlusion.c game_logic.c audio.c scene_music.c window.c prefab.c terrain.c player.c)
target_include_directories(render-framework PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
if(MSVC)
    target_compile_features(render-framework PUBLIC c_std_11)
else()
    target_compile_features(render-framework PUBLIC c_std_99)
endif()
target_link_libraries(render-framework PUBLIC raylib)
if(UNIX AND NOT APPLE)
    target_link_libraries(render-framework PUBLIC m)
endif()

if(ANDROID OR CMAKE_SYSTEM_NAME STREQUAL "iOS")
    target_compile_definitions(render-framework PRIVATE RENDER_FRAMEWORK_MOBILE)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    target_sources(render-framework PRIVATE ios_touch.c)
    target_compile_definitions(render-framework PRIVATE RENDER_FRAMEWORK_IOS)
    target_link_libraries(render-framework PRIVATE SDL2::SDL2)
endif()

include(model_assets.cmake)
if(BENNO111_MODEL_TARGET)
    target_compile_definitions(render-framework PRIVATE BENNO111_MODEL_TARGET="${BENNO111_MODEL_TARGET}")
endif()

# Opt-in host-only regression executable; do not add work to production/mobile builds.
option(BENNO111_BUILD_PHYSICS_TESTS "Build engine player physics regression tests" OFF)
if(BENNO111_BUILD_PHYSICS_TESTS AND NOT CMAKE_CROSSCOMPILING)
    enable_testing()
    add_executable(engine-player-physics-test "${CMAKE_CURRENT_LIST_DIR}/../tests/player_physics_test.c")
    target_link_libraries(engine-player-physics-test PRIVATE render-framework)
    add_test(NAME engine-player-physics COMMAND engine-player-physics-test)
endif()
