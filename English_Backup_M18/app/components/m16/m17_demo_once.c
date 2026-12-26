#include "m17_demo_once.h"
#include <string.h>
static int valid(const char *p){if(!p||strlen(p)!=32)return 0;
 for(int i=0;i<32;i++)if(!((p[i]>='0'&&p[i]<='9')||(p[i]>='a'&&p[i]<='f')))return 0;
 return 1;}
void demo_once_init(demo_once *d,const char challenge[33],uint64_t expires){
 if(!d)return;memset(d,0,sizeof(*d));if(valid(challenge))memcpy(d->challenge,challenge,33);
 d->expires_ms=expires;}
int demo_once_arm(demo_once *d,const char *challenge,uint64_t now,int approved,int ready){
 if(!d||!valid(challenge)||!approved||!ready||d->armed||d->attempted||
    !d->challenge[0]||strcmp(d->challenge,challenge)||now>=d->expires_ms)return -1;
 d->armed=1;return 0;}
int demo_once_begin(demo_once *d,uint64_t now,int committed){
 if(!d||!d->armed||d->attempted||now>=d->expires_ms)return -1;
 if(!committed){d->armed=0;return -2;}
 d->attempted=1;d->armed=0;return 0;}
int demo_once_can_retry(const demo_once *d){(void)d;return 0;}
