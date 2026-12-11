#include "render_pipeline.h"
#include "raymath.h"
#include "rlgl.h"
#include <stdlib.h>
#include <stdint.h>

EngineRenderView EngineMakeRenderView(Camera3D camera,int width,int height)
{
    Vector3 forward = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
    Vector3 right = Vector3Normalize(Vector3CrossProduct(forward, camera.up));
    float tanY = tanf(camera.fovy * DEG2RAD * 0.5f);
    float tanX = tanY * width / (height > 0 ? height : 1);
    return (EngineRenderView){
        camera.position, forward, right, Vector3CrossProduct(right, forward),
        tanX, tanY, sqrtf(1 + tanX * tanX), sqrtf(1 + tanY * tanY),
    };
}

bool EngineSphereInView(EngineRenderView view, Vector3 center, float radius)
{
    Vector3 delta = Vector3Subtract(center, view.eye);
    float depth = Vector3DotProduct(delta, view.forward);
    return depth >= -radius &&
           fabsf(Vector3DotProduct(delta, view.right)) <= depth * view.tanX + radius * view.clipX &&
           fabsf(Vector3DotProduct(delta, view.up)) <= depth * view.tanY + radius * view.clipY;
}

bool EngineBoxInView(EngineRenderView view, BoundingBox box)
{
    return EngineSphereInView(view, Vector3Scale(Vector3Add(box.min, box.max), 0.5f),
                        Vector3Distance(box.min, box.max) * 0.5f);
}

static bool TerrainOutsidePlane(Vector3 normal, float offset, Vector3 center, Vector3 half)
{
    float reach = fabsf(normal.x) * half.x + fabsf(normal.y) * half.y + fabsf(normal.z) * half.z;
    return Vector3DotProduct(normal, center) + offset + reach < -0.001f;
}

bool EngineBoundsInView(EngineRenderView view, BoundingBox bounds, float nearPlane, float farPlane)
{
    Vector3 center = Vector3Subtract(Vector3Scale(Vector3Add(bounds.min, bounds.max), 0.5f), view.eye);
    Vector3 half = Vector3Scale(Vector3Subtract(bounds.max, bounds.min), 0.5f);
    Vector3 horizontal = Vector3Scale(view.forward, view.tanX);
    Vector3 vertical = Vector3Scale(view.forward, view.tanY);
    return !TerrainOutsidePlane(view.forward, -nearPlane, center, half) &&
           !TerrainOutsidePlane(Vector3Negate(view.forward), farPlane, center, half) &&
           !TerrainOutsidePlane(Vector3Add(horizontal, view.right), 0, center, half) &&
           !TerrainOutsidePlane(Vector3Subtract(horizontal, view.right), 0, center, half) &&
           !TerrainOutsidePlane(Vector3Add(vertical, view.up), 0, center, half) &&
           !TerrainOutsidePlane(Vector3Subtract(vertical, view.up), 0, center, half);
}

bool EngineCanDrawIndexedRanges(Shader shader)
{
    return !rlIsStereoRenderEnabled() && rlGetVersion() != RL_OPENGL_11 &&
           shader.id && shader.locs;
}

static int CompareTerrainDepth(const void *a, const void *b)
{
    float first = ((const EngineMeshRange *)a)->depth;
    float second = ((const EngineMeshRange *)b)->depth;
    return (first > second) - (first < second);
}

static int CompareVegetationRanges(const void *first, const void *second)
{
    const EngineMeshRange *a = first, *b = second;
    uintptr_t meshA = (uintptr_t)a->mesh, meshB = (uintptr_t)b->mesh;
    if (meshA != meshB) return (meshA > meshB) - (meshA < meshB);
    return (a->firstIndex > b->firstIndex) - (a->firstIndex < b->firstIndex);
}

