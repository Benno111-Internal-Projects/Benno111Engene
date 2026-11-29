#include "model_assets.h"

#ifdef BENNO111_MODEL_TARGET
#include <stdio.h>
#include <string.h>

#if defined(__ANDROID__)
// Raylib mounts APK assets via its NativeActivity stdio adapter.
extern FILE *android_fopen(const char *fileName, const char *mode);
#endif

static bool PlatformModelExists(const char *path)
{
#if defined(__ANDROID__)
    FILE *file = android_fopen(path, "rb");
    if (!file) return false;
    fclose(file);
    return true;
#else
    return FileExists(path);
#endif
}
#endif

Model LoadPlatformModel(const char *sourcePath)
{
#ifdef BENNO111_MODEL_TARGET
    if (IsFileExtension(sourcePath, ".obj"))
    {
        char converted[4096];
        const char *extension = strrchr(sourcePath, '.');
        int length = snprintf(converted, sizeof(converted), "%.*s.%s.glb",
                              (int)(extension - sourcePath), sourcePath, BENNO111_MODEL_TARGET);
        if (length > 0 && (size_t)length < sizeof(converted) && PlatformModelExists(converted))
        {
            Model model = LoadModel(converted);
            if (IsModelValid(model) && model.meshes[0].indices) return model;
            UnloadModel(model);
        }
    }
#endif
    return LoadModel(sourcePath);
}
