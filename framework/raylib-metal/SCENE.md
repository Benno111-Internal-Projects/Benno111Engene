# Shared game native Metal drawing (iOS)

This removes the framebuffer-copy compositor. The normal game uses its same
raylib/rlgl API, game callbacks, menus, save and input systems. The pinned
rlgl draw call sites route triangles, indexed triangles and lines into native
Metal meshes using the original CPU vertex buffer and texture uploads.
Textured vertex colors, MVP, diffuse tint, viewport, scissor, depth test/write
and alpha blending are supported. Static meshes are cached within a bounded
budget. The GL swap and GL draws are disabled in Metal mode. No GL framebuffer
is read or copied for presentation.

**Transitional limitation:** the standard raylib SDL window still creates an
EAGL context after the explicit shared-game Metal selection. GL resource
allocation, shader compilation, and state/uniform queries keep the normal
game API functional. The GL context is not used to draw or present the scene.
Removing this context requires replacing the remaining raylib resource and
state APIs. The standalone native diagnostic mode does not need GL.

Model and terrain use a native unlit base pass. Cubemaps, water effects,
blur, arbitrary unsupported shader passes, offscreen render targets, deferred
shading, instancing, compressed textures, partial texture updates, screen
capture, culling and non-alpha blend variants are unimplemented. Allocation
limits may omit objects. The profiler exposes native draw/primitive counts,
skipped/simplified draws and CPU encode time. It is not GPU duration.
Persistent native presentation errors return to selection, never GL fallback.
