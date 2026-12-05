#include "../framework/tiled_light_grid.h"
#include <assert.h>
#include <string.h>
int main(void) {
    unsigned char grid[4*4*8]={0};
    EngineBinViewLight(grid,64,64,0,0,10,1,1,1);
    for(int y=0;y<4;y++)for(int x=0;x<4;x++)
        assert(grid[(y*4+x)*8]==((x>=1&&x<=2&&y>=1&&y<=2)?1:0));
    memset(grid,0,sizeof(grid));
    EngineBinViewLight(grid,64,64,100,0,10,1,1,1);
    EngineBinViewLight(grid,64,64,0,0,-10,1,1,1);
    for(int i=0;i<128;i++) assert(grid[i]==0);
    for(int id=1;id<=9;id++)EngineBinViewLight(grid,64,64,0,0,.5f,1,1,id);
    for(int i=0;i<128;i++)assert(grid[i]==i%8+1);
    unsigned char odd[3*2*8]={0};
    EngineBinViewLight(odd,33,17,0,0,.5f,1,1,32);
    for(int i=0;i<6;i++)assert(odd[i*8]==32);
    // Initial empty grid, stable frame, changed light IDs, and removal.
    unsigned char a[16]={0},b[16]={0},*current=a,*uploaded=b;
    assert(!EngineCommitTileGrid(&current,&uploaded,sizeof(a)));
    current[0]=1;
    assert(EngineCommitTileGrid(&current,&uploaded,sizeof(a)));
    assert(uploaded==a && uploaded[0]==1 && current==b);
    current[0]=1;
    assert(!EngineCommitTileGrid(&current,&uploaded,sizeof(a)));
    memset(current,0,sizeof(a));
    assert(EngineCommitTileGrid(&current,&uploaded,sizeof(a)));
    assert(uploaded==b && uploaded[0]==0);
    return 0;
}
