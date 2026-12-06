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

void EngineBeginWireLines(void)
{
    rlBegin(RL_LINES);
    // Zero does not select the default texture on programmable backends.
    rlSetTexture(rlGetTextureIdDefault());
}

void EngineDrawMeshEdges(Mesh mesh, Matrix transform,int maxTriangles)
{
    if (!mesh.vertices || mesh.triangleCount <= 0) return;
    // Explicit edges work on both desktop OpenGL and OpenGL ES.
    EngineBeginWireLines();
    rlColor4ub(104, 222, 255, 255);
    // Bound CPU line construction for densely tessellated meshes on mobile.
    int stride = maxTriangles > 0 ? 1 + (mesh.triangleCount - 1) / maxTriangles : 1;
    for (int triangle = 0; triangle < mesh.triangleCount; triangle += stride)
    {
        rlCheckRenderBatchLimit(6);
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
            rlVertex3f(a.x, a.y, a.z);
            rlVertex3f(b.x, b.y, b.z);
        }
    }
    rlEnd();
}