void EngineSortMeshRanges(EngineMeshRange *ranges,int count)
{
    if(count>1)qsort(ranges,(size_t)count,sizeof(*ranges),CompareTerrainDepth);
}
int EngineCoalesceMeshRanges(EngineMeshRange *ranges,int count)
{
    if(count<2)return count;
    qsort(ranges,(size_t)count,sizeof(*ranges),CompareVegetationRanges);
    int batches=0;
    for(int i=0;i<count;++i){
        EngineMeshRange draw=ranges[i],*previous=batches?&ranges[batches-1]:NULL;
        if(previous&&previous->mesh==draw.mesh&&previous->indexCount>0&&draw.indexCount>0&&
           previous->firstIndex+previous->indexCount==draw.firstIndex)
            previous->indexCount+=draw.indexCount;
        else ranges[batches++]=draw;
    }
    return batches;
}
unsigned int EngineDrawIndexedRanges(const EngineMeshRange *draws, int count, Material material, int textureCount)
{
    if (count <= 0 || !EngineCanDrawIndexedRanges(material.shader) || !material.maps || textureCount < 0 || textureCount > 3) return 0;
    unsigned int triangles = 0;
    const Shader shader = material.shader;
    const int attributes[] = { SHADER_LOC_VERTEX_POSITION, SHADER_LOC_VERTEX_TEXCOORD01,
        SHADER_LOC_VERTEX_NORMAL, SHADER_LOC_VERTEX_COLOR };
    const int components[] = { 3, 2, 3, 4 };

    rlDrawRenderBatchActive();
    rlEnableShader(shader.id);
    Matrix modelView = MatrixMultiply(rlGetMatrixTransform(), rlGetMatrixModelview());
    rlSetUniformMatrix(shader.locs[SHADER_LOC_MATRIX_MVP], MatrixMultiply(modelView, rlGetMatrixProjection()));
    if (shader.locs[SHADER_LOC_MATRIX_NORMAL] >= 0)
        rlSetUniformMatrix(shader.locs[SHADER_LOC_MATRIX_NORMAL], MatrixIdentity());
    if (shader.locs[SHADER_LOC_COLOR_DIFFUSE] >= 0)
    {
        const float white[] = {1, 1, 1, 1};
        rlSetUniform(shader.locs[SHADER_LOC_COLOR_DIFFUSE], white, SHADER_UNIFORM_VEC4, 1);
    }
    for (int slot = 0; slot < textureCount; ++slot)
    {
        rlActiveTextureSlot(slot);
        rlEnableTexture(material.maps[MATERIAL_MAP_ALBEDO + slot].texture.id);
        if (shader.locs[SHADER_LOC_MAP_ALBEDO + slot] >= 0)
            rlSetUniform(shader.locs[SHADER_LOC_MAP_ALBEDO + slot], &slot, SHADER_UNIFORM_INT, 1);
    }

    bool usedBuffers = false;
    const Mesh *bound = NULL;
    for (int i = 0; i < count; ++i)
    {
        const Mesh *mesh = draws[i].mesh;
        if (!mesh || !mesh->vboId || !mesh->vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_INDICES] || draws[i].firstIndex < 0 || draws[i].indexCount < 0 || draws[i].firstIndex > 3 * mesh->triangleCount || (draws[i].indexCount ? draws[i].indexCount > 3 * mesh->triangleCount - draws[i].firstIndex : draws[i].firstIndex != 0)) continue;
        if (mesh != bound && (!mesh->vaoId || !rlEnableVertexArray(mesh->vaoId)))
        {
            rlDisableVertexArray();
            usedBuffers = true;
            for (int j = 0; j < 4; ++j)
            {
                int location = shader.locs[attributes[j]];
                if (location < 0) continue;
                bool color = j == 3;
                rlEnableVertexBuffer(mesh->vboId[j]);
                rlSetVertexAttribute(location, components[j], color ? RL_UNSIGNED_BYTE : RL_FLOAT, color, 0, 0);
                rlEnableVertexAttribute(location);
            }
            rlEnableVertexBufferElement(mesh->vboId[RL_DEFAULT_SHADER_ATTRIB_LOCATION_INDICES]);
        }
        bound = mesh;
        int elements = draws[i].indexCount ? draws[i].indexCount : 3 * mesh->triangleCount;
        // The last argument is a byte offset into the bound index buffer.
        const void *offset = (const void *)(uintptr_t)(draws[i].firstIndex * sizeof(unsigned short));
        rlDrawVertexArrayElements(0, elements, offset);
        triangles += (unsigned int)(elements / 3);
    }

    rlDisableVertexArray();
    if (usedBuffers)
        for (int i = 0; i < 4; ++i)
            if (shader.locs[attributes[i]] >= 0) rlDisableVertexAttribute(shader.locs[attributes[i]]);
    rlDisableVertexBuffer();
    rlDisableVertexBufferElement();
    for (int slot = textureCount - 1; slot >= 0; --slot)
    {
        rlActiveTextureSlot(slot);
        rlDisableTexture();
    }
    rlDisableShader();
    return triangles;
}

