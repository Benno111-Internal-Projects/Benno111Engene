#include "player.h"
#include "raymath.h"

#include <math.h>

static const float contact = 0.001f;
static const float minWalkableNormalY = 0.70710678f; // cos(45 degrees)
static const float minClimbableNormalY = 0.42261826f; // cos(65 degrees)
static const float gravity = 16.0f;
static const float releasedJumpSpeed = 3.2f;

static bool Overlaps(float center, float radius, float min, float max)
{
    return center + radius > min + contact && center - radius < max - contact;
}

static bool OverBox(const PlayerController *player, BoundingBox box)
{
    return Overlaps(player->feet.x, player->radius, box.min.x, box.max.x) &&
           Overlaps(player->feet.z, player->radius, box.min.z, box.max.z);
}

static float FloorAt(const PlayerWorld *world, Vector3 point)
{
    return world->groundHeight ? world->groundHeight(world->ground, point.x, point.z) : 0.0f;
}

static Vector3 GroundNormalAt(const PlayerWorld *world, Vector3 point)
{
    if (world->groundNormal) return world->groundNormal(world->ground, point.x, point.z);
    if (!world->groundHeight) return (Vector3){ 0, 1, 0 };

    const float sample = 0.05f;
    Vector3 x = { sample, 0, 0 }, z = { 0, 0, sample };
    float dx = FloorAt(world, Vector3Add(point, x)) - FloorAt(world, Vector3Subtract(point, x));
    float dz = FloorAt(world, Vector3Add(point, z)) - FloorAt(world, Vector3Subtract(point, z));
    return Vector3Normalize((Vector3){ -dx, 2 * sample, -dz });
}

static bool IsSteep(const PlayerWorld *world, Vector3 point)
{
    return !world->disableSliding && GroundNormalAt(world, point).y < minWalkableNormalY;
}

static bool IsClimbing(Vector3 normal, Vector2 movement)
{
    return normal.y >= minClimbableNormalY && normal.y < minWalkableNormalY &&
           Vector2DotProduct(movement, Vector2Normalize((Vector2){ -normal.x, -normal.z })) > 0.08f;
}

PlayerController SpawnPlayer(Vector2 position, const PlayerWorld *world)
{
    PlayerController player = { .feet = { position.x, 0, position.y }, .radius = 0.30f,
                                .height = 1.72f, .eyeHeight = 1.58f, .grounded = true };
    float ground = FloorAt(world, player.feet);
    player.feet.y = ground;
    // If an editor object occupies the spawn point, place the player on its top.
    for (size_t pass = 0; pass < world->boxCount; ++pass)
    {
        float previous = player.feet.y;
        for (size_t i = 0; i < world->boxCount; ++i)
        {
            BoundingBox box = world->boxes[i];
            if (OverBox(&player, box) && player.feet.y < box.max.y &&
                player.feet.y + player.height > box.min.y)
                player.feet.y = box.max.y;
        }
        if (player.feet.y == previous) break;
    }
    player.sliding = player.feet.y == ground && IsSteep(world, player.feet);
    player.grounded = !player.sliding;
    return player;
}

static void MoveHorizontal(PlayerController *player, const PlayerWorld *world, float dt, bool xAxis,
                           bool followGround, Vector2 movement)
{
    float *position = xAxis ? &player->feet.x : &player->feet.z;
    float *velocity = xAxis ? &player->velocity.x : &player->velocity.z;
    float cross = xAxis ? player->feet.z : player->feet.x;
    float start = *position;
    float next = start + *velocity * dt;
    float desired = next;

    for (size_t i = 0; i < world->boxCount; ++i)
    {
        BoundingBox box = world->boxes[i];
        if (player->feet.y >= box.max.y - contact ||
            player->feet.y + player->height <= box.min.y + contact) continue;
        float sideMin = xAxis ? box.min.z : box.min.x;
        float sideMax = xAxis ? box.max.z : box.max.x;
        if (!Overlaps(cross, player->radius, sideMin, sideMax)) continue;

        float nearEdge = (xAxis ? box.min.x : box.min.z) - player->radius;
        float farEdge = (xAxis ? box.max.x : box.max.z) + player->radius;
        if (desired > start && start <= nearEdge + contact && next > nearEdge)
            next = fminf(next, nearEdge);
        else if (desired < start && start >= farEdge - contact && next < farEdge)
            next = fmaxf(next, farEdge);
    }
    if (next != start)
    {
        Vector3 nextFeet = player->feet;
        if (xAxis) nextFeet.x = next;
        else nextFeet.z = next;
        float nextHeight = FloorAt(world, nextFeet);
        if (!followGround && nextHeight > player->feet.y)
        {
            // During a jump the terrain is a horizontal obstacle until the feet clear it.
            // In particular, the rising vertical step must never start inside the slope.
            next = start;
        }
        else if (followGround && nextHeight > FloorAt(world, player->feet) + 0.00001f && !world->disableSliding)
        {
            Vector3 normal = GroundNormalAt(world, nextFeet);
            if (normal.y < minWalkableNormalY && !IsClimbing(normal, movement))
                next = start;
        }

        if (next != start && followGround && nextHeight > player->feet.y)
        {
            // The extra rise from following terrain must also clear overhead geometry.
            PlayerController candidate = *player;
            candidate.feet = nextFeet;
            for (size_t i = 0; i < world->boxCount; ++i)
            {
                BoundingBox box = world->boxes[i];
                if (player->feet.y + player->height <= box.min.y + contact &&
                    nextHeight + player->height > box.min.y + contact && OverBox(&candidate, box))
                {
                    next = start;
                    break;
                }
            }
        }
    }
    *position = next;
    if (next != desired) *velocity = 0;
}

