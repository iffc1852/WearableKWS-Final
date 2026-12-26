#ifndef WK_AB_H
#define WK_AB_H
#include <stdint.h>
#include <stddef.h>
#define WAB_PRE 32000u
#define WAB_POST 64000u
#define WAB_SAMPLES (WAB_PRE+WAB_POST)
#define WAB_SLOTS 2u
/* Single audio worker owns this context. Sender must copy/lease READY slots
 * using the caller's mutex; never hold that mutex across network operations.
 * Explicit consent enables storage. No heap allocation, no networking here. */
enum {WAB_FREE,WAB_COLLECTING,WAB_READY,WAB_INVALID};
typedef struct {uint64_t event_seq,trigger,start,end;uint32_t used,state;int16_t pcm[WAB_SAMPLES];} wab_clip;
typedef struct {uint64_t next;uint32_t pos,filled,gaps,rejected;int enabled,seen;int16_t pre[WAB_PRE];wab_clip clips[WAB_SLOTS];} wab_audio;
size_t wab_bytes(void);
int wab_init(wab_audio *,int consent);
int wab_push(wab_audio *,const int16_t *,size_t,uint64_t offset);
/* trigger is sample boundary immediately AFTER received audio. Delayed KWS
 * timestamps are rejected explicitly (requires a larger history in future).
 * idempotent while slot leased; caller owns globally unique boot+event_seq. */
int wab_trigger(wab_audio *,uint64_t event_seq,uint64_t trigger);
int wab_release(wab_audio *,unsigned slot);
int wab_disable(wab_audio *);
int wab_wav(const wab_audio *,unsigned slot,uint8_t *out,size_t capacity);
int wab_header(uint8_t *out,size_t capacity,uint32_t samples);
#endif
