#ifndef BENNO111_MODEL_ASSETS_H
#define BENNO111_MODEL_ASSETS_H

#include "raylib.h"

// Load a target GLB built alongside an OBJ, with raylib's source loader as fallback.
// The caller owns the returned Model and releases it with UnloadModel.
Model LoadPlatformModel(const char *sourcePath);

#endif
