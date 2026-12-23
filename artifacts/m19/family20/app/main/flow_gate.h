#pragma once
#include <stdint.h>
#include <stdbool.h>
/* During capture backlog, process at most two MN frames between idle ticks.
 * Never change AFE credit or bypass the producer's bounded wait. */
static inline bool flow_detect_delay(unsigned queued,uint64_t seq){
 return queued<2u || (seq&1u)==0;
}
enum {FLOW_READY=0,FLOW_WAIT_CREDIT=1,FLOW_YIELD=2};
typedef struct {unsigned burst;bool catchup;} flow_gate;
/* Pipeline accounting limit, NOT a measurement of private AFE Ring occupancy. */
static inline int flow_check(flow_gate *g,unsigned queued,uint32_t accepted,uint32_t fetched,uint32_t n,uint32_t credit){
 if(!g->catchup && queued>=2)g->catchup=true;
 else if(g->catchup && queued==0)g->catchup=false;
 uint32_t inflight=accepted-fetched;
 if(inflight>credit || n>credit-inflight)return FLOW_WAIT_CREDIT;
 if(g->burst>=(g->catchup?4u:2u))return FLOW_YIELD;
 return FLOW_READY;
}
static inline void flow_accepted(flow_gate *g){g->burst++;}
static inline void flow_yielded(flow_gate *g){g->burst=0;}
static inline void flow_queue_wait(flow_gate *g,uint64_t waited_us){if(waited_us>=1000)g->burst=0;}
