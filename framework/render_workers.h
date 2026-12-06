#ifndef ENGINE_RENDER_WORKERS_H
#define ENGINE_RENDER_WORKERS_H
#include <stdbool.h>
#include <stddef.h>

typedef struct EngineRenderWorkers EngineRenderWorkers;
typedef void (*EngineFrameTask)(int index, void *data);
typedef void (*EngineRenderBuild)(void *result, int a, int b, unsigned int variant, void *context);
typedef void (*EngineRenderDiscard)(void *result);
typedef void (*EngineRenderRelease)(void *context);
// Owner-thread API. CPU callbacks must not call GPU APIs or recursively submit work.
// Results are zero-initialized, moved byte-for-byte to the caller on Take;
// the caller then owns any resources inside them. Discard releases superseded results.
EngineRenderWorkers *EngineStartFrameWorkers(void);
EngineRenderWorkers *EngineGetFrameWorkers(void);
int EngineFrameWorkerCount(const EngineRenderWorkers *worker);
void EngineStopFrameWorkers(EngineRenderWorkers *worker);
void EngineRunFrameTasks(EngineRenderWorkers *worker,int count,EngineFrameTask task,void *data);
// On successful attach, the pool owns context until detach. On failure caller owns it.
EngineRenderWorkers *EngineAttachRenderQueue(int slots,size_t resultSize,EngineRenderBuild build,
    EngineRenderDiscard discard,EngineRenderRelease release,void *context);
void EngineDetachRenderQueue(EngineRenderWorkers *worker);
void EngineRequestRenderJob(EngineRenderWorkers *worker,int slot,int a,int b,unsigned int variant,bool urgent);
bool EngineTakeRenderJob(EngineRenderWorkers *worker,int slot,bool wait,void *result);
#endif
