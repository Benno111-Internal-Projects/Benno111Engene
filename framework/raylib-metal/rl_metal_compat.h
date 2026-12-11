#ifndef BENNO_RL_METAL_COMPAT_H
#define BENNO_RL_METAL_COMPAT_H
#include <stdbool.h>
#include <stdint.h>
struct SDL_Window;
typedef enum RLMetalCompatStatus {
    RL_METAL_COMPAT_DISABLED, RL_METAL_COMPAT_ACTIVE, RL_METAL_COMPAT_FALLBACK
} RLMetalCompatStatus;
typedef struct RLMetalCompatStats {
    uint64_t frames;
    unsigned width,height;
    double readbackMs,submitMs,totalMs;
} RLMetalCompatStats;
// iOS, main/render thread only. Requires the ordinary GL window.
bool rlMetalCompatStart(void);
void rlMetalCompatStop(void);
RLMetalCompatStatus rlMetalCompatGetStatus(void);
RLMetalCompatStats rlMetalCompatGetStats(void);
// Called after all game rendering, before SDL's ordinary GL swap.
void rlMetalCompatPresent(struct SDL_Window *window);
#endif
