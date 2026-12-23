#pragma once
#include <stdint.h>
#include <stdbool.h>
/* Raw decoder output is always logged. This policy only limits repeated events. */
typedef struct {uint64_t last_us[20];bool seen[20];} m15_event_policy;
static inline int m15_event_accept(m15_event_policy *p,unsigned id,uint64_t now){
    if(!p || id<1 || id>20)return 0;
    unsigned k=id-1;
    if(p->seen[k] && (now<p->last_us[k] || now-p->last_us[k]<600000))return 0;
    p->seen[k]=true;p->last_us[k]=now;return 1;
}
