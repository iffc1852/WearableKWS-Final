#pragma once
#include <stdint.h>
typedef struct {uint64_t next_us;} feed_gate;
enum {FEED_GATE_READY=0,FEED_GATE_PACE=1,FEED_GATE_CREDIT=2};
/* Pre-call guard only. No retry of an ambiguous/failed feed is ever permitted. */
static inline int feed_gate_check(const feed_gate *g,uint64_t now,uint32_t sent,uint32_t fetched,uint32_t n,uint32_t limit){
    uint32_t outstanding=sent-fetched;
    if(outstanding>limit || n>limit-outstanding)return FEED_GATE_CREDIT;
    return now<g->next_us?FEED_GATE_PACE:FEED_GATE_READY;
}
static inline void feed_gate_accept(feed_gate *g,uint64_t now,uint32_t n){
    /* Absolute no-catch-up pacing: never burst to repay a late producer. */
    g->next_us=now+((uint64_t)n*1000000u/16000u);
}
