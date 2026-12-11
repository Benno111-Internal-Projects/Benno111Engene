# Experimental native raylib Metal API

The original pinned raylib target continues to use GLES on iOS. The independent
`raylib-metal` target compiles the original raylib 5.5 shapes module against an
engine-owned native Metal implementation of its rlgl calls. No upstream OpenGL
renderer or context is used in this independent target. It is not a full
replacement library and is not linked into the game.

Supported subset: window/frame lifecycle on SDL iOS, Retina dimensions, frame
timing, original raylib 2D shapes, triangles/quads, pixel-width lines, vertex
colors, default unlit shader, matrix stacks, 3D camera setup, depth testing,
RGBA8 textures and basic textured drawing. The renderer batches contiguous
triangles with the same texture and matrices; lines currently flush the batch.
Lines crossing the camera plane are discarded, not clipped. Only initial
ClearBackground is supported. Dynamic meshes, text, file image loading, custom
shaders, render texture API, lighting, full input and audio are not integrated.
Unsupported functions are deliberately not supplied as no-op stubs.

Build the standalone native API on macOS:
```sh
cmake -S . -B build-metal -DBENNO111_BUILD_METAL_API=ON
cmake --build build-metal
ctest --test-dir build-metal --output-on-failure
```
Build the unsigned iOS sample (not the game):
```sh
cmake -S framework/raylib-metal -B build-ios-metal -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED=NO
cmake --build build-ios-metal --config Release --target raylib-metal-window
```
The iOS sample requires signing before device installation. The existing game
engine still compiles its original Metal foundation beside GLES. The standalone
target excludes font loading, so the existing raylib font security patch is
not bypassed for the game.

Sources: raylib 5.5 src/rshapes.c and src/rlgl.h, SDL 2.32.10 SDL_metal.h.
