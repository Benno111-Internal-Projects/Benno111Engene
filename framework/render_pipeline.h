#ifndef ENGINE_RENDER_PIPELINE_H
#define ENGINE_RENDER_PIPELINE_H
#include "raylib.h"
#include <stdint.h>

typedef struct EngineRenderView {
    Vector3 eye, forward, right, up;
    float tanX, tanY, clipX, clipY;
} EngineRenderView;
// Snapshot on graphics thread; intersection tests are CPU-only and worker-safe.
EngineRenderView EngineMakeRenderView(Camera3D camera,int width,int height);
bool EngineSphereInView(EngineRenderView view,Vector3 center,float radius);
bool EngineBoxInView(EngineRenderView view,BoundingBox bounds);
bool EngineBoundsInView(EngineRenderView view,BoundingBox bounds,float nearPlane,float farPlane);
typedef struct EngineMeshRange {
    const Mesh *mesh;
    float depth;
    int firstIndex,indexCount; // element units; zero count means entire mesh
} EngineMeshRange;
bool EngineCanDrawIndexedRanges(Shader shader);
void EngineSortMeshRanges(EngineMeshRange *ranges,int count);
int EngineCoalesceMeshRanges(EngineMeshRange *ranges,int count);
// Render-thread only, indexed uploaded meshes, identity world transform.
// Returns triangle count for external profiling. Texture count is 0..3.
unsigned int EngineDrawIndexedRanges(const EngineMeshRange *draws,int count,Material material,int textureCount);
bool EngineBuildWireQuad(Matrix mvp,Matrix inverse,int width,int height,Vector3 start,Vector3 end,float pixels,Vector3 quad[4]);
// Begin a line batch, submit segments and finish with rlEnd().
void EngineBeginWireLines(void);
void EngineWireSegment(Vector3 a,Vector3 b,Color color);
void EngineDrawWireLine(Vector3 a,Vector3 b,Color color);
void EngineDrawMeshEdges(Mesh mesh,Matrix transform,int maxTriangles);
void EngineDrawWireBox(BoundingBox box,Color color);
void EngineDrawWireCircle(Vector3 center,float radius,Vector3 axis,float angle,Color color);
void EngineDrawWireSphere(Vector3 center,float radius,int rings,int slices,Color color);
void EngineDrawWireCylinder(Vector3 start,Vector3 end,float startRadius,float endRadius,int sides,Color color);
#endif
