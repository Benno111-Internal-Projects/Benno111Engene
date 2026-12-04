#ifndef BENNO_PATHFINDING_H
#define BENNO_PATHFINDING_H
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
enum { NAV_MAX_SIDE=33, NAV_MAX_NODES=1089 };
typedef struct {int x,y;} NavPoint;
typedef bool (*NavPassable)(void *,int,int);
typedef struct {int g[NAV_MAX_NODES],parent[NAV_MAX_NODES],heap[NAV_MAX_NODES],index[NAV_MAX_NODES]; unsigned char cell[NAV_MAX_NODES];} NavScratch;
static inline int NavH(int id,int w,NavPoint goal){return abs(id%w-goal.x)+abs(id/w-goal.y);}
static inline int NavScore(NavScratch *s,int id,int w,NavPoint goal){return s->g[id]+NavH(id,w,goal);}
static inline void NavSwap(NavScratch *s,int a,int b){int t=s->heap[a];s->heap[a]=s->heap[b];s->heap[b]=t;s->index[s->heap[a]]=a;s->index[s->heap[b]]=b;}
static inline int NavFind(NavScratch *s,int w,int h,NavPoint start,NavPoint goal,NavPassable pass,void *ctx,int budget,NavPoint *out,int cap){
 if(w<1||h<1||w>NAV_MAX_SIDE||h>NAV_MAX_SIDE||start.x<0||start.y<0||start.x>=w||start.y>=h||goal.x<0||goal.y<0||goal.x>=w||goal.y>=h||cap<1)return 0;
 int count=w*h,src=start.y*w+start.x,dst=goal.y*w+goal.x,size=1;
 memset(s->cell,0,(size_t)count);for(int i=0;i<count;i++){s->g[i]=100000;s->index[i]=-1;}
 s->g[src]=0;s->parent[src]=-1;s->heap[0]=src;s->index[src]=0;s->cell[src]=1;
 while(size&&budget-->0){int u=s->heap[0];s->index[u]=-2;--size;if(size){s->heap[0]=s->heap[size];s->index[s->heap[0]]=0;for(int i=0;;){int a=2*i+1,b=a+1;if(a>=size)break;if(b<size&&NavScore(s,s->heap[b],w,goal)<NavScore(s,s->heap[a],w,goal))a=b;if(NavScore(s,s->heap[i],w,goal)<=NavScore(s,s->heap[a],w,goal))break;NavSwap(s,i,a);i=a;}}
 if(u==dst){int n=0;for(int v=u;v!=src;v=s->parent[v])s->heap[n++]=v;int len=n<cap?n:cap;for(int i=0;i<len;i++){int v=s->heap[n-1-i];out[i]=(NavPoint){v%w,v/w};}return len;}
 const int dx[]={1,-1,0,0},dy[]={0,0,1,-1};for(int k=0;k<4;k++){int x=u%w+dx[k],y=u/w+dy[k];if(x<0||y<0||x>=w||y>=h)continue;int v=y*w+x;if(s->index[v]==-2||s->g[v]<=s->g[u]+1)continue;if(!s->cell[v])s->cell[v]=pass(ctx,x,y)?1:2;if(s->cell[v]==2)continue;s->g[v]=s->g[u]+1;s->parent[v]=u;int i=s->index[v];if(i<0){i=size++;s->heap[i]=v;s->index[v]=i;}while(i>0){int p=(i-1)/2;if(NavScore(s,s->heap[p],w,goal)<=NavScore(s,v,w,goal))break;NavSwap(s,p,i);i=p;}}
 }return 0;
}
#endif
