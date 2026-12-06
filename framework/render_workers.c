#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif

#include "render_workers.h"
#include <string.h>

#include <stdlib.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h>
#include <process.h>
#else
#include <pthread.h>
#include <unistd.h>
#ifdef __linux__
#include <sched.h>
#endif
#endif

typedef enum RenderJobState {
    RENDER_JOB_EMPTY, RENDER_JOB_QUEUED, RENDER_JOB_BUILDING, RENDER_JOB_DONE
} RenderJobState;

typedef struct RenderJob {
    void *prepared;
    RenderJobState state;
    int col, row;
    unsigned int distantMask, revision;
    bool urgent;
} RenderJob;

struct EngineRenderWorkers {
#ifdef _WIN32
    HANDLE *threads;
    CRITICAL_SECTION lock;
    CONDITION_VARIABLE changed, work;
#else
    pthread_t *threads;
    pthread_mutex_t lock;
    pthread_cond_t changed, work;
#endif
    size_t resultSize;
    EngineRenderBuild build;
    EngineRenderDiscard discard;
    EngineRenderRelease release;
    void *context;
    bool stop;
    int slots, threadCount, activeJobs;
    EngineFrameTask frameTask;
    void *frameData;
    int frameNext, frameCount, frameRemaining;
    RenderJob *jobs;
};

// The application thread owns this pool for its entire lifetime. Worlds
// attach/detach their terrain queues without creating a second CPU pool.
static EngineRenderWorkers *sharedFrameWorkers;

#ifdef _WIN32
#define Lock(w) EnterCriticalSection(&(w)->lock)
#define Unlock(w) LeaveCriticalSection(&(w)->lock)
#define WaitForChange(w) SleepConditionVariableCS(&(w)->changed, &(w)->lock, INFINITE)
#define NotifyChange(w) WakeAllConditionVariable(&(w)->changed)
#define WaitForWork(w) SleepConditionVariableCS(&(w)->work, &(w)->lock, INFINITE)
#define NotifyWork(w) WakeConditionVariable(&(w)->work)
#define NotifyAllWork(w) WakeAllConditionVariable(&(w)->work)
#else
#define Lock(w) pthread_mutex_lock(&(w)->lock)
#define Unlock(w) pthread_mutex_unlock(&(w)->lock)
#define WaitForChange(w) pthread_cond_wait(&(w)->changed, &(w)->lock)
#define NotifyChange(w) pthread_cond_broadcast(&(w)->changed)
#define WaitForWork(w) pthread_cond_wait(&(w)->work, &(w)->lock)
#define NotifyWork(w) pthread_cond_signal(&(w)->work)
#define NotifyAllWork(w) pthread_cond_broadcast(&(w)->work)
#endif

static RenderJob *NextRenderJob(EngineRenderWorkers *worker)
{
    RenderJob *next = NULL;
    for (int i = 0; i < worker->slots; ++i)
    {
        RenderJob *job = &worker->jobs[i];
        if (job->state != RENDER_JOB_QUEUED) continue;
        if (job->urgent) return job;
        if (!next) next = job;
    }
    return next;
}

// Called with the lock held. Each task only writes its own output range.
static bool RunNextFrameTask(EngineRenderWorkers *worker)
{
    if (worker->frameNext >= worker->frameCount) return false;
    int index = worker->frameNext++;
    EngineFrameTask task = worker->frameTask;
    void *data = worker->frameData;
    Unlock(worker);
    task(index, data);
    Lock(worker);
    if (--worker->frameRemaining == 0) NotifyChange(worker);
    return true;
}

void EngineRunFrameTasks(EngineRenderWorkers *worker, int count, EngineFrameTask task, void *data)
{
    if (!worker || count < 2)
    {
        for (int i = 0; i < count; ++i) task(i, data);
        return;
    }
    Lock(worker);
    worker->frameTask = task;
    worker->frameData = data;
    worker->frameNext = 0;
    worker->frameCount = worker->frameRemaining = count;
    NotifyAllWork(worker);
    while (RunNextFrameTask(worker)) {}
    while (worker->frameRemaining) WaitForChange(worker);
    worker->frameTask = NULL;
    worker->frameData = NULL;
    Unlock(worker);
}

