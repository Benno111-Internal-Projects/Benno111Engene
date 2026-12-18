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

    # Fixed Apple iPhoneOS target: tell dependency CMake checks about the
    # supported SDK/headers without compiling hundreds of disposable probes.
    # This applies only to iOS and keeps the SDK/compiler selection explicit.
    set(CMAKE_SKIP_COMPATIBILITY_TESTS TRUE)
    set(CMAKE_C_COMPILER_WORKS TRUE CACHE INTERNAL "Validated iOS Clang toolchain" FORCE)
    set(CMAKE_CXX_COMPILER_WORKS TRUE CACHE INTERNAL "Validated iOS Clang C++ toolchain" FORCE)
    set(CMAKE_OBJC_COMPILER_WORKS TRUE CACHE INTERNAL "Validated iOS Objective-C toolchain" FORCE)
    set(CMAKE_THREAD_LIBS_INIT "" CACHE INTERNAL "iOS pthread is in libc" FORCE)
    set(CMAKE_HAVE_LIBC_PTHREAD 1 CACHE INTERNAL "iOS pthread support" FORCE)
    set(THREADS_PREFER_PTHREAD_FLAG OFF CACHE BOOL "" FORCE)
    set(HAVE_PTHREAD_H 1 CACHE INTERNAL "iOS pthread.h" FORCE)
    set(HAVE_PTHREAD 1 CACHE INTERNAL "iOS pthreads" FORCE)
    set(HAVE_LIBC 1 CACHE INTERNAL "iOS libc" FORCE)
    set(HAVE_LIBM 1 CACHE INTERNAL "iOS math" FORCE)
    set(HAVE_STDIO_H 1 CACHE INTERNAL "iOS stdio" FORCE)
    set(HAVE_STDLIB_H 1 CACHE INTERNAL "iOS stdlib" FORCE)
    set(HAVE_STRING_H 1 CACHE INTERNAL "iOS string" FORCE)
    set(HAVE_STRINGS_H 1 CACHE INTERNAL "iOS strings" FORCE)
    set(HAVE_STDINT_H 1 CACHE INTERNAL "iOS stdint" FORCE)
    set(HAVE_INTTYPES_H 1 CACHE INTERNAL "iOS inttypes" FORCE)
    set(HAVE_SYS_TYPES_H 1 CACHE INTERNAL "iOS sys/types" FORCE)
    set(HAVE_SYS_STAT_H 1 CACHE INTERNAL "iOS sys/stat" FORCE)
    set(HAVE_UNISTD_H 1 CACHE INTERNAL "iOS unistd" FORCE)
    set(HAVE_DLFCN_H 1 CACHE INTERNAL "iOS dlfcn" FORCE)
    set(HAVE_DLOPEN 1 CACHE INTERNAL "iOS dlopen" FORCE)
    set(HAVE_CLOCK_GETTIME 1 CACHE INTERNAL "iOS clock_gettime" FORCE)
    set(HAVE_GETTIMEOFDAY 1 CACHE INTERNAL "iOS gettimeofday" FORCE)
    set(HAVE_MMAP 1 CACHE INTERNAL "iOS mmap" FORCE)
    set(HAVE_MPROTECT 1 CACHE INTERNAL "iOS mprotect" FORCE)
    set(HAVE_PTHREAD_SETNAME_NP 1 CACHE INTERNAL "iOS pthread naming" FORCE)
    set(HAVE_SYS_MMAN_H 1 CACHE INTERNAL "iOS sys/mman" FORCE)
    set(HAVE_SYS_TIME_H 1 CACHE INTERNAL "iOS sys/time" FORCE)
    set(HAVE_SYS_PARAM_H 1 CACHE INTERNAL "iOS sys/param" FORCE)
    set(HAVE_SIGNAL_H 1 CACHE INTERNAL "iOS signal" FORCE)
    set(HAVE_FCNTL_H 1 CACHE INTERNAL "iOS fcntl" FORCE)
    set(HAVE_MATH_H 1 CACHE INTERNAL "iOS math" FORCE)
    set(HAVE_FLOAT_H 1 CACHE INTERNAL "iOS float" FORCE)
    set(HAVE_LIMITS_H 1 CACHE INTERNAL "iOS limits" FORCE)
    set(HAVE_ERRNO_H 1 CACHE INTERNAL "iOS errno" FORCE)
    set(HAVE_TIME_H 1 CACHE INTERNAL "iOS time" FORCE)
    set(HAVE_WCHAR_H 1 CACHE INTERNAL "iOS wchar" FORCE)
    set(HAVE_CTYPE_H 1 CACHE INTERNAL "iOS ctype" FORCE)
    set(HAVE_ICONV_H 1 CACHE INTERNAL "iOS iconv" FORCE)
    set(HAVE_ICONV 1 CACHE INTERNAL "iOS iconv" FORCE)
    set(HAVE_LIBICONV 1 CACHE INTERNAL "iOS SDK provides libiconv" FORCE)

    FetchContent_Declare(SDL2
        URL https://codeload.github.com/libsdl-org/SDL/tar.gz/refs/tags/release-2.32.10
        URL_HASH SHA256=03f9d7c191a837525c9cda6406af2f2e48be02b5e7eb03d949cc9f1e9ca41c8b
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        OVERRIDE_FIND_PACKAGE)
    FetchContent_MakeAvailable(SDL2)
    # iconv is a separate SDK library on iOS; propagate it to static SDL consumers.
    target_link_libraries(SDL2-static PUBLIC iconv)
