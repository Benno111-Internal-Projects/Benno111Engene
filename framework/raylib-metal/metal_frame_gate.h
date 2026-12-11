#ifndef BENNO_METAL_FRAME_GATE_H
#define BENNO_METAL_FRAME_GATE_H
#include <stdbool.h>
typedef struct MetalFrameGate {
    bool attempted, missing;
    double missingSince;
} MetalFrameGate;
// One drawable acquisition attempt per frame; none while covered or inactive.
static inline bool MetalFrameCanAttempt(MetalFrameGate *gate,bool available)
{
    if(!available||gate->attempted)return false;
    gate->attempted=true;
    return true;
}
// Suspended frames are not failures. Allow time for UIKit/Metal to recover.
static inline bool MetalFrameFinish(MetalFrameGate *gate,bool available,bool presented,double now)
{
    gate->attempted=false;
    if(!available||presented){gate->missing=false;return false;}
    if(!gate->missing||now<gate->missingSince){gate->missing=true;gate->missingSince=now;}
    return now-gate->missingSince>=10.0;
}
#endif