#ifdef _WIN32
static unsigned int __stdcall ProcessRenderJobs(void *context)
#else
static void *ProcessRenderJobs(void *context)
#endif
{
    EngineRenderWorkers *worker = context;
    Lock(worker);
    while (!worker->stop)
    {
        if (RunNextFrameTask(worker)) continue;
        RenderJob *job = NextRenderJob(worker);
        if (!job)
        {
            WaitForWork(worker);
            continue;
        }

        int col = job->col, row = job->row;
        unsigned int distantMask = job->distantMask, revision = job->revision;
        job->state = RENDER_JOB_BUILDING;
        ++worker->activeJobs;
        Unlock(worker);

        void *prepared = calloc(1, worker->resultSize);
        if (prepared) worker->build(prepared, col, row, distantMask, worker->context);

        Lock(worker);
        if (job->revision == revision && !worker->stop)
        {
            job->prepared = prepared;
            job->state = RENDER_JOB_DONE;
            NotifyChange(worker);
        }
        else if (prepared) { worker->discard(prepared); free(prepared); }
        --worker->activeJobs;
        NotifyChange(worker);
    }
    Unlock(worker);
#ifdef _WIN32
    return 0;
#else
    return NULL;
#endif
}

static EngineRenderWorkers *CreateWorker(void)
{
#ifdef _WIN32
    long processors = (long)GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
#else
    long processors = sysconf(_SC_NPROCESSORS_ONLN);
#ifdef __linux__
    cpu_set_t affinity;
    if (sched_getaffinity(0, sizeof(affinity), &affinity) == 0)
        processors = CPU_COUNT(&affinity);
#endif
#endif
    if (processors <= 1) return NULL;
    int capacity = (int)processors - 1;
    EngineRenderWorkers *worker = calloc(1, sizeof(*worker));
    if (!worker) return NULL;
    worker->threads = calloc((size_t)capacity, sizeof(*worker->threads));
    if (!worker->threads) { free(worker); return NULL; }
#ifdef _WIN32
    if (!InitializeCriticalSectionEx(&worker->lock, 0, 0)) goto failed;
    InitializeConditionVariable(&worker->changed);
    InitializeConditionVariable(&worker->work);
    for (int i = 0; i < capacity; ++i)
    {
        HANDLE thread = (HANDLE)_beginthreadex(NULL, 0, ProcessRenderJobs, worker, 0, NULL);
        if (!thread) break;
        worker->threads[worker->threadCount++] = thread;
    }
    if (worker->threadCount) return worker;
    DeleteCriticalSection(&worker->lock);
#else
    if (pthread_mutex_init(&worker->lock, NULL) != 0) goto failed;
    if (pthread_cond_init(&worker->changed, NULL) == 0)
    {
        if (pthread_cond_init(&worker->work, NULL) == 0)
        {
            while (worker->threadCount < capacity &&
                   pthread_create(&worker->threads[worker->threadCount], NULL, ProcessRenderJobs, worker) == 0)
                ++worker->threadCount;
            if (worker->threadCount) return worker;
            pthread_cond_destroy(&worker->work);
        }
        pthread_cond_destroy(&worker->changed);
    }
    pthread_mutex_destroy(&worker->lock);
#endif
failed:
    free(worker->threads);
    free(worker->jobs);
    free(worker);
    return NULL;
}

EngineRenderWorkers *EngineStartFrameWorkers(void)
{
    if (!sharedFrameWorkers) sharedFrameWorkers = CreateWorker();
    return sharedFrameWorkers;
}

EngineRenderWorkers *EngineGetFrameWorkers(void) { return sharedFrameWorkers; }
int EngineFrameWorkerCount(const EngineRenderWorkers *worker) { return worker ? worker->threadCount : 0; }

static void DestroyWorker(EngineRenderWorkers *worker);
EngineRenderWorkers *EngineAttachRenderQueue(int slots,size_t resultSize,EngineRenderBuild build,
                                 EngineRenderDiscard discard,EngineRenderRelease release,void *context)
{
    if (slots <= 0 || !resultSize || !build || !discard) return NULL;
    EngineRenderWorkers *worker = sharedFrameWorkers;
    bool privatePool = !worker;
    if (!worker) worker = CreateWorker();
    if (!worker) return NULL;
    RenderJob *jobs = calloc((size_t)slots, sizeof(*jobs));
    if (!jobs) { if (privatePool) DestroyWorker(worker); return NULL; }
    Lock(worker);
    if (worker->slots || worker->activeJobs) {
        Unlock(worker);
        free(jobs);
        if (privatePool) DestroyWorker(worker);
        return NULL;
    }
    worker->jobs = jobs;
    worker->slots = slots;
    worker->resultSize = resultSize;
    worker->build = build;
    worker->discard = discard;
    worker->release = release;
    worker->context = context;
    Unlock(worker);
    return worker;
}

