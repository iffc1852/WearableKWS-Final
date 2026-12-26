#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define CN_MAX_FEED 2048
typedef int (*cn_feed_fn)(void *context,const int16_t *pcm,size_t samples);
typedef struct {
    int16_t pcm[CN_MAX_FEED];
    size_t wanted,filled;
    uint64_t expected;
    bool initialized,failed;
} cn_stream;
bool cn_init(cn_stream *s,size_t feed_samples);
/* Offsets are capture sample indexes; any discontinuity permanently fails this context. */
bool cn_push(cn_stream *s,const int16_t *pcm,size_t n,uint64_t offset,cn_feed_fn feed,void *context);
