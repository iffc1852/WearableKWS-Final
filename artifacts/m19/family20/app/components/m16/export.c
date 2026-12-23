#include "m16.h"
#include <stdio.h>
#include <stdarg.h>
#include <inttypes.h>
#include <string.h>
static int emit(char *o,size_t cap,size_t *at,const char *fmt,...){if(*at>=cap)return -1;va_list ap;va_start(ap,fmt);int n=vsnprintf(o+*at,cap-*at,fmt,ap);va_end(ap);if(n<0||(size_t)n>=cap-*at)return -1;*at+=(size_t)n;return 0;}
static const char *states[]={"pending","inflight","acked","unknown","failed"};
int m16_json(const m16_ctx *c,const char *device,char *out,size_t cap){
 if(!c||!device||strlen(device)!=12||!out)return -1;size_t at=0;if(emit(out,cap,&at,"["))return -2;
 for(unsigned i=0;i<c->raw.count;i++){const wk_event *e=c->raw.events+i;const m16_group *g=c->group+c->raw_group[i];const wk_event *head=c->raw.events+g->head;char native[32]="null";if(c->native_available[i])snprintf(native,sizeof(native),"%"PRIu64,c->native_seq[i]);
  if(emit(out,cap,&at,"%s{\"event_id\":\"%s-%"PRIu64"\",\"device_id\":\"%s\",\"boot_id\":\"%s\",\"command_id\":%"PRIu32",\"keyword\":\"%s\",\"uptime_ms\":%"PRIu64",\"utc_ms\":%"PRId64",\"time_source\":\"%s\",\"native_seq\":%s,\"native_details_available\":%s,\"native_probability\":%.9g,\"notification_id\":\"%s-%"PRIu64"\",\"merged_count\":%u,\"delivery_state\":\"%s\",\"attempts\":%u,\"last_result\":%u,\"message_id\":%"PRIu64"}",i?",":"",e->boot_id,e->sequence,device,e->boot_id,e->keyword,wk_keyword(e->keyword),e->uptime_ms,e->utc_ms,e->utc_ms<0?"uptime_only":"trusted_usb_pc_anchor",native,c->native_available[i]?"true":"false",(double)e->kws_score,head->boot_id,head->sequence,g->count,states[g->state],g->attempts,g->result,g->message_id))return -2;
 }if(emit(out,cap,&at,"]"))return -2;return (int)at;
}
int m16_csv(const m16_ctx *c,const char *device,char *out,size_t cap){
 if(!c||!device||strlen(device)!=12||!out)return -1;size_t at=0;if(emit(out,cap,&at,"event_id,device_id,boot_id,command_id,keyword,uptime_ms,utc_ms,time_source,native_probability,notification_id,merged_count,state,attempts,last_result\r\n"))return -2;
 for(unsigned i=0;i<c->raw.count;i++){const wk_event *e=c->raw.events+i;const m16_group *g=c->group+c->raw_group[i];const wk_event *h=c->raw.events+g->head;
  if(emit(out,cap,&at,"%s-%"PRIu64",%s,%s,%"PRIu32",%s,%"PRIu64",%"PRId64",%s,%.9g,%s-%"PRIu64",%u,%s,%u,%u\r\n",e->boot_id,e->sequence,device,e->boot_id,e->keyword,wk_keyword(e->keyword),e->uptime_ms,e->utc_ms,e->utc_ms<0?"uptime_only":"trusted_usb_pc_anchor",(double)e->kws_score,h->boot_id,h->sequence,g->count,states[g->state],g->attempts,g->result))return -2;
 }return (int)at;
}