static void MoveVertical(PlayerController *player, const PlayerWorld *world, float dt, bool followGround,
                         Vector2 movement)
{
    float start = player->feet.y;
    float next = start + player->velocity.y * dt;
    player->grounded = false;
    player->sliding = false;

    if (next <= start)
    {
        float landing = FloorAt(world, player->feet);
        bool onBox = false;
        for (size_t i = 0; i < world->boxCount; ++i)
        {
            BoundingBox box = world->boxes[i];
            if (OverBox(player, box) && start >= box.max.y - contact && box.max.y >= landing)
            {
                landing = box.max.y;
                onBox = true;
            }
        }
        // Follow small downward changes in terrain without snapping off crate tops.
        if (next <= landing || (followGround && !onBox && start - landing <= 0.16f))
        {
            next = landing;
            player->velocity.y = 0;
            if (!onBox && !world->disableSliding)
            {
                Vector3 normal = GroundNormalAt(world, player->feet);
                player->sliding = normal.y < minWalkableNormalY && !IsClimbing(normal, movement);
            }
            player->grounded = !player->sliding;
        }
    }
    else
    {
        for (size_t i = 0; i < world->boxCount; ++i)
        {
            BoundingBox box = world->boxes[i];
            float ceiling = box.min.y - player->height;
            if (OverBox(player, box) && start <= ceiling + contact && next >= ceiling)
            {
                next = ceiling;
                player->velocity.y = 0;
            }
        }
    }
    player->feet.y = next;
}

void StepPlayer(PlayerController *player, const PlayerWorld *world, PlayerInput input, float dt)
{
    if (input.jumpReleased) player->jumpBuffered = false;
    else if (input.jumpPressed) player->jumpBuffered = true;
    if (!(dt > 0.0f)) return;
    if (world->disableSliding && player->sliding)
    {
        player->sliding = false;
        player->grounded = true;
    }
    dt = fminf(dt, 0.1f);
    int steps = (int)ceilf(dt * 120.0f);
    float step = dt / steps;
    Vector2 movement = input.movement;
    float length = Vector2Length(movement);
    if (length > 1) movement = Vector2Scale(movement, 1 / length);
    Vector2 desired = Vector2Scale(movement, input.sprint ? 18.3f : 4.1f);

    float ground = FloorAt(world, player->feet);
    if (player->feet.y < ground - contact)
    {
        // Recover an overlap left by an old save or a terrain edit.
        player->feet.y = ground;
        player->velocity.y = fmaxf(0, player->velocity.y);
    }

    for (int i = 0; i < steps; ++i)
    {
        player->groundGrace = player->grounded ? 0.08f : (player->sliding ? 0 : fmaxf(0, player->groundGrace - step));
        // A tap reported as already released can still jump immediately.
        if ((player->jumpBuffered || (i == 0 && input.jumpPressed)) && player->groundGrace > 0)
        {
            player->velocity.y = 9.1f;
            player->grounded = false;
            player->groundGrace = 0;
            player->jumpBuffered = false;
            player->variableJumpActive = true;
        }
        // Cut only a controller-launched jump, never a spring, wall climb or knockback.
        if (input.jumpReleased && player->variableJumpActive)
        {
            if (player->velocity.y > releasedJumpSpeed) player->velocity.y = releasedJumpSpeed;
            player->variableJumpActive = false;
        }

        bool followGround = (player->grounded || player->sliding) &&
            fabsf(player->feet.y - FloorAt(world, player->feet)) <= 2 * contact;
        Vector2 target = desired;
        Vector2 slide = { 0 };
        Vector3 normal = followGround && !world->disableSliding ?
            GroundNormalAt(world, player->feet) : (Vector3){ 0, 1, 0 };
        bool climbing = IsClimbing(normal, movement);
        if (climbing)
        {
            // Limit speed along the surface even while sprinting.
            float speed = Vector2Length(target);
            target = Vector2Scale(target, normal.y * fminf(1, 3.2f / speed));
        }
        else if (player->sliding)
        {
            Vector2 downhill = { normal.x, normal.z };
            Vector2 downhillDirection = Vector2Normalize(downhill);
            float uphillSpeed = fminf(Vector2DotProduct(target, downhillDirection), 0);
            target = Vector2Subtract(target, Vector2Scale(downhillDirection, uphillSpeed));
            slide = Vector2Scale(downhill, gravity * normal.y);
        }

        float response = (player->grounded || climbing) ? 24.0f : (player->sliding ? 3.5f : 9.0f);
        float approach = fminf(response * step, 1);
        player->velocity.x = Lerp(player->velocity.x, target.x, approach) + slide.x * step;
        player->velocity.z = Lerp(player->velocity.z, target.y, approach) + slide.y * step;
        if (target.x == 0 && slide.x == 0 && fabsf(player->velocity.x) < 0.01f) player->velocity.x = 0;
        if (target.y == 0 && slide.y == 0 && fabsf(player->velocity.z) < 0.01f) player->velocity.z = 0;
        player->velocity.y -= gravity * step;
        MoveHorizontal(player, world, step, true, followGround, movement);
        MoveHorizontal(player, world, step, false, followGround, movement);
        MoveVertical(player, world, step, followGround, movement);
        if (player->grounded || player->sliding || player->velocity.y <= 0)
            player->variableJumpActive = false;
    }
}

