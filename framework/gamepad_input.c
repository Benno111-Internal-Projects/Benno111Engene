#include "gamepad_input.h"
#include "raymath.h"

#if defined(RENDER_FRAMEWORK_IOS)
#include <SDL.h>

static SDL_GameController *controller;

static const SDL_GameControllerButton buttons[PAD_BUTTON_COUNT] = {
    SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_BUTTON_X, SDL_CONTROLLER_BUTTON_Y,
    SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, SDL_CONTROLLER_BUTTON_BACK,
    SDL_CONTROLLER_BUTTON_START, SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_RIGHT,
    SDL_CONTROLLER_BUTTON_DPAD_DOWN, SDL_CONTROLLER_BUTTON_DPAD_LEFT, SDL_CONTROLLER_BUTTON_RIGHTSTICK,
    SDL_CONTROLLER_BUTTON_LEFTSTICK,
};

void InitGamepadInput(void)
{
    // raylib 5.5 treats SDL instance IDs as slot indices. Poll the SDL
    // controller directly and keep those events out of raylib's input queue.
    SDL_EventState(SDL_JOYDEVICEADDED, SDL_IGNORE);
    SDL_EventState(SDL_JOYDEVICEREMOVED, SDL_IGNORE);
    SDL_GameControllerEventState(SDL_IGNORE);
}

void CloseGamepadInput(void)
{
    if (controller) SDL_GameControllerClose(controller);
    controller = NULL;
}

static bool PollController(void)
{
    SDL_GameControllerUpdate();
    if (controller && !SDL_GameControllerGetAttached(controller)) CloseGamepadInput();
    for (int i = 0, count = SDL_NumJoysticks(); !controller && i < count; ++i)
        if (SDL_IsGameController(i)) controller = SDL_GameControllerOpen(i);
    return controller != NULL;
}

static float PadAxis(int axis)
{
    static const SDL_GameControllerAxis axes[] = {
        SDL_CONTROLLER_AXIS_LEFTX, SDL_CONTROLLER_AXIS_LEFTY, SDL_CONTROLLER_AXIS_RIGHTX, SDL_CONTROLLER_AXIS_RIGHTY,
        SDL_CONTROLLER_AXIS_TRIGGERLEFT, SDL_CONTROLLER_AXIS_TRIGGERRIGHT
    };
    return Clamp(SDL_GameControllerGetAxis(controller, axes[axis]) / 32767.0f, -1.0f, 1.0f);
}

static bool PadDown(PadButton button) { return SDL_GameControllerGetButton(controller, buttons[button]) != 0; }
#else
static int controller = -1;

static const GamepadButton buttons[PAD_BUTTON_COUNT] = {
    GAMEPAD_BUTTON_RIGHT_FACE_DOWN, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT, GAMEPAD_BUTTON_RIGHT_FACE_LEFT,
    GAMEPAD_BUTTON_RIGHT_FACE_UP, GAMEPAD_BUTTON_LEFT_TRIGGER_1, GAMEPAD_BUTTON_RIGHT_TRIGGER_1,
    GAMEPAD_BUTTON_MIDDLE_LEFT, GAMEPAD_BUTTON_MIDDLE_RIGHT, GAMEPAD_BUTTON_LEFT_FACE_UP,
    GAMEPAD_BUTTON_LEFT_FACE_RIGHT, GAMEPAD_BUTTON_LEFT_FACE_DOWN, GAMEPAD_BUTTON_LEFT_FACE_LEFT,
    GAMEPAD_BUTTON_RIGHT_THUMB, GAMEPAD_BUTTON_LEFT_THUMB,
};

void InitGamepadInput(void) { controller = -1; }
void CloseGamepadInput(void) { controller = -1; }

static bool PollController(void)
{
    if (controller >= 0 && IsGamepadAvailable(controller)) return true;
    controller = -1;
    for (int i = 0; i < 4; ++i)
        if (IsGamepadAvailable(i))
        {
            controller = i;
            break;
        }
    return controller >= 0;
}

static float PadAxis(int axis) { return GetGamepadAxisMovement(controller, GAMEPAD_AXIS_LEFT_X + axis); }
static bool PadDown(PadButton button) { return IsGamepadButtonDown(controller, buttons[button]); }
#endif

static Vector2 ReadStick(int axis)
{
    const float deadZone = 0.18f;
    Vector2 value = { PadAxis(axis), PadAxis(axis + 1) };
    float length = Vector2Length(value);
    if (length <= deadZone) return Vector2Zero();
    return Vector2Scale(value, (fminf(length, 1.0f) - deadZone) / ((1.0f - deadZone) * length));
}

bool GamepadHeld(GamepadInput pad, PadButton button) { return (pad.held & (1u << button)) != 0; }
bool GamepadPressed(GamepadInput pad, PadButton button) { return (pad.pressed & (1u << button)) != 0; }

GamepadInput ReadGamepadInput(float deltaTime)
{
    static unsigned int previous;
    GamepadInput pad = { .connected = PollController() };
    if (pad.connected)
    {
        for (int i = 0; i < PAD_BUTTON_COUNT; ++i)
            if (PadDown((PadButton)i)) pad.held |= 1u << i;
        pad.pressed = pad.held & ~previous;
        Vector2 left = ReadStick(0);
        pad.movement = (Vector2){ left.x, -left.y };
        pad.look = Vector2Scale(ReadStick(2), 660.0f * Clamp(deltaTime, 0, 0.05f));
        float triggerDifference = PadAxis(5) - PadAxis(4);
        pad.zoom = fabsf(triggerDifference) > 0.15f ? Clamp(triggerDifference, -1, 1) : 0;
        pad.navigation = Vector2ClampValue(Vector2Add(left, (Vector2){
            GamepadHeld(pad, PAD_RIGHT) - GamepadHeld(pad, PAD_LEFT),
            GamepadHeld(pad, PAD_DOWN) - GamepadHeld(pad, PAD_UP),
        }), 0, 1);
    }
    previous = pad.held;
    return pad;
}
