# Pinned raylib 5.5 native renderer fork. Apply explicit API dispatch, not GL interception.
get_target_property(raylib_source_dir raylib SOURCE_DIR)
function(benno_metal_replace var old new)
    string(FIND "${${var}}" "${old}" offset)
    if(offset EQUAL -1)
        message(FATAL_ERROR "raylib 5.5 native Metal patch anchor missing: ${old}")
    endif()
    string(REPLACE "${old}" "${new}" value "${${var}}")
    set(${var} "${value}" PARENT_SCOPE)
endfunction()
set(rlgl "${raylib_source_dir}/rlgl.h")
file(READ "${rlgl}" source)
if(source MATCHES "BENNO_METAL_NATIVE_SUBMISSION")
    message(FATAL_ERROR "Remove the old patched raylib source cache before configuring the native backend")
endif()
if(NOT source MATCHES "RL_METAL +// Native Metal")
    benno_metal_replace(source [==[RL_OPENGL_ES_30             // OpenGL ES 3.0 (GLSL 300 es)]==] [==[RL_OPENGL_ES_30,            // OpenGL ES 3.0 (GLSL 300 es)
    RL_METAL                   // Native Metal (iOS fork)]==])
    benno_metal_replace(source [==[RLAPI int rlGetVersion(void);                           // Get current OpenGL version]==] [==[RLAPI int rlGetVersion(void);                           // Get current OpenGL version
RLAPI bool rlSetGraphicsBackend(int backend); // Select before InitWindow (iOS fork)]==])
    benno_metal_replace(source [==[#include <stdlib.h>                     // Required for: malloc(), free()]==] [==[#include "rl_metal_scene.h"
#include <stdlib.h>                     // Required for: malloc(), free()]==])
    benno_metal_replace(source [==[int rlGetVersion(void)
{]==] [==[bool rlSetGraphicsBackend(int backend)
{
    if (IsWindowReady()) return false;
    if (backend == RL_METAL) return rlMetalSceneConfigure();
    if (backend != RL_OPENGL_ES_20) return false;
    rlMetalSceneStop();
    return true;
}
int rlGetVersion(void)
{
    if (rlMetalSceneActive()) return RL_METAL;]==])
    benno_metal_replace(source [==[void rlglInit(int width, int height)
{]==] [==[void rlglInit(int width, int height)
{
    if (rlMetalSceneActive()) { memset(&RLGL, 0, sizeof(RLGL));
        const unsigned char white[4]={255,255,255,255};
        RLGL.State.defaultTextureId=rlLoadTexture(white,1,1,RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8,1);
        RLGL.State.defaultShaderId=rlMetalSceneLoadShader(NULL,NULL);
        RLGL.State.defaultShaderLocs=(int *)RL_CALLOC(RL_MAX_SHADER_LOCATIONS,sizeof(int));
        for(int i=0;i<RL_MAX_SHADER_LOCATIONS;i++)RLGL.State.defaultShaderLocs[i]=-1;
        RLGL.State.defaultShaderLocs[RL_SHADER_LOC_VERTEX_POSITION]=0;
        RLGL.State.defaultShaderLocs[RL_SHADER_LOC_VERTEX_TEXCOORD01]=1;
        RLGL.State.defaultShaderLocs[RL_SHADER_LOC_VERTEX_NORMAL]=2;
        RLGL.State.defaultShaderLocs[RL_SHADER_LOC_VERTEX_COLOR]=3;
        RLGL.State.defaultShaderLocs[RL_SHADER_LOC_MATRIX_MVP]=rlMetalSceneUniformLocation(RLGL.State.defaultShaderId,"mvp");
        RLGL.State.defaultShaderLocs[RL_SHADER_LOC_COLOR_DIFFUSE]=rlMetalSceneUniformLocation(RLGL.State.defaultShaderId,"colDiffuse");
        RLGL.State.defaultShaderLocs[RL_SHADER_LOC_MAP_DIFFUSE]=rlMetalSceneUniformLocation(RLGL.State.defaultShaderId,"texture0");
        RLGL.State.currentShaderId=RLGL.State.defaultShaderId;
        RLGL.State.currentShaderLocs=RLGL.State.defaultShaderLocs;
        RLGL.defaultBatch=rlLoadRenderBatch(RL_DEFAULT_BATCH_BUFFERS,RL_DEFAULT_BATCH_BUFFER_ELEMENTS);
        RLGL.currentBatch=&RLGL.defaultBatch;
        for(int i=0;i<RL_MAX_MATRIX_STACK_SIZE;i++)RLGL.State.stack[i]=rlMatrixIdentity();
        RLGL.State.transform=RLGL.State.modelview=RLGL.State.projection=rlMatrixIdentity();
        RLGL.State.currentMatrix=&RLGL.State.modelview;
        RLGL.State.currentMatrixMode=RL_MODELVIEW;
        RLGL.State.colorr=RLGL.State.colorg=RLGL.State.colorb=RLGL.State.colora=255;
        RLGL.State.normalz=1;
        RLGL.State.framebufferWidth=width;RLGL.State.framebufferHeight=height;
        RLGL.State.currentBlendMode=RL_BLEND_ALPHA;
        return; }
]==])
    benno_metal_replace(source [==[void rlglClose(void)
{]==] [==[void rlglClose(void)
{
    if (rlMetalSceneActive()) { rlUnloadRenderBatch(RLGL.defaultBatch);
        rlMetalSceneDeleteShader(RLGL.State.defaultShaderId);
        rlMetalSceneDeleteTexture(RLGL.State.defaultTextureId);
        RL_FREE(RLGL.State.defaultShaderLocs);
        memset(&RLGL,0,sizeof(RLGL));return; }
]==])
    benno_metal_replace(source [==[void rlLoadExtensions(void *loader)
{]==] [==[void rlLoadExtensions(void *loader)
{
    if (rlMetalSceneActive()) { return; }
]==])
    benno_metal_replace(source [==[    // Upload to GPU (VRAM) vertex data and initialize VAOs/VBOs
    //--------------------------------------------------------------------------------------------
    for (int i = 0; i < numBuffers; i++)
    {
        if (RLGL.ExtSupported.vao)
        {
            // Initialize Quads VAO
            glGenVertexArrays(1, &batch.vertexBuffer[i].vaoId);
            glBindVertexArray(batch.vertexBuffer[i].vaoId);
        }

        // Quads - Vertex buffers binding and attributes enable
        // Vertex position buffer (shader-location = 0)
        glGenBuffers(1, &batch.vertexBuffer[i].vboId[0]);
        glBindBuffer(GL_ARRAY_BUFFER, batch.vertexBuffer[i].vboId[0]);
        glBufferData(GL_ARRAY_BUFFER, bufferElements*3*4*sizeof(float), batch.vertexBuffer[i].vertices, GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(RLGL.State.currentShaderLocs[RL_SHADER_LOC_VERTEX_POSITION]);
        glVertexAttribPointer(RLGL.State.currentShaderLocs[RL_SHADER_LOC_VERTEX_POSITION], 3, GL_FLOAT, 0, 0, 0);

        // Vertex texcoord buffer (shader-location = 1)
        glGenBuffers(1, &batch.vertexBuffer[i].vboId[1]);
        glBindBuffer(GL_ARRAY_BUFFER, batch.vertexBuffer[i].vboId[1]);
        glBufferData(GL_ARRAY_BUFFER, bufferElements*2*4*sizeof(float), batch.vertexBuffer[i].texcoords, GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(RLGL.State.currentShaderLocs[RL_SHADER_LOC_VERTEX_TEXCOORD01]);
        glVertexAttribPointer(RLGL.State.currentShaderLocs[RL_SHADER_LOC_VERTEX_TEXCOORD01], 2, GL_FLOAT, 0, 0, 0);

        // Vertex normal buffer (shader-location = 2)
        glGenBuffers(1, &batch.vertexBuffer[i].vboId[2]);
        glBindBuffer(GL_ARRAY_BUFFER, batch.vertexBuffer[i].vboId[2]);
        glBufferData(GL_ARRAY_BUFFER, bufferElements*3*4*sizeof(float), batch.vertexBuffer[i].normals, GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(RLGL.State.currentShaderLocs[RL_SHADER_LOC_VERTEX_NORMAL]);
        glVertexAttribPointer(RLGL.State.currentShaderLocs[RL_SHADER_LOC_VERTEX_NORMAL], 3, GL_FLOAT, 0, 0, 0);

        // Vertex color buffer (shader-location = 3)
        glGenBuffers(1, &batch.vertexBuffer[i].vboId[3]);
        glBindBuffer(GL_ARRAY_BUFFER, batch.vertexBuffer[i].vboId[3]);
        glBufferData(GL_ARRAY_BUFFER, bufferElements*4*4*sizeof(unsigned char), batch.vertexBuffer[i].colors, GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(RLGL.State.currentShaderLocs[RL_SHADER_LOC_VERTEX_COLOR]);
        glVertexAttribPointer(RLGL.State.currentShaderLocs[RL_SHADER_LOC_VERTEX_COLOR], 4, GL_UNSIGNED_BYTE, GL_TRUE, 0, 0);

        // Fill index buffer
        glGenBuffers(1, &batch.vertexBuffer[i].vboId[4]);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, batch.vertexBuffer[i].vboId[4]);
#if defined(GRAPHICS_API_OPENGL_33)
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, bufferElements*6*sizeof(int), batch.vertexBuffer[i].indices, GL_STATIC_DRAW);
#endif
#if defined(GRAPHICS_API_OPENGL_ES2)
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, bufferElements*6*sizeof(short), batch.vertexBuffer[i].indices, GL_STATIC_DRAW);
#endif
    }

    TRACELOG(RL_LOG_INFO, "RLGL: Render batch vertex buffers loaded successfully in VRAM (GPU)");

    // Unbind the current VAO
    if (RLGL.ExtSupported.vao) glBindVertexArray(0);
    //--------------------------------------------------------------------------------------------

]==] [==[    if (!rlMetalSceneActive()) {
    // Upload to GPU (VRAM) vertex data and initialize VAOs/VBOs
    //--------------------------------------------------------------------------------------------
    for (int i = 0; i < numBuffers; i++)
    {
        if (RLGL.ExtSupported.vao)
        {
            // Initialize Quads VAO
            glGenVertexArrays(1, &batch.vertexBuffer[i].vaoId);
            glBindVertexArray(batch.vertexBuffer[i].vaoId);
        }

        // Quads - Vertex buffers binding and attributes enable
        // Vertex position buffer (shader-location = 0)
        glGenBuffers(1, &batch.vertexBuffer[i].vboId[0]);
        glBindBuffer(GL_ARRAY_BUFFER, batch.vertexBuffer[i].vboId[0]);
        glBufferData(GL_ARRAY_BUFFER, bufferElements*3*4*sizeof(float), batch.vertexBuffer[i].vertices, GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(RLGL.State.currentShaderLocs[RL_SHADER_LOC_VERTEX_POSITION]);
        glVertexAttribPointer(RLGL.State.currentShaderLocs[RL_SHADER_LOC_VERTEX_POSITION], 3, GL_FLOAT, 0, 0, 0);

        // Vertex texcoord buffer (shader-location = 1)
        glGenBuffers(1, &batch.vertexBuffer[i].vboId[1]);
        glBindBuffer(GL_ARRAY_BUFFER, batch.vertexBuffer[i].vboId[1]);
        glBufferData(GL_ARRAY_BUFFER, bufferElements*2*4*sizeof(float), batch.vertexBuffer[i].texcoords, GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(RLGL.State.currentShaderLocs[RL_SHADER_LOC_VERTEX_TEXCOORD01]);
        glVertexAttribPointer(RLGL.State.currentShaderLocs[RL_SHADER_LOC_VERTEX_TEXCOORD01], 2, GL_FLOAT, 0, 0, 0);

        // Vertex normal buffer (shader-location = 2)
        glGenBuffers(1, &batch.vertexBuffer[i].vboId[2]);
        glBindBuffer(GL_ARRAY_BUFFER, batch.vertexBuffer[i].vboId[2]);
        glBufferData(GL_ARRAY_BUFFER, bufferElements*3*4*sizeof(float), batch.vertexBuffer[i].normals, GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(RLGL.State.currentShaderLocs[RL_SHADER_LOC_VERTEX_NORMAL]);
        glVertexAttribPointer(RLGL.State.currentShaderLocs[RL_SHADER_LOC_VERTEX_NORMAL], 3, GL_FLOAT, 0, 0, 0);

        // Vertex color buffer (shader-location = 3)
        glGenBuffers(1, &batch.vertexBuffer[i].vboId[3]);
        glBindBuffer(GL_ARRAY_BUFFER, batch.vertexBuffer[i].vboId[3]);
        glBufferData(GL_ARRAY_BUFFER, bufferElements*4*4*sizeof(unsigned char), batch.vertexBuffer[i].colors, GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(RLGL.State.currentShaderLocs[RL_SHADER_LOC_VERTEX_COLOR]);
        glVertexAttribPointer(RLGL.State.currentShaderLocs[RL_SHADER_LOC_VERTEX_COLOR], 4, GL_UNSIGNED_BYTE, GL_TRUE, 0, 0);

        // Fill index buffer
        glGenBuffers(1, &batch.vertexBuffer[i].vboId[4]);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, batch.vertexBuffer[i].vboId[4]);
#if defined(GRAPHICS_API_OPENGL_33)
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, bufferElements*6*sizeof(int), batch.vertexBuffer[i].indices, GL_STATIC_DRAW);
#endif
#if defined(GRAPHICS_API_OPENGL_ES2)
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, bufferElements*6*sizeof(short), batch.vertexBuffer[i].indices, GL_STATIC_DRAW);
#endif
    }

    TRACELOG(RL_LOG_INFO, "RLGL: Render batch vertex buffers loaded successfully in VRAM (GPU)");

    // Unbind the current VAO
    if (RLGL.ExtSupported.vao) glBindVertexArray(0);
    //--------------------------------------------------------------------------------------------

    } else {
        for (int i=0;i<numBuffers;i++) {
            batch.vertexBuffer[i].vaoId=0;
            memset(batch.vertexBuffer[i].vboId,0,sizeof(batch.vertexBuffer[i].vboId));
        }
    }

]==])
    benno_metal_replace(source [==[void rlUnloadRenderBatch(rlRenderBatch batch)
{]==] [==[void rlUnloadRenderBatch(rlRenderBatch batch)
{
    if (rlMetalSceneActive()) { for(int i=0;i<batch.bufferCount;i++){
            RL_FREE(batch.vertexBuffer[i].vertices);RL_FREE(batch.vertexBuffer[i].texcoords);
            RL_FREE(batch.vertexBuffer[i].normals);RL_FREE(batch.vertexBuffer[i].colors);
            RL_FREE(batch.vertexBuffer[i].indices);
        }
        RL_FREE(batch.vertexBuffer);RL_FREE(batch.draws);return; }
]==])
    benno_metal_replace(source [==[void rlDrawRenderBatch(rlRenderBatch *batch)
{]==] [==[void rlDrawRenderBatch(rlRenderBatch *batch)
{
    if (rlMetalSceneActive()) { if(!batch||!batch->vertexBuffer||!batch->draws)return;
        rlVertexBuffer *v=&batch->vertexBuffer[batch->currentBuffer];
        Matrix mvp=rlMatrixMultiply(RLGL.State.modelview,RLGL.State.projection);
        if(!RLGL.State.stereoRender){
            for(int i=0,offset=0;i<batch->drawCounter;i++){
                rlDrawCall *d=&batch->draws[i];
                if(d->vertexCount>0&&offset>=0&&offset<=RLGL.State.vertexCounter&&d->vertexCount<=RLGL.State.vertexCounter-offset)
                    rlMetalSceneBatch(v->vertices,v->texcoords,v->normals,v->colors,offset,d->vertexCount,d->mode,d->textureId,RLGL.State.currentShaderId,rlMatrixToFloat(mvp));
                offset+=d->vertexCount+d->vertexAlignment;
            }
        }else rlMetalSceneSkip();
        RLGL.State.vertexCounter=0;batch->currentDepth=-1;
        for(int i=0;i<RL_DEFAULT_BATCH_DRAWCALLS;i++){
            batch->draws[i].mode=RL_QUADS;batch->draws[i].vertexCount=0;batch->draws[i].vertexAlignment=0;
            batch->draws[i].textureId=RLGL.State.defaultTextureId;
        }
        memset(RLGL.State.activeTextureId,0,sizeof(RLGL.State.activeTextureId));
        batch->drawCounter=1;batch->currentBuffer=(batch->currentBuffer+1)%batch->bufferCount;
        return; }
]==])
    benno_metal_replace(source [==[void rlViewport(int x, int y, int width, int height)
{]==] [==[void rlViewport(int x, int y, int width, int height)
{
    if (rlMetalSceneActive()) { rlMetalSceneViewport(x,y,width,height);return; }
]==])
    benno_metal_replace(source [==[void rlActiveTextureSlot(int slot)
{]==] [==[void rlActiveTextureSlot(int slot)
{
    if (rlMetalSceneActive()) { rlMetalSceneTextureSlot(slot);return; }
]==])
    benno_metal_replace(source [==[void rlEnableTexture(unsigned int id)
{]==] [==[void rlEnableTexture(unsigned int id)
{
    if (rlMetalSceneActive()) { rlMetalSceneBindTexture(id);return; }
]==])
    benno_metal_replace(source [==[void rlDisableTexture(void)
{]==] [==[void rlDisableTexture(void)
{
    if (rlMetalSceneActive()) { rlMetalSceneBindTexture(0);return; }
]==])
    benno_metal_replace(source [==[void rlEnableTextureCubemap(unsigned int id)
{]==] [==[void rlEnableTextureCubemap(unsigned int id)
{
    if (rlMetalSceneActive()) { rlMetalSceneBindTexture(id);return; }
]==])
    benno_metal_replace(source [==[void rlDisableTextureCubemap(void)
{]==] [==[void rlDisableTextureCubemap(void)
{
    if (rlMetalSceneActive()) { rlMetalSceneBindTexture(0);return; }
]==])
    benno_metal_replace(source [==[void rlTextureParameters(unsigned int id, int param, int value)
{]==] [==[void rlTextureParameters(unsigned int id, int param, int value)
{
    if (rlMetalSceneActive()) { rlMetalSceneTextureParameters(id,param,value);return; }
]==])
    benno_metal_replace(source [==[void rlCubemapParameters(unsigned int id, int param, int value)
{]==] [==[void rlCubemapParameters(unsigned int id, int param, int value)
{
    if (rlMetalSceneActive()) { return; }
]==])
    benno_metal_replace(source [==[void rlEnableShader(unsigned int id)
{]==] [==[void rlEnableShader(unsigned int id)
{
    if (rlMetalSceneActive()) { rlMetalSceneBindShader(id);return; }
]==])
    benno_metal_replace(source [==[void rlDisableShader(void)
{]==] [==[void rlDisableShader(void)
{
    if (rlMetalSceneActive()) { rlMetalSceneBindShader(0);return; }
]==])
    benno_metal_replace(source [==[void rlEnableFramebuffer(unsigned int id)
{]==] [==[void rlEnableFramebuffer(unsigned int id)
{
    if (rlMetalSceneActive()) { rlMetalSceneFramebuffer(id);return; }
]==])
    benno_metal_replace(source [==[void rlDisableFramebuffer(void)
{]==] [==[void rlDisableFramebuffer(void)
{
    if (rlMetalSceneActive()) { rlMetalSceneFramebuffer(0);return; }
]==])
    benno_metal_replace(source [==[unsigned int rlGetActiveFramebuffer(void)
{]==] [==[unsigned int rlGetActiveFramebuffer(void)
{
    if (rlMetalSceneActive()) { return rlMetalSceneGetFramebuffer(); }
]==])
    benno_metal_replace(source [==[void rlBindFramebuffer(unsigned int target, unsigned int framebuffer)
{]==] [==[void rlBindFramebuffer(unsigned int target, unsigned int framebuffer)
{
    if (rlMetalSceneActive()) { rlMetalSceneFramebuffer(framebuffer);return; }
]==])
    benno_metal_replace(source [==[void rlBlitFramebuffer(int srcX, int srcY, int srcWidth, int srcHeight, int dstX, int dstY, int dstWidth, int dstHeight, int bufferMask)
{]==] [==[void rlBlitFramebuffer(int srcX, int srcY, int srcWidth, int srcHeight, int dstX, int dstY, int dstWidth, int dstHeight, int bufferMask)
{
    if (rlMetalSceneActive()) { rlMetalSceneSkip();return; }
]==])
    benno_metal_replace(source [==[void rlActiveDrawBuffers(int count)
{]==] [==[void rlActiveDrawBuffers(int count)
{
    if (rlMetalSceneActive()) { if(count!=1)rlMetalSceneSkip();return; }
]==])
    benno_metal_replace(source [==[void rlEnableColorBlend(void) {]==] [==[void rlEnableColorBlend(void) {
    if (rlMetalSceneActive()) { rlMetalSceneBlendEnabled(true);return; }
]==])
    benno_metal_replace(source [==[void rlDisableColorBlend(void) {]==] [==[void rlDisableColorBlend(void) {
    if (rlMetalSceneActive()) { rlMetalSceneBlendEnabled(false);return; }
]==])
    benno_metal_replace(source [==[void rlEnableDepthTest(void) {]==] [==[void rlEnableDepthTest(void) {
    if (rlMetalSceneActive()) { rlMetalSceneDepthTest(true);return; }
]==])
    benno_metal_replace(source [==[void rlDisableDepthTest(void) {]==] [==[void rlDisableDepthTest(void) {
    if (rlMetalSceneActive()) { rlMetalSceneDepthTest(false);return; }
]==])
    benno_metal_replace(source [==[void rlEnableDepthMask(void) {]==] [==[void rlEnableDepthMask(void) {
    if (rlMetalSceneActive()) { rlMetalSceneDepthWrite(true);return; }
]==])
    benno_metal_replace(source [==[void rlDisableDepthMask(void) {]==] [==[void rlDisableDepthMask(void) {
    if (rlMetalSceneActive()) { rlMetalSceneDepthWrite(false);return; }
]==])
    benno_metal_replace(source [==[void rlEnableBackfaceCulling(void) {]==] [==[void rlEnableBackfaceCulling(void) {
    if (rlMetalSceneActive()) { rlMetalSceneCullEnabled(true);return; }
]==])
    benno_metal_replace(source [==[void rlDisableBackfaceCulling(void) {]==] [==[void rlDisableBackfaceCulling(void) {
    if (rlMetalSceneActive()) { rlMetalSceneCullEnabled(false);return; }
]==])
    benno_metal_replace(source [==[void rlColorMask(bool r, bool g, bool b, bool a) {]==] [==[void rlColorMask(bool r, bool g, bool b, bool a) {
    if (rlMetalSceneActive()) { rlMetalSceneColorMask(r,g,b,a);return; }
]==])
    benno_metal_replace(source [==[void rlSetCullFace(int mode)
{]==] [==[void rlSetCullFace(int mode)
{
    if (rlMetalSceneActive()) { rlMetalSceneCullFace(mode);return; }
]==])
    benno_metal_replace(source [==[void rlEnableScissorTest(void) {]==] [==[void rlEnableScissorTest(void) {
    if (rlMetalSceneActive()) { rlMetalSceneScissorEnabled(true);return; }
]==])
    benno_metal_replace(source [==[void rlDisableScissorTest(void) {]==] [==[void rlDisableScissorTest(void) {
    if (rlMetalSceneActive()) { rlMetalSceneScissorEnabled(false);return; }
]==])
    benno_metal_replace(source [==[void rlScissor(int x, int y, int width, int height) {]==] [==[void rlScissor(int x, int y, int width, int height) {
    if (rlMetalSceneActive()) { rlMetalSceneScissor(x,y,width,height);return; }
]==])
    benno_metal_replace(source [==[void rlEnableWireMode(void)
{]==] [==[void rlEnableWireMode(void)
{
    if (rlMetalSceneActive()) { rlMetalSceneWireMode(true);return; }
]==])
    benno_metal_replace(source [==[void rlDisableWireMode(void)
{]==] [==[void rlDisableWireMode(void)
{
    if (rlMetalSceneActive()) { rlMetalSceneWireMode(false);return; }
]==])
    benno_metal_replace(source [==[void rlSetLineWidth(float width) {]==] [==[void rlSetLineWidth(float width) {
    if (rlMetalSceneActive()) { return; }
]==])
    benno_metal_replace(source [==[float rlGetLineWidth(void)
{]==] [==[float rlGetLineWidth(void)
{
    if (rlMetalSceneActive()) { return 1.0f; }
]==])
    benno_metal_replace(source [==[void rlClearColor(unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{]==] [==[void rlClearColor(unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
    if (rlMetalSceneActive()) { rlMetalSceneClearColor(r/255.f,g/255.f,b/255.f,a/255.f);return; }
]==])
    benno_metal_replace(source [==[void rlClearScreenBuffers(void)
{]==] [==[void rlClearScreenBuffers(void)
{
    if (rlMetalSceneActive()) { rlMetalSceneClear();return; }
]==])
    benno_metal_replace(source [==[void rlCheckErrors(void)
{]==] [==[void rlCheckErrors(void)
{
    if (rlMetalSceneActive()) { return; }
]==])
    benno_metal_replace(source [==[void rlSetBlendMode(int mode)
{]==] [==[void rlSetBlendMode(int mode)
{
    if (rlMetalSceneActive()) { if(RLGL.State.currentBlendMode!=mode||RLGL.State.glCustomBlendModeModified){
        rlDrawRenderBatch(RLGL.currentBatch);
        RLGL.State.currentBlendMode=mode;
        int nativeMode=mode;
        if(mode==RL_BLEND_CUSTOM_SEPARATE&&
            (RLGL.State.glBlendSrcFactorRGB!=RL_DST_COLOR||RLGL.State.glBlendDestFactorRGB!=RL_ONE||
             RLGL.State.glBlendSrcFactorAlpha!=RL_ZERO||RLGL.State.glBlendDestFactorAlpha!=RL_ONE||
             RLGL.State.glBlendEquationRGB!=RL_FUNC_ADD||RLGL.State.glBlendEquationAlpha!=RL_FUNC_ADD))nativeMode=-1;
        rlMetalSceneBlendMode(nativeMode);RLGL.State.glCustomBlendModeModified=false;
    }return; }
]==])
    benno_metal_replace(source [==[unsigned int rlLoadTexture(const void *data, int width, int height, int format, int mipmapCount)
{]==] [==[unsigned int rlLoadTexture(const void *data, int width, int height, int format, int mipmapCount)
{
    if (rlMetalSceneActive()) { return rlMetalSceneLoadTexture(data,width,height,format); }
]==])
    benno_metal_replace(source [==[unsigned int rlLoadTextureDepth(int width, int height, bool useRenderBuffer)
{]==] [==[unsigned int rlLoadTextureDepth(int width, int height, bool useRenderBuffer)
{
    if (rlMetalSceneActive()) { return rlMetalSceneLoadDepth(width,height); }
]==])
    benno_metal_replace(source [==[unsigned int rlLoadTextureCubemap(const void *data, int size, int format, int mipmapCount)
{]==] [==[unsigned int rlLoadTextureCubemap(const void *data, int size, int format, int mipmapCount)
{
    if (rlMetalSceneActive()) { return rlMetalSceneLoadCubemap(data,size,format); }
]==])
    benno_metal_replace(source [==[void rlUpdateTexture(unsigned int id, int offsetX, int offsetY, int width, int height, int format, const void *data)
{]==] [==[void rlUpdateTexture(unsigned int id, int offsetX, int offsetY, int width, int height, int format, const void *data)
{
    if (rlMetalSceneActive()) { rlMetalSceneUpdateTexture(id,offsetX,offsetY,width,height,format,data);return; }
]==])
    benno_metal_replace(source [==[void rlUnloadTexture(unsigned int id)
{]==] [==[void rlUnloadTexture(unsigned int id)
{
    if (rlMetalSceneActive()) { rlMetalSceneDeleteTexture(id);return; }
]==])
    benno_metal_replace(source [==[void rlGenTextureMipmaps(unsigned int id, int width, int height, int format, int *mipmaps)
{]==] [==[void rlGenTextureMipmaps(unsigned int id, int width, int height, int format, int *mipmaps)
{
    if (rlMetalSceneActive()) { rlMetalSceneGenMipmaps(id,mipmaps);return; }
]==])
    benno_metal_replace(source [==[void *rlReadTexturePixels(unsigned int id, int width, int height, int format)
{]==] [==[void *rlReadTexturePixels(unsigned int id, int width, int height, int format)
{
    if (rlMetalSceneActive()) { return rlMetalSceneReadTexture(id,width,height,format); }
]==])
    benno_metal_replace(source [==[unsigned char *rlReadScreenPixels(int width, int height)
{]==] [==[unsigned char *rlReadScreenPixels(int width, int height)
{
    if (rlMetalSceneActive()) { rlMetalSceneSkip();return (width>0&&height>0&&width<=4096&&height<=4096)?RL_CALLOC((size_t)width*height,4):NULL; }
]==])
    benno_metal_replace(source [==[unsigned int rlLoadFramebuffer(void)
{]==] [==[unsigned int rlLoadFramebuffer(void)
{
    if (rlMetalSceneActive()) { return rlMetalSceneLoadFramebuffer(); }
]==])
    benno_metal_replace(source [==[void rlFramebufferAttach(unsigned int fboId, unsigned int texId, int attachType, int texType, int mipLevel)
{]==] [==[void rlFramebufferAttach(unsigned int fboId, unsigned int texId, int attachType, int texType, int mipLevel)
{
    if (rlMetalSceneActive()) { rlMetalSceneFramebufferAttach(fboId,texId,attachType,texType,mipLevel);return; }
]==])
    benno_metal_replace(source [==[bool rlFramebufferComplete(unsigned int id)
{]==] [==[bool rlFramebufferComplete(unsigned int id)
{
    if (rlMetalSceneActive()) { return rlMetalSceneFramebufferComplete(id); }
]==])
    benno_metal_replace(source [==[void rlUnloadFramebuffer(unsigned int id)
{]==] [==[void rlUnloadFramebuffer(unsigned int id)
{
    if (rlMetalSceneActive()) { rlMetalSceneDeleteFramebuffer(id);return; }
]==])
    benno_metal_replace(source [==[unsigned int rlLoadVertexBuffer(const void *buffer, int size, bool dynamic)
{]==] [==[unsigned int rlLoadVertexBuffer(const void *buffer, int size, bool dynamic)
{
    if (rlMetalSceneActive()) { return rlMetalSceneLoadBuffer(buffer,size,dynamic); }
]==])
    benno_metal_replace(source [==[unsigned int rlLoadVertexBufferElement(const void *buffer, int size, bool dynamic)
{]==] [==[unsigned int rlLoadVertexBufferElement(const void *buffer, int size, bool dynamic)
{
    if (rlMetalSceneActive()) { return rlMetalSceneLoadBuffer(buffer,size,dynamic); }
]==])
    benno_metal_replace(source [==[void rlEnableVertexBuffer(unsigned int id)
{]==] [==[void rlEnableVertexBuffer(unsigned int id)
{
    if (rlMetalSceneActive()) { rlMetalSceneBindBuffer(id,false);return; }
]==])
    benno_metal_replace(source [==[void rlDisableVertexBuffer(void)
{]==] [==[void rlDisableVertexBuffer(void)
{
    if (rlMetalSceneActive()) { rlMetalSceneBindBuffer(0,false);return; }
]==])
    benno_metal_replace(source [==[void rlEnableVertexBufferElement(unsigned int id)
{]==] [==[void rlEnableVertexBufferElement(unsigned int id)
{
    if (rlMetalSceneActive()) { rlMetalSceneBindBuffer(id,true);return; }
]==])
    benno_metal_replace(source [==[void rlDisableVertexBufferElement(void)
{]==] [==[void rlDisableVertexBufferElement(void)
{
    if (rlMetalSceneActive()) { rlMetalSceneBindBuffer(0,true);return; }
]==])
    benno_metal_replace(source [==[void rlUpdateVertexBuffer(unsigned int id, const void *data, int dataSize, int offset)
{]==] [==[void rlUpdateVertexBuffer(unsigned int id, const void *data, int dataSize, int offset)
{
    if (rlMetalSceneActive()) { rlMetalSceneUpdateBuffer(id,data,dataSize,offset);return; }
]==])
    benno_metal_replace(source [==[void rlUpdateVertexBufferElements(unsigned int id, const void *data, int dataSize, int offset)
{]==] [==[void rlUpdateVertexBufferElements(unsigned int id, const void *data, int dataSize, int offset)
{
    if (rlMetalSceneActive()) { rlMetalSceneUpdateBuffer(id,data,dataSize,offset);return; }
]==])
    benno_metal_replace(source [==[bool rlEnableVertexArray(unsigned int vaoId)
{]==] [==[bool rlEnableVertexArray(unsigned int vaoId)
{
    if (rlMetalSceneActive()) { return false; }
]==])
    benno_metal_replace(source [==[void rlDisableVertexArray(void)
{]==] [==[void rlDisableVertexArray(void)
{
    if (rlMetalSceneActive()) { return; }
]==])
    benno_metal_replace(source [==[void rlEnableVertexAttribute(unsigned int index)
{]==] [==[void rlEnableVertexAttribute(unsigned int index)
{
    if (rlMetalSceneActive()) { rlMetalSceneAttributeEnabled(index,true);return; }
]==])
    benno_metal_replace(source [==[void rlDisableVertexAttribute(unsigned int index)
{]==] [==[void rlDisableVertexAttribute(unsigned int index)
{
    if (rlMetalSceneActive()) { rlMetalSceneAttributeEnabled(index,false);return; }
]==])
    benno_metal_replace(source [==[void rlDrawVertexArray(int offset, int count)
{]==] [==[void rlDrawVertexArray(int offset, int count)
{
    if (rlMetalSceneActive()) { rlMetalSceneDraw(offset,count,NULL,false);return; }
]==])
    benno_metal_replace(source [==[void rlDrawVertexArrayElements(int offset, int count, const void *buffer)
{]==] [==[void rlDrawVertexArrayElements(int offset, int count, const void *buffer)
{
    if (rlMetalSceneActive()) { rlMetalSceneDraw(offset,count,buffer,true);return; }
]==])
    benno_metal_replace(source [==[void rlDrawVertexArrayInstanced(int offset, int count, int instances)
{]==] [==[void rlDrawVertexArrayInstanced(int offset, int count, int instances)
{
    if (rlMetalSceneActive()) { rlMetalSceneSkip();return; }
]==])
    benno_metal_replace(source [==[void rlDrawVertexArrayElementsInstanced(int offset, int count, const void *buffer, int instances)
{]==] [==[void rlDrawVertexArrayElementsInstanced(int offset, int count, const void *buffer, int instances)
{
    if (rlMetalSceneActive()) { rlMetalSceneSkip();return; }
]==])
    benno_metal_replace(source [==[unsigned int rlLoadVertexArray(void)
{]==] [==[unsigned int rlLoadVertexArray(void)
{
    if (rlMetalSceneActive()) { return 0; }
]==])
    benno_metal_replace(source [==[void rlSetVertexAttribute(unsigned int index, int compSize, int type, bool normalized, int stride, int offset)
{]==] [==[void rlSetVertexAttribute(unsigned int index, int compSize, int type, bool normalized, int stride, int offset)
{
    if (rlMetalSceneActive()) { rlMetalSceneAttribute(index,compSize,type,normalized,stride,offset);return; }
]==])
    benno_metal_replace(source [==[void rlSetVertexAttributeDivisor(unsigned int index, int divisor)
{]==] [==[void rlSetVertexAttributeDivisor(unsigned int index, int divisor)
{
    if (rlMetalSceneActive()) { rlMetalSceneSkip();return; }
]==])
    benno_metal_replace(source [==[void rlUnloadVertexArray(unsigned int vaoId)
{]==] [==[void rlUnloadVertexArray(unsigned int vaoId)
{
    if (rlMetalSceneActive()) { return; }
]==])
    benno_metal_replace(source [==[void rlUnloadVertexBuffer(unsigned int vboId)
{]==] [==[void rlUnloadVertexBuffer(unsigned int vboId)
{
    if (rlMetalSceneActive()) { rlMetalSceneDeleteBuffer(vboId);return; }
]==])
    benno_metal_replace(source [==[unsigned int rlLoadShaderCode(const char *vsCode, const char *fsCode)
{]==] [==[unsigned int rlLoadShaderCode(const char *vsCode, const char *fsCode)
{
    if (rlMetalSceneActive()) { return rlMetalSceneLoadShader(vsCode,fsCode); }
]==])
    benno_metal_replace(source [==[unsigned int rlCompileShader(const char *shaderCode, int type)
{]==] [==[unsigned int rlCompileShader(const char *shaderCode, int type)
{
    if (rlMetalSceneActive()) { rlMetalSceneSkip();return 0; }
]==])
    benno_metal_replace(source [==[unsigned int rlLoadShaderProgram(unsigned int vShaderId, unsigned int fShaderId)
{]==] [==[unsigned int rlLoadShaderProgram(unsigned int vShaderId, unsigned int fShaderId)
{
    if (rlMetalSceneActive()) { rlMetalSceneSkip();return 0; }
]==])
    benno_metal_replace(source [==[void rlUnloadShaderProgram(unsigned int id)
{]==] [==[void rlUnloadShaderProgram(unsigned int id)
{
    if (rlMetalSceneActive()) { rlMetalSceneDeleteShader(id);return; }
]==])
    benno_metal_replace(source [==[int rlGetLocationUniform(unsigned int shaderId, const char *uniformName)
{]==] [==[int rlGetLocationUniform(unsigned int shaderId, const char *uniformName)
{
    if (rlMetalSceneActive()) { return rlMetalSceneUniformLocation(shaderId,uniformName); }
]==])
    benno_metal_replace(source [==[int rlGetLocationAttrib(unsigned int shaderId, const char *attribName)
{]==] [==[int rlGetLocationAttrib(unsigned int shaderId, const char *attribName)
{
    if (rlMetalSceneActive()) { return rlMetalSceneAttributeLocation(shaderId,attribName); }
]==])
    benno_metal_replace(source [==[void rlSetUniform(int locIndex, const void *value, int uniformType, int count)
{]==] [==[void rlSetUniform(int locIndex, const void *value, int uniformType, int count)
{
    if (rlMetalSceneActive()) { rlMetalSceneUniform(locIndex,value,uniformType,count);return; }
]==])
    benno_metal_replace(source [==[void rlSetVertexAttributeDefault(int locIndex, const void *value, int attribType, int count)
{]==] [==[void rlSetVertexAttributeDefault(int locIndex, const void *value, int attribType, int count)
{
    if (rlMetalSceneActive()) { rlMetalSceneAttributeDefault(locIndex,value,count);return; }
]==])
    benno_metal_replace(source [==[void rlSetUniformMatrix(int locIndex, Matrix mat)
{]==] [==[void rlSetUniformMatrix(int locIndex, Matrix mat)
{
    if (rlMetalSceneActive()) { rlMetalSceneMatrix(locIndex,rlMatrixToFloat(mat));return; }
]==])
    benno_metal_replace(source [==[void rlSetUniformMatrices(int locIndex, const Matrix *matrices, int count)
{]==] [==[void rlSetUniformMatrices(int locIndex, const Matrix *matrices, int count)
{
    if (rlMetalSceneActive()) { rlMetalSceneSkip();return; }
]==])
    benno_metal_replace(source [==[void rlSetUniformSampler(int locIndex, unsigned int textureId)
{]==] [==[void rlSetUniformSampler(int locIndex, unsigned int textureId)
{
    if (rlMetalSceneActive()) { rlMetalSceneSampler(locIndex,textureId);return; }
]==])
    benno_metal_replace(source [==[void rlLoadDrawQuad(void)
{]==] [==[void rlLoadDrawQuad(void)
{
    if (rlMetalSceneActive()) { rlMetalSceneSkip();return; }
]==])
    benno_metal_replace(source [==[void rlLoadDrawCube(void)
{]==] [==[void rlLoadDrawCube(void)
{
    if (rlMetalSceneActive()) { rlMetalSceneSkip();return; }
]==])
    file(WRITE "${rlgl}" "${source}")
endif()
set(sdl_backend "${raylib_source_dir}/platforms/rcore_desktop_sdl.c")
file(READ "${sdl_backend}" source)
if(NOT source MATCHES "BENNO_RAYLIB_METAL_PLATFORM")
    benno_metal_replace(source [==[    flags |= SDL_WINDOW_OPENGL;]==] [==[    flags |= rlMetalSceneActive()?SDL_WINDOW_METAL:SDL_WINDOW_OPENGL;]==])
    benno_metal_replace(source [==[    platform.glContext = SDL_GL_CreateContext(platform.window);]==] [==[    platform.glContext = rlMetalSceneActive()?NULL:SDL_GL_CreateContext(platform.window);
    bool nativeReady=rlMetalSceneActive()&&platform.window&&rlMetalSceneAttachWindow(platform.window);]==])
    benno_metal_replace(source [==[    if ((platform.window != NULL) && (platform.glContext != NULL))]==] [==[    if ((platform.window != NULL) && (nativeReady || platform.glContext != NULL))]==])
    benno_metal_replace(source [==[        if (CORE.Window.flags & FLAG_VSYNC_HINT) SDL_GL_SetSwapInterval(1);
        else SDL_GL_SetSwapInterval(0);]==] [==[        if (!rlMetalSceneActive()) {
            if (CORE.Window.flags & FLAG_VSYNC_HINT) SDL_GL_SetSwapInterval(1);
            else SDL_GL_SetSwapInterval(0);
        }]==])
    benno_metal_replace(source [==[        TRACELOG(LOG_FATAL, "PLATFORM: Failed to initialize graphics device");]==] [==[        if (rlMetalSceneActive()) {
            rlMetalSceneStop();
            if(platform.window)SDL_DestroyWindow(platform.window);
            platform.window=NULL;SDL_Quit();
            TRACELOG(LOG_ERROR, "PLATFORM: Failed to initialize native Metal");
            return -1;
        }
        TRACELOG(LOG_FATAL, "PLATFORM: Failed to initialize graphics device");]==])
    benno_metal_replace(source [==[    rlLoadExtensions(SDL_GL_GetProcAddress);]==] [==[    if (!rlMetalSceneActive()) rlLoadExtensions(SDL_GL_GetProcAddress);]==])
    benno_metal_replace(source [==[    SDL_GL_DeleteContext(platform.glContext); // Deinitialize OpenGL context]==] [==[    if (rlMetalSceneActive()) rlMetalSceneStop();
    else if(platform.glContext) SDL_GL_DeleteContext(platform.glContext); // Deinitialize OpenGL context
    platform.glContext=NULL;]==])
    benno_metal_replace(source [==[void SwapScreenBuffer(void)
{
    SDL_GL_SwapWindow(platform.window);
}]==] [==[void SwapScreenBuffer(void)
{
    if (!rlMetalScenePresent(platform.window)) SDL_GL_SwapWindow(platform.window);
}]==])
    benno_metal_replace(source [==[        SDL_GL_SetSwapInterval(1);]==] [==[        if (!rlMetalSceneActive()) SDL_GL_SetSwapInterval(1);]==])
    benno_metal_replace(source [==[        SDL_GL_SetSwapInterval(0);]==] [==[        if (!rlMetalSceneActive()) SDL_GL_SetSwapInterval(0);]==])
    string(REPLACE "SDL_GL_GetDrawableSize(" "rlMetalSceneDrawableSize(" source "${source}")
    file(WRITE "${sdl_backend}" "// BENNO_RAYLIB_METAL_PLATFORM\n#include \"rl_metal_scene.h\"\n${source}")
endif()
set(rcore "${raylib_source_dir}/rcore.c")
file(READ "${rcore}" source)
if(NOT source MATCHES "BENNO_RAYLIB_METAL_INIT")
    benno_metal_replace(source [==[    InitPlatform();
    //--------------------------------------------------------------]==] [==[    if (InitPlatform() != 0) { CORE.Window.ready=false; return; }
    //--------------------------------------------------------------]==])
    file(WRITE "${rcore}" "// BENNO_RAYLIB_METAL_INIT\n${source}")
endif()

# Embedded model textures are fallback albedos until the game's separate
# quality pack is installed. Bound peak startup memory on the Metal path.
set(rmodels "${raylib_source_dir}/rmodels.c")
file(READ "${rmodels}" source)
if(NOT source MATCHES "BENNO_METAL_EMBEDDED_TEXTURE_LIMIT")
    benno_metal_replace(source [==[    return image;
}

// Load bone info from GLTF skin data]==] [==[    // BENNO_METAL_EMBEDDED_TEXTURE_LIMIT
    if (rlMetalSceneActive() && image.data && (image.width > 1024 || image.height > 1024))
    {
        int longest = image.width > image.height ? image.width : image.height;
        int w = (int)((long long)image.width*1024/longest);
        int h = (int)((long long)image.height*1024/longest);
        ImageResize(&image, w > 0 ? w : 1, h > 0 ? h : 1);
    }
    return image;
}

// Load bone info from GLTF skin data]==])
    file(WRITE "${rmodels}" "#include \"rl_metal_scene.h\"\n${source}")
endif()
