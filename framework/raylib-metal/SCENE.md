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
