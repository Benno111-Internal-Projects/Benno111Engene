#include "../framework/pathfinding.h"
#include <assert.h>
static bool open_cell(void *ctx,int x,int y){(void)ctx;return x!=2||y==3;}
int main(void){NavScratch s;NavPoint p[64];int n=NavFind(&s,5,5,(NavPoint){0,0},(NavPoint){4,0},open_cell,0,100,p,64);assert(n==10);assert(p[n-1].x==4&&p[n-1].y==0);assert(NavFind(&s,5,5,(NavPoint){0,0},(NavPoint){4,0},open_cell,0,1,p,64)==0);return 0;}
