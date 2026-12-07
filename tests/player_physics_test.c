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
    // A held jump retains its full height; a quick release sharply reduces it.
    PlayerController full=SpawnPlayer((Vector2){0,0},&world), tap=full;
    float fullPeak=floor,tapPeak=floor;
    for(int i=0;i<120;++i){
        StepPlayer(&full,&world,(PlayerInput){.jumpPressed=i==0},1.0f/120);
        StepPlayer(&tap,&world,(PlayerInput){.jumpPressed=i==0,.jumpReleased=i>=1},1.0f/120);
        fullPeak=fmaxf(fullPeak,full.feet.y);tapPeak=fmaxf(tapPeak,tap.feet.y);
    }
    assert(fullPeak-floor>2.4f);
    assert(tapPeak-floor<(fullPeak-floor)*.35f);
    PlayerController impulse=SpawnPlayer((Vector2){0,0},&world);
    ApplyPlayerKnockback(&impulse,(Vector3){0,0,-1},(Vector2){0,1},2,6);
    StepPlayer(&impulse,&world,(PlayerInput){.jumpReleased=true},1.0f/120);
    assert(impulse.velocity.y>5.5f);
    PlayerController shortTap=SpawnPlayer((Vector2){0,0},&world);
    StepPlayer(&shortTap,&world,(PlayerInput){.jumpPressed=true,.jumpReleased=true},1.0f/120);
    assert(shortTap.feet.y>floor && shortTap.velocity.y<3.2f);
    // Sprint is a swimming thrust modifier, not a way to move without paddling.
    PlayerController normal=SpawnPlayer((Vector2){0,0},&world),fast=normal,idle=normal;
    normal.feet.y=fast.feet.y=idle.feet.y=-3;
    for(int i=0;i<60;++i){
        StepSwimmingPlayerWithSprint(&normal,&world,true,false,0,0,0,1.0f/60);
        StepSwimmingPlayerWithSprint(&fast,&world,true,true,0,0,0,1.0f/60);
        StepSwimmingPlayerWithSprint(&idle,&world,false,true,0,0,0,1.0f/60);
    }
    assert(fast.feet.z>normal.feet.z*1.6f);
    assert(fabsf(idle.feet.z)<.001f);
    assert(!fast.variableJumpActive);
    return 0;
}
