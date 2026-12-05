#ifndef ENGINE_MUSIC_WORKER_H
#define ENGINE_MUSIC_WORKER_H

#include "raylib.h"

typedef struct MusicWorker MusicWorker;

// Keep the track and audio device alive until StopMusicWorker returns.
MusicWorker *StartMusicWorker(Music track);
void StopMusicWorker(MusicWorker *worker);

#endif
