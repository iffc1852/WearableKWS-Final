#include "wk_ab.h"
#include <string.h>
#include <limits.h>
size_t wab_bytes(void){return sizeof(wab_audio);}
int wab_init(wab_audio *a,int consent){if(!a||(consent!=0&&consent!=1))return -1;memset(a,0,sizeof(*a));a->enabled=consent;return 0;}
int wab_disable(wab_audio *a){return wab_init(a,0);}
int wab_push(wab_audio *a,const int16_t *pcm,size_t n,uint64_t offset){
 if(!a||!pcm||!n||n>320||offset>UINT64_MAX-n)return -1;
 if(!a->enabled)return 0;
 if(a->seen&&offset<a->next)return -2;
 if(a->seen&&offset!=a->next){
  a->gaps++;a->filled=a->pos=0;
  for(unsigned k=0;k<WAB_SLOTS;k++)if(a->clips[k].state==WAB_COLLECTING){memset(a->clips[k].pcm,0,sizeof(a->clips[k].pcm));a->clips[k].used=0;a->clips[k].state=WAB_INVALID;}
 }
 for(size_t i=0;i<n;i++){
  a->pre[a->pos]=pcm[i];a->pos=(a->pos+1)%WAB_PRE;if(a->filled<WAB_PRE)a->filled++;
  for(unsigned k=0;k<WAB_SLOTS;k++){
   wab_clip *c=&a->clips[k];if(c->state!=WAB_COLLECTING)continue;
   uint64_t at=offset+i;if(at<c->trigger)continue;
   if(c->used>=WAB_SAMPLES){c->state=WAB_INVALID;continue;}
   c->pcm[c->used++]=pcm[i];if(c->used==WAB_SAMPLES)c->state=WAB_READY;
  }
 }
 a->seen=1;a->next=offset+n;return 0;
}
int wab_trigger(wab_audio *a,uint64_t seq,uint64_t trigger){
 if(!a||!seq||!a->enabled||!a->seen||trigger!=a->next||trigger<WAB_PRE||trigger>UINT64_MAX-WAB_POST)return -1;
 for(unsigned k=0;k<WAB_SLOTS;k++)if(a->clips[k].state&&a->clips[k].event_seq==seq)return a->clips[k].trigger==trigger?(int)k:-4;
 if(a->filled<WAB_PRE){a->rejected++;return -2;}
 for(unsigned k=0;k<WAB_SLOTS;k++)if(a->clips[k].state==WAB_FREE){
  wab_clip *c=&a->clips[k];memset(c,0,sizeof(*c));c->event_seq=seq;c->trigger=trigger;c->start=trigger-WAB_PRE;c->end=trigger+WAB_POST;c->used=WAB_PRE;c->state=WAB_COLLECTING;
  uint32_t tail=WAB_PRE-a->pos;memcpy(c->pcm,a->pre+a->pos,tail*sizeof(int16_t));if(a->pos)memcpy(c->pcm+tail,a->pre,a->pos*sizeof(int16_t));return (int)k;
 }
 a->rejected++;return -3;
}
int wab_release(wab_audio *a,unsigned k){if(!a||k>=WAB_SLOTS)return -1;memset(&a->clips[k],0,sizeof(a->clips[k]));return 0;}
static void put16(uint8_t *p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static void put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
int wab_header(uint8_t *p,size_t cap,uint32_t n){
 if(!p||cap<44||!n||n>(UINT32_MAX-36)/2)return -1;
 memcpy(p,"RIFF",4);put32(p+4,36+n*2);memcpy(p+8,"WAVEfmt ",8);put32(p+16,16);put16(p+20,1);put16(p+22,1);put32(p+24,16000);put32(p+28,32000);put16(p+32,2);put16(p+34,16);memcpy(p+36,"data",4);put32(p+40,n*2);return 44;
}
int wab_wav(const wab_audio *a,unsigned k,uint8_t *p,size_t cap){
 if(!a||!a->enabled||k>=WAB_SLOTS||a->clips[k].state!=WAB_READY||a->clips[k].used!=WAB_SAMPLES||cap<44+WAB_SAMPLES*2)return -1;
 if(wab_header(p,cap,WAB_SAMPLES)<0)return -1;
 for(unsigned i=0;i<WAB_SAMPLES;i++) {
  put16(p+44+2*i,(uint16_t)a->clips[k].pcm[i]);
 }
 return 44+WAB_SAMPLES*2;
}