// Clip in homogeneous coordinates before expanding a line to a pixel-width quad.
static Vector4 WireTransform(Vector4 p,Matrix m)
{
    return (Vector4){m.m0*p.x+m.m4*p.y+m.m8*p.z+m.m12*p.w,
                     m.m1*p.x+m.m5*p.y+m.m9*p.z+m.m13*p.w,
                     m.m2*p.x+m.m6*p.y+m.m10*p.z+m.m14*p.w,
                     m.m3*p.x+m.m7*p.y+m.m11*p.z+m.m15*p.w};
}
static Vector4 WireLerp(Vector4 a,Vector4 b,float t)
{
    return (Vector4){a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t,a.w+(b.w-a.w)*t};
}
bool EngineBuildWireQuad(Matrix mvp,Matrix inverse,int width,int height,Vector3 start,Vector3 end,float pixels,Vector3 quad[4])
{
    if(width<=0||height<=0||pixels<=0||!quad)return false;
    Vector4 a=WireTransform((Vector4){start.x,start.y,start.z,1},mvp);
    Vector4 b=WireTransform((Vector4){end.x,end.y,end.z,1},mvp);
    const float fa[]={a.w+a.x,a.w-a.x,a.w+a.y,a.w-a.y,a.w+a.z,a.w-a.z,a.w-.00001f};
    const float fb[]={b.w+b.x,b.w-b.x,b.w+b.y,b.w-b.y,b.w+b.z,b.w-b.z,b.w-.00001f};
    float lo=0,hi=1;
    for(int i=0;i<7;++i){
        if(fa[i]<0&&fb[i]<0)return false;
        if(fa[i]<0)lo=fmaxf(lo,fa[i]/(fa[i]-fb[i]));
        else if(fb[i]<0)hi=fminf(hi,fa[i]/(fa[i]-fb[i]));
    }
    if(lo>=hi)return false;
    Vector4 ca=WireLerp(a,b,lo),cb=WireLerp(a,b,hi);
    if(ca.w<=0||cb.w<=0)return false;
    float dx=(cb.x/cb.w-ca.x/ca.w)*width;
    float dy=(cb.y/cb.w-ca.y/ca.w)*height;
    float length=sqrtf(dx*dx+dy*dy);
    if(!(length>.00001f))return false;
    float nx=-dy/length*pixels/width,ny=dx/length*pixels/height;
    Vector4 points[]={ca,cb,cb,ca};
    for(int i=0;i<4;++i){
        float sign=i<2?-1.0f:1.0f;
        points[i].x+=sign*nx*points[i].w;
        points[i].y+=sign*ny*points[i].w;
        Vector4 p=WireTransform(points[i],inverse);
        if(fabsf(p.w)<.000001f)return false;
        quad[i]=(Vector3){p.x/p.w,p.y/p.w,p.z/p.w};
        if(!isfinite(quad[i].x)||!isfinite(quad[i].y)||!isfinite(quad[i].z))return false;
    }
    return true;
}

