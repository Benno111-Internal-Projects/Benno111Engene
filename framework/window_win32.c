// Separate translation unit: windows.h and raylib.h expose colliding names.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdbool.h>

bool EngineApplyNativeIcon(void *handle, int resourceId)
{
    HWND window = (HWND)handle;
    HMODULE executable = GetModuleHandleW(NULL);
    if (!window || !executable || resourceId <= 0 || resourceId > 65535) return false;
    HICON large = (HICON)LoadImageW(executable, MAKEINTRESOURCEW(resourceId), IMAGE_ICON,
        GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_SHARED);
    HICON small = (HICON)LoadImageW(executable, MAKEINTRESOURCEW(resourceId), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED);
    if (!large || !small) return false;
    SendMessageW(window, WM_SETICON, ICON_BIG, (LPARAM)large);
    SendMessageW(window, WM_SETICON, ICON_SMALL, (LPARAM)small);
    return true;
}
