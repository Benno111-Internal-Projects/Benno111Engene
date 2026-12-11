# Metal compatibility presentation (iOS)

This hybrid backend is not OpenGL-to-Metal shader translation. The normal
raylib GLES renderer executes all scene, UI and side-mode drawing. The
pinned SDL swap hook then reads the completed UIKit drawable into reusable
RGBA staging memory and submits a native Metal textured quad to an overlay
CAMetalLayer on the same UIKit view. Touch, game state, audio, saves and
menus remain unchanged. The original GL swap is retained. The independent
native Metal experimental backend remains separate.

This bridge is an intentionally conservative correctness/debugging route,
not a performance optimization. Readback stalls the GL pipeline and texture
updates wait for the previous Metal GPU command buffer. The reported
readback and submit times are CPU wall time and include synchronization;
they are not GPU render time. Compare full normal vs compatibility mode
only to measure bridge overhead, not native scene GPU speed.

The compatibility overlay is disabled by default; only the explicit
hybrid selection starts it. Missing drawable or invalid allocation fails
safely; three successive rendering failures remove the overlay and visibly
return the game to regular GL (status FALLBACK). Stop before closing the
GL window. Multisampled drawables are unsupported, so the bridge refuses
rather than reading an unresolved framebuffer. No changes to the game
simulation or normal renderer's resources are required.