#if defined(RENDER_FRAMEWORK_MOBILE)
static Matrix wireMvp,wireInverse;
static int wireWidth,wireHeight;
#endif
void EngineBeginWireLines(void)
{
#if defined(RENDER_FRAMEWORK_MOBILE)
    wireMvp=MatrixMultiply(MatrixMultiply(rlGetMatrixTransform(),rlGetMatrixModelview()),rlGetMatrixProjection());
    wireInverse=MatrixInvert(wireMvp);
    // rlgl's framebuffer dimensions can describe the default surface even
    // while rendering into a smaller offscreen target. The render dimensions
    // track the active raylib render texture and physical display scaling.
    wireWidth=GetRenderWidth();
    wireHeight=GetRenderHeight();
    if(wireWidth<=0||wireHeight<=0){
        wireWidth=rlGetFramebufferWidth();
        wireHeight=rlGetFramebufferHeight();
    }
    rlBegin(RL_TRIANGLES);
#else
    rlBegin(RL_LINES);
#endif
    // Zero does not select the default texture on programmable backends.
    rlSetTexture(rlGetTextureIdDefault());
    rlTexCoord2f(0,0);
}

void EngineWireSegment(Vector3 a,Vector3 b,Color color)
{
#if defined(RENDER_FRAMEWORK_MOBILE)
    Vector3 quad[4];
    if(!EngineBuildWireQuad(wireMvp,wireInverse,wireWidth,wireHeight,a,b,1.5f,quad))return;
    static const int indices[]={0,1,2,0,2,3};
    rlCheckRenderBatchLimit(6);
    rlBegin(RL_TRIANGLES);
    rlSetTexture(rlGetTextureIdDefault());
    rlColor4ub(color.r,color.g,color.b,color.a);
    rlTexCoord2f(0,0);
    for(int i=0;i<6;++i){
        Vector3 p=quad[indices[i]];
        rlVertex3f(p.x,p.y,p.z);
    }
#else
    rlCheckRenderBatchLimit(2);
    rlBegin(RL_LINES);
    rlSetTexture(rlGetTextureIdDefault());
    rlColor4ub(color.r,color.g,color.b,color.a);
    rlTexCoord2f(0,0);
    rlVertex3f(a.x,a.y,a.z);
    rlVertex3f(b.x,b.y,b.z);
#endif
}
void EngineDrawWireLine(Vector3 a,Vector3 b,Color color)
{
    EngineBeginWireLines();
    EngineWireSegment(a,b,color);
    rlEnd();
}

void EngineDrawMeshEdges(Mesh mesh, Matrix transform,int maxTriangles)
{
    if (!mesh.vertices || mesh.triangleCount <= 0) return;
    // Explicit edges work on both desktop OpenGL and OpenGL ES.
    EngineBeginWireLines();
    // Bound CPU line construction for densely tessellated meshes on mobile.
    int stride = maxTriangles > 0 ? 1 + (mesh.triangleCount - 1) / maxTriangles : 1;
    for (int triangle = 0; triangle < mesh.triangleCount; triangle += stride)
    {
        Vector3 corners[3];
        for (int corner = 0; corner < 3; ++corner)
        {
            int vertex = triangle * 3 + corner;
            if (mesh.indices) vertex = mesh.indices[vertex];
            const float *point = &mesh.vertices[vertex * 3];
            corners[corner] = Vector3Transform((Vector3){ point[0], point[1], point[2] }, transform);
        }
        for (int edge = 0; edge < 3; ++edge)
        {
            Vector3 a = corners[edge], b = corners[(edge + 1) % 3];
            EngineWireSegment(a,b,(Color){104,222,255,255});
        }
    }
    rlEnd();
}


