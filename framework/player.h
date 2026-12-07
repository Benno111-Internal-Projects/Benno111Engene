#ifndef RENDER_FRAMEWORK_PLAYER_H
#define RENDER_FRAMEWORK_PLAYER_H

#include "physics.h"
#include <stddef.h>

typedef Vector3 (*PlayerGroundNormal)(const void *surface, float x, float z);

typedef struct PlayerWorld {
    PhysicsGroundHeight groundHeight;
    const void *ground;
    const BoundingBox *boxes;
    size_t boxCount;
    // Optional upward unit normal. The controller estimates it from heights if omitted.
    PlayerGroundNormal groundNormal;
    bool disableSliding;
} PlayerWorld;

typedef struct PlayerController {
    Vector3 feet;
    Vector3 velocity;
    float radius, height, eyeHeight;
    float groundGrace;
    bool jumpBuffered; // One queued jump, consumed by the next jump opportunity.
    bool grounded;
    bool sliding;
    bool variableJumpActive; // True only during ascent from an ordinary jump.
} PlayerController;

typedef struct PlayerInput {
    Vector2 movement; // World-space X and Z input, with magnitude up to 1.
    bool jumpPressed;
    bool sprint;
    bool jumpReleased; // Cancel a queued jump and shorten an active jump when no longer held.
} PlayerInput;

// The supplied position uses world X and Z. The world determines the spawn height.
PlayerController SpawnPlayer(Vector2 position, const PlayerWorld *world);
void StepPlayer(PlayerController *player, const PlayerWorld *world, PlayerInput input, float dt);
Vector3 GetPlayerEye(const PlayerController *player);

typedef struct ClimbStamina {
    float used, recoveryDelay;
    bool exhausted;
} ClimbStamina;

void StepClimbingPlayer(PlayerController *player, ClimbStamina *stamina, const PlayerWorld *world,
                        PlayerInput input, float dt);

// The caller supplies camera yaw/pitch and water surface elevation in world units.
// This integrates motion and collisions; oxygen, damage and water regions are game rules.
void StepSwimmingPlayer(PlayerController *player, const PlayerWorld *world, bool paddle,
                        float yaw, float pitch, float surface, float dt);
// Sprint increases paddle thrust; no paddle means no directional thrust.
void StepSwimmingPlayerWithSprint(PlayerController *player, const PlayerWorld *world, bool paddle, bool sprint,
                                  float yaw, float pitch, float surface, float dt);
// Convert local right/forward input into world X/Z using a forward vector.
Vector2 PlayerRelativeMovement(Vector2 movement, Vector2 forward);

// Apply an impulse away from a hazard, falling back to the current facing direction.
void ApplyPlayerKnockback(PlayerController *player, Vector3 origin, Vector2 fallback, float speed, float lift);

#endif
