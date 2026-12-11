#include "rl_metal_compat_policy.h"
#include <stdio.h>
#define CHECK(x) do { if(!(x)){fprintf(stderr,"%s failed at %d\n",#x,__LINE__);return 1;} } while(0)
int main(void)
{
    CHECK(rlMetalCompatPixelBytes(1334,750)==4002000);
    CHECK(rlMetalCompatPixelBytes(4096,4096)==67108864);
    CHECK(rlMetalCompatPixelBytes(0,750)==0);
    CHECK(rlMetalCompatPixelBytes(-1,750)==0);
    CHECK(rlMetalCompatPixelBytes(4097,1)==0);
    CHECK(rlMetalCompatPixelBytes(1,2147483647)==0);
    uint8_t p[]={1,2,3,0,4,5,6,128,7,8,9,255};
    rlMetalCompatOpaque(p,sizeof(p));
    CHECK(p[0]==1&&p[1]==2&&p[2]==3&&p[3]==255);
    CHECK(p[4]==4&&p[5]==5&&p[6]==6&&p[7]==255);
    CHECK(p[8]==7&&p[9]==8&&p[10]==9&&p[11]==255);
    CHECK(!rlMetalCompatShouldFallback(0));
    CHECK(!rlMetalCompatShouldFallback(2));
    CHECK(rlMetalCompatShouldFallback(3));
    puts("12 Metal compatibility policy checks passed");return 0;
}
