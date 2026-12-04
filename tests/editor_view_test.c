#include "../framework/editor_view.h"
#include <assert.h>
#include <math.h>

int main(void)
{
    EngineOrbitCamera camera={.orbit=0,.tilt=.59f,.distance=105};
    Rectangle view={10,10,300,300};
    EngineOrbitDrag(&camera,(InputPointer){.position={0,0},.pressed=true,.down=true},view,-1.1f,true);
    EngineOrbitDrag(&camera,(InputPointer){.position={100,100},.down=true},view,-1.1f,true);
    assert(camera.orbit==0 && !camera.dragging);
    EngineOrbitDrag(&camera,(InputPointer){.position={100,100},.pressed=true,.down=true},view,-1.1f,true);
    EngineOrbitDrag(&camera,(InputPointer){.position={150,120},.down=true},view,-1.1f,true);
    assert(fabsf(camera.orbit-.3f)<.001f);
    EngineOrbitDrag(&camera,(InputPointer){0},view,-1.1f,true);
    assert(!camera.dragging);
    EngineOrbitAdjust(&camera,0,100,-1000,-1.1f);
    assert(camera.tilt==1.45f && camera.distance==25);
    Rectangle first=EngineEditorToolBounds(view,(Vector2){0},1000,720,0,26,true);
    Rectangle third=EngineEditorToolBounds(view,(Vector2){0},1000,720,2,26,true);
    assert(third.x>first.x && third.y==first.y && third.x+third.width<=1000);
    return 0;
}
