# Raylib native Metal backend

The iOS raylib fork implements native Metal resource IDs, shader descriptors,
vertex state, texture uploads and batch/mesh submissions. No EAGL context
is needed for native mode. The same raylib high-level modules and game loop
are retained. Supported geometry is rendered by the native Metal encoder;
unsupported passes are omitted. The GLSL model and terrain contracts have
only a native unlit implementation. Arbitrary shaders, cubemaps, offscreen
targets, instancing, advanced blending, sampler modes, GPU skinning and
screen capture remain unsupported. The resource limits and draw counters
are diagnostic, not equivalent-quality performance measurements.

## Campaign visibility
Native forward shader variants now cover model/avatar lighting and camera
head clipping, maze texture repetition, lightmap layers, torch flicker and
flashlight, three terrain layers, elevation, normal lighting and underwater
distance fog, cubemap sky and a simplified animated translucent water pass.
The existing raylib uniform and sampler API feeds these variants. GPU
readback tests cover the maze ambient and full-light cases. These are native
implementations of the known game shader contracts, not arbitrary GLSL
translation. Render targets, mipmaps, advanced blending and deferred shading
remain outstanding. Device validation is required.

Native alpha, opaque, additive and the game's exact separate-channel iOS exposure blend are supported. Other custom modes remain unsupported.
