# Native Metal foundation for the engine-owned raylib overlay

This directory implements a native Metal triangle renderer, not yet a replacement for rlgl. It is compiled into the pinned raylib target on iOS, alongside the existing OpenGL ES backend; no existing raylib draw calls are redirected. The overlay avoids copying the upstream source tree and preserves the existing font security and viewport patches.

Implemented: SDL Metal view attachment (requires SDL_WINDOW_METAL, never an OpenGL window), drawable presentation, offscreen RGBA targets and depth, persistent immutable vertex/index buffers, RGBA textures, cached default pipelines, clip-depth conversion, alpha blending, readback and a GPU smoke test. All calls belong to the render thread; SDL view operations belong to the main thread. The window must outlive the context. The caller must provide valid buffer sizes and destroy texture/mesh handles. Dynamic geometry can currently be replaced by creating a new immutable mesh. This is not a production-ready fork.

macOS GPU test:
```sh
cmake -S framework/raylib-metal -B build-metal
cmake --build build-metal
ctest --test-dir build-metal --output-on-failure
```

The test must run where a Metal device is available. iOS game rendering remains GLES until the following are implemented: replacement rlgl batch/matrix/state and resource interfaces, raylib SDL window creation and frame hooks, precompiled MSL variants for all game shaders, direct GL removal from engine/game, full render-target nesting and lighting, dynamic buffer rings, and device regression tests. No silent fallback or backend selection is exposed yet.

References: https://github.com/libsdl-org/SDL/blob/release-2.32.10/include/SDL_metal.h ; https://developer.apple.com/documentation/quartzcore/cametallayer ; https://developer.apple.com/documentation/metal/mtlrendercommandencoder?language=objc
