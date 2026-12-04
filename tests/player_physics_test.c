#include "../framework/player.h"
#include <assert.h>
#include <math.h>

static float Ground(const void *ctx,float x,float z) { (void)x;(void)z;return *(const float *)ctx; }

int main(void)
{
    float floor=-5;
    PlayerWorld world={.groundHeight=Ground,.ground=&floor};
    PlayerController p=SpawnPlayer((Vector2){0,0},&world);
    ClimbStamina stamina={0};
    StepClimbingPlayer(&p,&stamina,&world,(PlayerInput){.movement={1,0},.jumpReleased=true},.05f);
    assert(p.feet.x>0 && p.grounded && stamina.used==0);
    p.feet=(Vector3){0,-2,0};p.velocity=(Vector3){0};p.grounded=true;
    StepSwimmingPlayer(&p,&world,true,0,0,0,.05f);
    assert(p.feet.z>0 && !p.grounded && !p.sliding);
    Vector3 before=p.feet;
    StepSwimmingPlayer(&p,&world,true,0,0,0,0);
    assert(p.feet.x==before.x && p.feet.y==before.y && p.feet.z==before.z);
    BoundingBox box={{-1,-1,-1},{1,1,1}};
    Vector3 resolved=ResolvePhysicsPointBox((Vector3){-2,0,0},(Vector3){2,0,0},box);
    assert(resolved.x < -1);
    resolved=ResolvePhysicsPointBox((Vector3){0,0,0},(Vector3){0,0,0},box);
    assert(resolved.x < -1);
    Vector2 m=PlayerRelativeMovement((Vector2){1,0},(Vector2){0,1});
    assert(m.x==-1 && m.y==0);
    p.feet=(Vector3){2,0,0};p.grounded=true;p.jumpBuffered=true;
    ApplyPlayerKnockback(&p,(Vector3){0,0,0},(Vector2){0,1},4,3);
    assert(p.velocity.x==4 && p.velocity.y==3 && !p.grounded && !p.jumpBuffered);
    ApplyPlayerKnockback(&p,p.feet,(Vector2){0,-1},4,3);
    assert(p.velocity.z==-4);
    return 0;
}