Vector3 GetPlayerEye(const PlayerController *player)
{
    return Vector3Add(player->feet, (Vector3){ 0, player->eyeHeight, 0 });
}

static Vector2 UphillDirection(const PlayerController *player, const PlayerWorld *world, Vector2 movement)
{
    if (world->disableSliding || (!player->grounded && !player->sliding)) return Vector2Zero();
    Vector2 feet = {player->feet.x, player->feet.z};
    if (fabsf(player->feet.y - FloorAt(world, player->feet)) > 0.04f) return Vector2Zero();

    Vector3 normal = GroundNormalAt(world, player->feet);
    if (normal.y >= minWalkableNormalY)
    {
        Vector2 ahead = Vector2Add(feet, Vector2Scale(Vector2Normalize(movement), 0.16f));
        normal = GroundNormalAt(world, (Vector3){ahead.x, 0, ahead.y});
    }
    if (normal.y < minClimbableNormalY || normal.y >= minWalkableNormalY) return Vector2Zero();
    return Vector2Normalize((Vector2){-normal.x, -normal.z});
}

// Use the same axis-aligned footprint that the physics controller uses for walls.
static bool PushesIntoWall(const PlayerController *player, const PlayerWorld *world, Vector2 movement)
{
    Vector3 feet = player->feet;
    float r = player->radius;
    const float reach = 0.09f;
    for (size_t i = 0; i < world->boxCount; ++i)
    {
        BoundingBox box = world->boxes[i];
        if (feet.y >= box.max.y - 0.01f || feet.y + player->height <= box.min.y + 0.10f) continue;
        if (feet.z + r > box.min.z + 0.02f && feet.z - r < box.max.z - 0.02f &&
            ((movement.x > 0.14f && fabsf(feet.x + r - box.min.x) <= reach) ||
             (movement.x < -0.14f && fabsf(feet.x - r - box.max.x) <= reach))) return true;
        if (feet.x + r > box.min.x + 0.02f && feet.x - r < box.max.x - 0.02f &&
            ((movement.y > 0.14f && fabsf(feet.z + r - box.min.z) <= reach) ||
             (movement.y < -0.14f && fabsf(feet.z - r - box.max.z) <= reach))) return true;
    }
    return false;
}

static Vector2 RemoveUphill(Vector2 movement, Vector2 uphill)
{
    return Vector2Subtract(movement, Vector2Scale(uphill, fmaxf(0, Vector2DotProduct(movement, uphill))));
}