static void DestroyWorker(EngineRenderWorkers *worker)
{
    if (!worker) return;
    Lock(worker);
    worker->stop = true;
    NotifyAllWork(worker);
    Unlock(worker);
#ifdef _WIN32
    for (int i = 0; i < worker->threadCount; ++i)
    {
        WaitForSingleObject(worker->threads[i], INFINITE);
        CloseHandle(worker->threads[i]);
    }
    DeleteCriticalSection(&worker->lock);
#else
    for (int i = 0; i < worker->threadCount; ++i) pthread_join(worker->threads[i], NULL);
    pthread_cond_destroy(&worker->work);
    pthread_cond_destroy(&worker->changed);
    pthread_mutex_destroy(&worker->lock);
#endif
    for (int i = 0; i < worker->slots; ++i)
        if (worker->jobs[i].prepared) {
            worker->discard(worker->jobs[i].prepared);
            free(worker->jobs[i].prepared);
        }
    if (worker->release) worker->release(worker->context);
    free(worker->jobs);
    free(worker->threads);
    free(worker);
}

void EngineDetachRenderQueue(EngineRenderWorkers *worker)
{
    if (!worker) return;
    if (worker != sharedFrameWorkers) { DestroyWorker(worker); return; }
    Lock(worker);
    // Invalidate queued and in-flight revisions, then wait for builders to
    // release their references before the world/cache/models can be freed.
    for (int i = 0; i < worker->slots; ++i) {
        RenderJob *job = &worker->jobs[i];
        ++job->revision;
        job->state = RENDER_JOB_EMPTY;
        if (job->prepared) { worker->discard(job->prepared); free(job->prepared); job->prepared = NULL; }
    }
    while (worker->activeJobs) WaitForChange(worker);
    free(worker->jobs);
    worker->jobs = NULL;
    worker->slots = 0;
    if (worker->release) worker->release(worker->context);
    worker->resultSize = 0;
    worker->build = NULL;
    worker->discard = NULL;
    worker->release = NULL;
    worker->context = NULL;
    Unlock(worker);
}

void EngineStopFrameWorkers(EngineRenderWorkers *worker)
{
    if (worker == sharedFrameWorkers) sharedFrameWorkers = NULL;
    DestroyWorker(worker);
}

void EngineRequestRenderJob(EngineRenderWorkers *worker, int slot, int col, int row, unsigned int distantMask, bool urgent)
{
    Lock(worker);
    RenderJob *job = &worker->jobs[slot];
    if (job->state == RENDER_JOB_EMPTY || job->col != col || job->row != row || job->distantMask != distantMask)
    {
        if (job->prepared) { worker->discard(job->prepared); free(job->prepared); job->prepared = NULL; }
        *job = (RenderJob){ .col = col, .row = row, .distantMask = distantMask, .revision = job->revision + 1,
                             .urgent = urgent, .state = RENDER_JOB_QUEUED };
        NotifyWork(worker);
    }
    else if (urgent) job->urgent = true;
    Unlock(worker);
}

bool EngineTakeRenderJob(EngineRenderWorkers *worker, int slot, bool wait, void *prepared)
{
    Lock(worker);
    RenderJob *job = &worker->jobs[slot];
    while (wait && (job->state == RENDER_JOB_QUEUED || job->state == RENDER_JOB_BUILDING))
        WaitForChange(worker);
    bool ready = false;
    if (job->state == RENDER_JOB_DONE)
    {
        ready = job->prepared != NULL;
        if (ready) {
            memcpy(prepared, job->prepared, worker->resultSize);
            free(job->prepared);
            job->prepared = NULL;
        }
        job->state = RENDER_JOB_EMPTY;
    }
    Unlock(worker);
    return ready;
}