void EngineDrawWireBox(BoundingBox box,Color color)
{
#if defined(RENDER_FRAMEWORK_MOBILE)
    Vector3 p[8];
    for(int i=0;i<8;++i)p[i]=(Vector3){i&1?box.max.x:box.min.x,i&2?box.max.y:box.min.y,i&4?box.max.z:box.min.z};
    EngineBeginWireLines();
    for(int i=0;i<8;++i)for(int bit=1;bit<=4;bit*=2)if(!(i&bit))EngineWireSegment(p[i],p[i|bit],color);
    rlEnd();
#else
    DrawBoundingBox(box,color);
#endif
}
void EngineDrawWireCircle(Vector3 center,float radius,Vector3 axis,float angle,Color color)
{
#if defined(RENDER_FRAMEWORK_MOBILE)
    if(radius<=0)return;
    Matrix rotation=MatrixRotate(axis,angle*DEG2RAD);
    EngineBeginWireLines();
    for(int i=0;i<36;++i){
        float a=i*2*PI/36,b=(i+1)*2*PI/36;
        Vector3 p=Vector3Transform((Vector3){cosf(a)*radius,sinf(a)*radius,0},rotation);
        Vector3 q=Vector3Transform((Vector3){cosf(b)*radius,sinf(b)*radius,0},rotation);
        EngineWireSegment(Vector3Add(center,p),Vector3Add(center,q),color);
    }
    rlEnd();
#else
    DrawCircle3D(center,radius,axis,angle,color);
#endif
}
#if defined(RENDER_FRAMEWORK_MOBILE)
static Vector3 WireSpherePoint(Vector3 c,float radius,float latitude,float longitude)
{
    float ring=cosf(latitude)*radius;
    return Vector3Add(c,(Vector3){ring*cosf(longitude),radius*sinf(latitude),ring*sinf(longitude)});
}
#endif
void EngineDrawWireSphere(Vector3 center,float radius,int rings,int slices,Color color)
{
#if defined(RENDER_FRAMEWORK_MOBILE)
    if(radius<=0)return;
    if(rings<2)rings=2;
    if(slices<3)slices=3;
    EngineBeginWireLines();
    for(int i=0;i<=rings;++i){
        float lat=-PI*.5f+PI*i/rings;
        for(int j=0;j<slices;++j){
            float lon=2*PI*j/slices,next=2*PI*(j+1)/slices;
            Vector3 p=WireSpherePoint(center,radius,lat,lon);
            if(i>0&&i<rings)EngineWireSegment(p,WireSpherePoint(center,radius,lat,next),color);
            if(i<rings)EngineWireSegment(p,WireSpherePoint(center,radius,lat+PI/rings,lon),color);
        }
    }
    rlEnd();
#else
    DrawSphereWires(center,radius,rings,slices,color);
#endif
}
void EngineDrawWireCylinder(Vector3 start,Vector3 end,float startRadius,float endRadius,int sides,Color color)
{
#if defined(RENDER_FRAMEWORK_MOBILE)
    Vector3 direction=Vector3Subtract(end,start);
    if(Vector3LengthSqr(direction)<.000001f)return;
    if(sides<3)sides=3;
    direction=Vector3Normalize(direction);
    Vector3 ref=fabsf(direction.y)<.9f?(Vector3){0,1,0}:(Vector3){1,0,0};
    Vector3 u=Vector3Normalize(Vector3CrossProduct(direction,ref)),v=Vector3CrossProduct(direction,u);
    EngineBeginWireLines();
    for(int i=0;i<sides;++i){
        float a=2*PI*i/sides,b=2*PI*(i+1)/sides;
        Vector3 r=Vector3Add(Vector3Scale(u,cosf(a)),Vector3Scale(v,sinf(a)));
        Vector3 s=Vector3Add(Vector3Scale(u,cosf(b)),Vector3Scale(v,sinf(b)));
        Vector3 p=Vector3Add(start,Vector3Scale(r,startRadius)),q=Vector3Add(end,Vector3Scale(r,endRadius));
        if(startRadius>0)EngineWireSegment(p,Vector3Add(start,Vector3Scale(s,startRadius)),color);
        if(endRadius>0)EngineWireSegment(q,Vector3Add(end,Vector3Scale(s,endRadius)),color);
        EngineWireSegment(p,q,color);
    }
    rlEnd();
#else
    DrawCylinderWiresEx(start,end,startRadius,endRadius,sides,color);
#endif
}