void StepClimbingPlayer(PlayerController *player, ClimbStamina *stamina, const PlayerWorld *world,
                        PlayerInput input, float dt)
{
    if (!(dt > 0)) return;
    dt = fminf(dt, 0.1f);
    Vector2 uphill = UphillDirection(player, world, input.movement);
    bool hill = Vector2DotProduct(input.movement, uphill) > 0.08f;
    bool wall = !stamina->exhausted && !input.jumpReleased &&
                PushesIntoWall(player, world, input.movement);
    if (stamina->exhausted && hill)
    {
        input.movement = RemoveUphill(input.movement, uphill);
        Vector2 velocity = RemoveUphill((Vector2){player->velocity.x, player->velocity.z}, uphill);
        player->velocity.x = velocity.x;
        player->velocity.z = velocity.y;
        hill = false;
    }
    if (wall)
    {
        input.sprint = input.jumpPressed = player->jumpBuffered = false;
        player->grounded = player->sliding = false;
        player->groundGrace = 0;
        player->velocity.y = 3.4f;
        player->variableJumpActive = false;
    }
    float heightBefore = player->feet.y;
    StepPlayer(player, world, input, dt);
    if (wall || (hill && !input.jumpPressed && player->feet.y > heightBefore + 0.001f))
    {
        stamina->used = fminf(1, stamina->used + dt * (wall ? 0.245f : 0.145f));
        stamina->recoveryDelay = 0.85f;
        stamina->exhausted = stamina->used >= 1;
    }
    else if (player->grounded && !player->sliding)
    {
        stamina->recoveryDelay = fmaxf(0, stamina->recoveryDelay - dt);
        if (stamina->recoveryDelay == 0)
        {
            stamina->used = fmaxf(0, stamina->used - 0.38f * dt);
            if (stamina->used <= 0.75f) stamina->exhausted = false;
        }
    }
}

static bool SwimHitsBox(const PlayerController *player, const PlayerWorld *physics, Vector3 point)
{
    for (size_t i = 0; i < physics->boxCount; ++i)
    {
        BoundingBox box = physics->boxes[i];
        if (point.x + player->radius > box.min.x && point.x - player->radius < box.max.x &&
            point.z + player->radius > box.min.z && point.z - player->radius < box.max.z &&
            point.y + player->height > box.min.y && point.y < box.max.y) return true;
    }
    return false;
}

void StepSwimmingPlayerWithSprint(PlayerController *player, const PlayerWorld *physics, bool paddle, bool sprint,
                                  float yaw, float pitch, float surface, float dt)
{
    if (!(dt > 0.0f)) return;
    dt = fminf(dt, 0.1f);
    pitch = Clamp(pitch, -1.15f, 1.15f);
    float thrust = paddle ? (sprint ? 9.5f : 5.5f) : 0;
    Vector3 target = { thrust * sinf(yaw) * cosf(pitch),
                       thrust * sinf(pitch) + 0.75f,
                       thrust * cosf(yaw) * cosf(pitch) };
    player->velocity = Vector3Lerp(player->velocity, target, 1 - expf(-8 * dt));
    player->grounded = player->sliding = player->jumpBuffered = false;
    player->variableJumpActive = false;
    player->groundGrace = 0;

    int steps = (int)ceilf(dt * 120);
    if (!steps) return;
    float step = dt / steps;
    for (int i = 0; i < steps; ++i)
    {
        Vector3 next = player->feet;
        float floor = FloorAt(physics, next);
        next.y = fmaxf(floor, fminf(surface - player->eyeHeight + 0.18f, next.y + player->velocity.y * step));
        if (!SwimHitsBox(player, physics, next)) player->feet.y = next.y;
        else player->velocity.y = 0;

        for (int axis = 0; axis < 2; ++axis)
        {
            next = player->feet;
            float *speed = axis ? &player->velocity.z : &player->velocity.x;
            if (axis) next.z += *speed * step;
            else next.x += *speed * step;
            // Let the shoreline lift the swimmer onto a gently rising bank.
            next.y = fmaxf(next.y, FloorAt(physics, next));
            if (next.y - player->feet.y <= 0.23f && !SwimHitsBox(player, physics, next))
                player->feet = next;
            else *speed = 0;
        }
    }
}

void StepSwimmingPlayer(PlayerController *player, const PlayerWorld *physics, bool paddle,
                        float yaw, float pitch, float surface, float dt)
{
    StepSwimmingPlayerWithSprint(player, physics, paddle, false, yaw, pitch, surface, dt);
}

Vector2 PlayerRelativeMovement(Vector2 movement, Vector2 forward)
{
    Vector2 right = {-forward.y, forward.x};
    return Vector2Add(Vector2Scale(right, movement.x), Vector2Scale(forward, movement.y));
}

void ApplyPlayerKnockback(PlayerController *player, Vector3 origin, Vector2 fallback, float speed, float lift)
{
    Vector2 away = {player->feet.x-origin.x, player->feet.z-origin.z};
    if (Vector2LengthSqr(away)<0.0001f) away = fallback;
    if (Vector2LengthSqr(away)<0.0001f) away = (Vector2){0,1};
    away = Vector2Scale(Vector2Normalize(away),speed);
    player->velocity = (Vector3){away.x,lift,away.y};
    player->grounded = player->sliding = player->jumpBuffered = false;
    player->variableJumpActive = false;
    player->groundGrace = 0;
}
