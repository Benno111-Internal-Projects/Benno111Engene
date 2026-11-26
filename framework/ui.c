#include "ui.h"

#include <math.h>
#include <string.h>

static const Font *uiFont;

void SetUiFont(const Font *font)
{
    uiFont = font;
}

int MeasureUiText(const char *text, int size)
{
    return uiFont ? (int)ceilf(MeasureTextEx(*uiFont, text, (float)size, size * 0.018f).x) : MeasureText(text, size);
}

void DrawUiText(const char *text, int x, int y, int size, Color color)
{
    if (uiFont) DrawTextEx(*uiFont, text, (Vector2){ (float)x, (float)y }, (float)size, size * 0.018f, color);
    else DrawText(text, x, y, size, color);
}

UiButtonState ReadUiButton(Rectangle bounds, InputPointer pointer, bool enabled)
{
    bool hovered = enabled && CheckCollisionPointRec(pointer.position, bounds);
    return (UiButtonState){ .hovered = hovered, .activated = hovered && pointer.pressed };
}

void DrawUiLabel(const char *label, int x, int y, int size, float width, Color color)
{
    if (width < 1 || size <= 0) return;
    while (size > 9 && MeasureUiText(label, size) > width) --size;
    if (MeasureUiText(label, size) <= width)
    {
        DrawUiText(label, x, y, size, color);
        return;
    }

    // Keep clipped labels in UI coordinates so scaled HUDs need no scissor conversion.
    char shortened[512];
    const char suffix[] = "...";
    if (MeasureUiText(suffix, size) > width) return;
    size_t length = 0;
    while (label[length])
    {
        int bytes;
        GetCodepointNext(label + length, &bytes);
        if (length + (size_t)bytes + sizeof(suffix) > sizeof(shortened)) break;
        memcpy(shortened + length, label + length, (size_t)bytes);
        memcpy(shortened + length + bytes, suffix, sizeof(suffix));
        if (MeasureUiText(shortened, size) > width) break;
        length += (size_t)bytes;
    }
    memcpy(shortened + length, suffix, sizeof(suffix));
    DrawUiText(shortened, x, y, size, color);
}

void DrawUiPanel(Rectangle bounds, Color background)
{
    DrawRectangleRec(bounds, background);
}

void DrawUiButton(Rectangle bounds, const char *label, UiButtonState state, bool enabled)
{
    int fontSize = 14;
    while (fontSize > 8 && (MeasureUiText(label, fontSize) > bounds.width - 6.0f ||
                            fontSize > bounds.height - 2.0f))
        --fontSize;
    Color fill = state.hovered ? (Color){ 66, 104, 130, 255 } : (Color){ 38, 64, 84, 255 };
    Color text = enabled ? RAYWHITE : GRAY;
    DrawUiPanel(bounds, fill);
    int offset = (int)(bounds.width - MeasureUiText(label, fontSize)) / 2;
    if (offset < 3) offset = 3;
    DrawUiLabel(label, (int)bounds.x + offset, (int)(bounds.y + (bounds.height - fontSize) / 2.0f),
                fontSize, bounds.width - offset - 3, text);
}
