#ifndef ENGINE_GAMEPAD_INPUT_H
#define ENGINE_GAMEPAD_INPUT_H

#include "raylib.h"

typedef enum PadButton {
    PAD_ACCEPT, PAD_BACK, PAD_RESET, PAD_WALK, PAD_SPRINT, PAD_DROP,
    PAD_DEBUG, PAD_PAUSE, PAD_UP, PAD_RIGHT, PAD_DOWN, PAD_LEFT, PAD_DESCEND,
    PAD_INVENTORY, PAD_BUTTON_COUNT
} PadButton;

typedef struct GamepadInput {
    Vector2 movement, look, navigation;
    float zoom;
    unsigned int held, pressed;
    bool connected;
} GamepadInput;

void InitGamepadInput(void);
void CloseGamepadInput(void);
GamepadInput ReadGamepadInput(float deltaTime);
bool GamepadHeld(GamepadInput pad, PadButton button);
bool GamepadPressed(GamepadInput pad, PadButton button);

#endif
