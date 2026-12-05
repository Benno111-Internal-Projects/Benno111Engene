#include "music_worker.h"

#include <stdlib.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h>
#include <process.h>
#else
#include <pthread.h>
#include <stdatomic.h>
#include <time.h>
#endif

struct MusicWorker {
    Music track;
#ifdef _WIN32
    HANDLE thread;
    volatile LONG stop;
#else
    pthread_t thread;
    atomic_bool stop;
#endif
};

#ifdef _WIN32
static unsigned int __stdcall PumpMusic(void *context)
#else
static void *PumpMusic(void *context)
#endif
{
    MusicWorker *worker = context;
#ifdef _WIN32
    while (InterlockedCompareExchange(&worker->stop, 0, 0) == 0)
    {
        UpdateMusicStream(worker->track);
        Sleep(10);
    }
    return 0;
#else
    const struct timespec delay = { .tv_nsec = 10000000 };
    while (!atomic_load_explicit(&worker->stop, memory_order_relaxed))
    {
        UpdateMusicStream(worker->track);
        nanosleep(&delay, NULL);
    }
    return NULL;
#endif
}

MusicWorker *StartMusicWorker(Music track)
{
    if (!IsMusicValid(track)) return NULL;
    MusicWorker *worker = malloc(sizeof(*worker));
    if (!worker) return NULL;
    worker->track = track;
#ifdef _WIN32
    worker->stop = 0;
    worker->thread = (HANDLE)_beginthreadex(NULL, 0, PumpMusic, worker, 0, NULL);
    if (worker->thread) return worker;
#else
    atomic_init(&worker->stop, false);
    if (pthread_create(&worker->thread, NULL, PumpMusic, worker) == 0) return worker;
#endif
    free(worker);
    return NULL;
}

void StopMusicWorker(MusicWorker *worker)
{
    if (!worker) return;
#ifdef _WIN32
    InterlockedExchange(&worker->stop, 1);
    WaitForSingleObject(worker->thread, INFINITE);
    CloseHandle(worker->thread);
#else
    atomic_store_explicit(&worker->stop, true, memory_order_relaxed);
    pthread_join(worker->thread, NULL);
#endif
    free(worker);
}
