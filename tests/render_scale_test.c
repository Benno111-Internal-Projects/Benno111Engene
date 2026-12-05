#include "../framework/render_scale.h"
#include <assert.h>
#include <limits.h>
int main(void)
{
    assert(ScaledRenderDimension(1920,50)==960);
    assert(ScaledRenderDimension(1080,75)==810);
    assert(ScaledRenderDimension(2560,100)==2560);
    assert(ScaledRenderDimension(1333,67)==893);
    assert(ScaledRenderDimension(1,50)==1);
    assert(ScaledRenderDimension(0,50)==0);
    assert(ScaledRenderDimension(-1,75)==0);
    assert(ScaledRenderDimension(INT_MAX,100)==INT_MAX);
    assert(ClampRenderScale(49)==50&&ClampRenderScale(101)==100);
    for(int width=1;width<=4096;++width){
        int last=0;
        for(int p=50;p<=100;++p){
            int result=ScaledRenderDimension(width,p);
            assert(result>=last&&result<=width&&result>=1);
            last=result;
        }
    }
    return 0;
}