endif()

# Desktop applications load one shared engine and one shared raylib instance.
# Mobile keeps its existing NativeActivity / signed application linkage.
set(engine_shared_default ON)
if(ANDROID OR CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(engine_shared_default OFF)
endif()
option(BENNO111_SHARED_ENGINE "Build the desktop engine as a shared library" ${engine_shared_default})
if(BENNO111_SHARED_ENGINE AND (ANDROID OR CMAKE_SYSTEM_NAME STREQUAL "iOS"))
    message(FATAL_ERROR "Shared mobile engine packaging is not implemented yet")
endif()
# Limit the dependency option to this directory; do not change game dependencies.
set(BUILD_SHARED_LIBS ${BENNO111_SHARED_ENGINE})
set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)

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
    # Native Metal draws share the existing raylib game API and lifecycle.
    set(metal_source "${CMAKE_CURRENT_LIST_DIR}/raylib-metal/rl_metal.m")
    target_sources(raylib PRIVATE "${metal_source}")
    set_source_files_properties("${metal_source}" TARGET_DIRECTORY raylib
        PROPERTIES COMPILE_OPTIONS "-fobjc-arc" COMPILE_DEFINITIONS BENNO_RLMETAL_SDL=1)
    set(scene_source "${CMAKE_CURRENT_LIST_DIR}/raylib-metal/rl_metal_scene.m")
    target_sources(raylib PRIVATE "${scene_source}")
    set_source_files_properties("${scene_source}" TARGET_DIRECTORY raylib PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    target_include_directories(raylib PUBLIC "${CMAKE_CURRENT_LIST_DIR}/raylib-metal")
    include("${CMAKE_CURRENT_LIST_DIR}/ios_metal_scene.cmake")
    target_link_libraries(raylib "$<LINK_LIBRARY:FRAMEWORK,Metal,QuartzCore,Foundation>" SDL2::SDL2)
    # On iOS, miniaudio uses Objective-C AVAudioSession inside raylib's raudio.c.
    get_target_property(raylib_source_dir raylib SOURCE_DIR)
    set_source_files_properties("${raylib_source_dir}/raudio.c"
        TARGET_DIRECTORY raylib PROPERTIES LANGUAGE OBJC)
    target_link_libraries(raylib
        "$<LINK_LIBRARY:FRAMEWORK,AVFoundation>"
        "$<LINK_LIBRARY:FRAMEWORK,AudioToolbox>")
endif()

find_package(Threads REQUIRED)
if(BENNO111_SHARED_ENGINE)
    set(engine_library_type SHARED)
else()
    set(engine_library_type STATIC)
endif()
add_library(render-framework ${engine_library_type}
    render.c tiled_deferred.c editor_view.c model_assets.c camera.c physics.c input.c ui.c dynamic_buffer.c
    scene.c lod.c occlusion.c game_logic.c audio.c scene_music.c window.c prefab.c terrain.c player.c
    game_window.c gamepad_input.c music_worker.c render_pipeline.c render_workers.c
    voxel_chunks.c water_handler.c)
target_include_directories(render-framework PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
if(MSVC)
    target_compile_features(render-framework PUBLIC c_std_11)
else()
    target_compile_features(render-framework PUBLIC c_std_11)
endif()
target_link_libraries(render-framework PUBLIC raylib PRIVATE Threads::Threads)
# The editor saves the exact native viewport, including desktop high-DPI offsets.
if(NOT ANDROID AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    find_package(OpenGL REQUIRED)
    target_link_libraries(render-framework PRIVATE OpenGL::GL)
endif()
if(WIN32)
    target_sources(render-framework PRIVATE window_win32.c)
    target_link_libraries(render-framework PRIVATE user32)
endif()
if(BENNO111_SHARED_ENGINE)
    get_target_property(raylib_kind raylib TYPE)
    if(NOT raylib_kind STREQUAL "SHARED_LIBRARY")
        message(FATAL_ERROR "Shared engine requires shared raylib")
    endif()
    target_compile_definitions(raylib INTERFACE USE_LIBTYPE_SHARED)
    set_target_properties(render-framework PROPERTIES
        OUTPUT_NAME benno111-engine WINDOWS_EXPORT_ALL_SYMBOLS ON)
    foreach(runtime_target IN ITEMS render-framework raylib)
        set_target_properties(${runtime_target} PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}"
            LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            set_target_properties(${runtime_target} PROPERTIES
                BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "$ORIGIN")
        endif()
    endforeach()
endif()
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

option(BENNO111_BUILD_EDITOR_RENDER_TESTS "Build host editor rendering regression test" OFF)
if(BENNO111_BUILD_EDITOR_RENDER_TESTS AND NOT CMAKE_CROSSCOMPILING)
    add_executable(engine-editor-render-test "${CMAKE_CURRENT_LIST_DIR}/../tests/editor_render_test.c")
    target_link_libraries(engine-editor-render-test PRIVATE render-framework)
    if(NOT WIN32)
        target_link_libraries(engine-editor-render-test PRIVATE OpenGL::GL)
    endif()
    set_target_properties(engine-editor-render-test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
endif()

option(BENNO111_BUILD_RENDER_PIPELINE_TESTS "Build host render pipeline tests" OFF)
if(BENNO111_BUILD_RENDER_PIPELINE_TESTS AND NOT CMAKE_CROSSCOMPILING)
    enable_testing()
    add_executable(engine-render-pipeline-test "../tests/render_pipeline_test.c")
    target_link_libraries(engine-render-pipeline-test PRIVATE render-framework)
    add_test(NAME engine-render-pipeline COMMAND engine-render-pipeline-test)
endif()

option(BENNO111_BUILD_VOXEL_TESTS "Build engine voxel/water regression tests" OFF)
if(BENNO111_BUILD_VOXEL_TESTS AND NOT CMAKE_CROSSCOMPILING)
    enable_testing()
    add_executable(engine-voxel-test ../tests/voxel_test.c)
    target_link_libraries(engine-voxel-test PRIVATE render-framework)
    add_test(NAME engine-voxel COMMAND engine-voxel-test)
endif()
