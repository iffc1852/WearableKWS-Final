#pragma once
#include <stdint.h>
#include <stdlib.h>
#define METRIC_WINDOW 128
typedef struct {uint32_t values[METRIC_WINDOW],next,filled;uint64_t count,sum;} rolling_metric;
static inline void metric_record(rolling_metric *m,uint32_t us){m->values[m->next]=us;m->next=(m->next+1)%METRIC_WINDOW;if(m->filled<METRIC_WINDOW)m->filled++;m->count++;m->sum+=us;}
static inline int metric_compare(const void *a,const void *b){uint32_t x=*(const uint32_t *)a,y=*(const uint32_t *)b;return (x>y)-(x<y);}
/* Caller supplies scratch storage; no heap allocation or large task stack array. */
static inline uint32_t metric_percentile(const rolling_metric *m,unsigned percent,uint32_t *work){
 if(!m->filled)return 0;
 for(unsigned i=0;i<m->filled;i++)work[i]=m->values[i];
 qsort(work,m->filled,sizeof(*work),metric_compare);
 unsigned k=(m->filled*percent+99)/100;if(k<1)k=1;if(k>m->filled)k=m->filled;
 return work[k-1];
}
