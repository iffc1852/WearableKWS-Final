#pragma once
#include <stdint.h>
#include <string.h>

/* 64 recent AFE fetch states, about 2 s at 32 ms/frame. No PCM is retained.
 * AFE fetch time approximates audio time; this is diagnostic, not an acoustic
 * alignment guarantee or an enabled notification filter. */
#define M19_VAD_RING 64
typedef struct {
    uint64_t at_us[M19_VAD_RING];
    uint8_t speech[M19_VAD_RING];
    uint8_t head,count;
} m19_vad_shadow;
typedef struct {unsigned frames,speech_frames,ratio_pct,longest_ms;int candidate;} m19_vad_view;
static inline void m19_vad_add(m19_vad_shadow *s,uint64_t at_us,int state){
    if(!s || (state!=0 && state!=1))return;
    if(s->count && at_us<s->at_us[(s->head+M19_VAD_RING-1)%M19_VAD_RING])return;
    s->at_us[s->head]=at_us;s->speech[s->head]=(uint8_t)state;
    s->head=(uint8_t)((s->head+1)%M19_VAD_RING);
    if(s->count<M19_VAD_RING)s->count++;
}
static inline m19_vad_view m19_vad_check(const m19_vad_shadow *s,uint64_t at_us,unsigned frame_ms){
    m19_vad_view v={0};if(!s||!frame_ms)return v;
    unsigned run=0;uint64_t prior=0;
    for(unsigned k=0;k<s->count;k++){
        unsigned i=(s->head+M19_VAD_RING-s->count+k)%M19_VAD_RING;
        uint64_t t=s->at_us[i];
        if(t>at_us||at_us-t>1500000)continue;
        v.frames++;
        if(prior && t-prior>100000)run=0;
        if(s->speech[i]){v.speech_frames++;run++;if(run*frame_ms>v.longest_ms)v.longest_ms=run*frame_ms;}
        else run=0;
        prior=t;
    }
    if(v.frames)v.ratio_pct=100*v.speech_frames/v.frames;
    v.candidate=v.frames>=8 && v.ratio_pct>=25 && v.longest_ms>=128;
    return v;
}
