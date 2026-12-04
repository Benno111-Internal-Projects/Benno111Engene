#include "physics.h"
#include "raymath.h"

#include <math.h>
#include <stddef.h>

static void StepSphere(PhysicsSphere *body, float floorHeight, PhysicsGroundHeight height,
                       const void *surface, float dt)
{
    if (body->resting || !(dt > 0.0f)) return;

    const float gravity = 9.81f;
    dt = fminf(dt, 0.1f);
    int steps = (int)ceilf(dt * 120.0f);
    float step = dt / steps;

    for (int i = 0; i < steps; ++i)
    {
        body->velocity.y -= gravity * step;
        body->position = Vector3Add(body->position, Vector3Scale(body->velocity, step));
        float ground = height ? height(surface, body->position.x, body->position.z) : floorHeight;
        float floorCenter = ground + body->radius;
        if (body->position.y > floorCenter) continue;

        body->position.y = floorCenter;
        if (body->velocity.y >= 0.0f) continue;

        body->velocity.y *= -Clamp(body->restitution, 0.0f, 1.0f);
        body->velocity.x *= 0.7f;
        body->velocity.z *= 0.7f;
        if (body->velocity.y < 0.35f)
        {
            body->velocity = Vector3Zero();
            body->resting = true;
            break;
        }
    }
}


void StepPhysicsSphere(PhysicsSphere *body, float floorHeight, float dt)
{
    StepSphere(body, floorHeight, NULL, NULL, dt);
}

void StepPhysicsSphereOnSurface(PhysicsSphere *body, PhysicsGroundHeight height,
                               const void *surface, float dt)
{
    StepSphere(body, 0, height, surface, dt);
}

static bool PhysicsPointInBox(Vector3 point, BoundingBox box)
{
    return point.x >= box.min.x && point.x <= box.max.x &&
           point.y >= box.min.y && point.y <= box.max.y &&
           point.z >= box.min.z && point.z <= box.max.z;
}

Vector3 ResolvePhysicsPointBox(Vector3 previous, Vector3 point, BoundingBox box)
{
    Vector3 delta = Vector3Subtract(point, previous);
    float travel = Vector3Length(delta);
    bool startedInside = PhysicsPointInBox(previous, box);
    if (!startedInside && travel > 0.0001f)
    {
        RayCollision hit = GetRayCollisionBox((Ray){previous, Vector3Scale(delta, 1.0f / travel)}, box);
        if (hit.hit && hit.distance >= 0 && hit.distance <= travel)
        {
            Vector3 offset = Vector3Subtract(point, hit.point);
            float intoSurface = Vector3DotProduct(offset, hit.normal);
            if (intoSurface < 0)
                return Vector3Add(point, Vector3Scale(hit.normal, 0.001f - intoSurface));
        }
    }
    if (!PhysicsPointInBox(point, box)) return point;

    // A solid can already overlap a node when the player moves between frames.
    const float distances[] = {point.x - box.min.x, box.max.x - point.x,
                               point.y - box.min.y, box.max.y - point.y,
                               point.z - box.min.z, box.max.z - point.z};
    const Vector3 normals[] = {{-1,0,0}, {1,0,0}, {0,-1,0}, {0,1,0}, {0,0,-1}, {0,0,1}};
    int face = 0;
    for (int i = 1; i < 6; ++i)
        if (distances[i] < distances[face]) face = i;
    return Vector3Add(point, Vector3Scale(normals[face], distances[face] + 0.001f));
}
