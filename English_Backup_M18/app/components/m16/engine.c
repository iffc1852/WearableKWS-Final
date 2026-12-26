/* M10 delivery lifecycle + original v1 CRC journal, independent M16 namespace. */
#include "m16.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <inttypes.h>
#include <math.h>
#include <errno.h>
static uint32_t crc(const char *p){uint32_t c=~0u;while(*p){c^=(unsigned char)*p++;for(int k=0;k<8;k++)c=(c>>1)^((0u-(c&1))&0xedb88320u);}return ~c;}
static int raw_index(const m16_ctx *c,const char *boot,uint64_t seq){for(unsigned i=0;i<c->raw.count;i++)if(c->raw.events[i].sequence==seq&&!strcmp(c->raw.events[i].boot_id,boot))return (int)i;return -1;}
static int group_raw(m16_ctx *c,unsigned i){
 const wk_event *e=c->raw.events+i;
 for(unsigned g=0;g<c->groups;g++){const wk_event *a=c->raw.events+c->group[g].head;
  if(e->keyword==a->keyword&&!strcmp(e->boot_id,a->boot_id)&&e->uptime_ms>=a->uptime_ms&&e->uptime_ms-a->uptime_ms<c->cooldown_ms){c->group[g].count++;c->raw_group[i]=g;return (int)g;}}
 if(c->groups>=WK_EVENTS)return -1;
 unsigned g=c->groups++;c->group[g]=(m16_group){.head=i,.count=1,.state=M16_PENDING};c->raw_group[i]=g;return (int)g;
}
static int append(m16_ctx *c,const char *payload){
 size_t n=strlen(payload)+11;if(c->blocked||c->journal_bytes+n>6144){c->blocked=1;return -2;}
 if(wk_store_append_raw(c->journal,payload)){c->blocked=1;return -3;}c->journal_bytes+=(uint32_t)n;return 0;
}
static int group_save(m16_ctx *c,unsigned g,const m16_group *row){
 const wk_event *e=c->raw.events+row->head;char payload[256];
 int n=snprintf(payload,sizeof(payload),"N|%s|%"PRIu64"|%u|%u|%"PRIu64"|%"PRIu64"|%u|%u",e->boot_id,e->sequence,row->state,row->attempts,row->message_id,row->next_ms,row->result,row->sent_count);
 if(n<0||(size_t)n>=sizeof(payload)||append(c,payload))return -1;c->group[g]=*row;return 0;
}
int m16_open(m16_ctx *c,const char *boot,const char *events,const char *journal,unsigned cooldown){
 if(!c||!events||!journal||strlen(events)>=256||strlen(journal)>=256||cooldown<100||cooldown>60000)return -1;
 memset(c,0,sizeof(*c));snprintf(c->events,sizeof(c->events),"%s",events);snprintf(c->journal,sizeof(c->journal),"%s",journal);c->cooldown_ms=cooldown;
 help_gate_init(&c->single_help);
 if(wk_store_open(&c->raw,boot,events)||c->raw.storage_fault){c->blocked=1;return -2;}
 for(unsigned i=0;i<c->raw.count;i++)if(group_raw(c,i)<0){c->blocked=1;return -3;}
 char context[128];snprintf(context,sizeof(context),"C|M16-v1|%u|%s",cooldown,M16_MODEL);
 FILE *f=fopen(journal,"rb");unsigned seen=0;
 if(!f&&errno!=ENOENT){c->blocked=1;return -4;}
 if(f){char line[512];while(fgets(line,sizeof(line),f)){
  size_t n=strlen(line);c->journal_bytes+=(uint32_t)n;if(n==1&&line[0]=='\n')continue;
  uint32_t expected=0;int pos=0;
  if(n<10||line[n-1]!='\n'||sscanf(line,"%8"SCNx32"|%n",&expected,&pos)!=1||pos!=9){c->blocked=1;break;}
  line[n-1]=0;if(crc(line+pos)!=expected){c->blocked=1;break;}
  char *p=line+pos;if(!strncmp(p,"C|",2)){if(seen++||strcmp(p,context)){c->blocked=1;break;}continue;}
  if(!seen){c->blocked=1;break;}
  char b[33]={0};uint64_t seq=0;int used=0;
  if(*p=='D'){
   uint64_t native=0,us=0;unsigned available=0;
   if(sscanf(p,"D|%32[0-9a-f]|%"SCNu64"|%"SCNu64"|%"SCNu64"|%u%n",b,&seq,&native,&us,&available,&used)!=5||!used||p[used]||available>1){c->blocked=1;break;}
   int i=raw_index(c,b,seq);if(i<0){c->blocked=1;break;}c->native_seq[i]=native;c->native_us[i]=us;c->native_available[i]=available;
  }else if(*p=='N'){
   m16_group r={0};if(sscanf(p,"N|%32[0-9a-f]|%"SCNu64"|%u|%u|%"SCNu64"|%"SCNu64"|%u|%u%n",b,&seq,&r.state,&r.attempts,&r.message_id,&r.next_ms,&r.result,&r.sent_count,&used)!=8||!used||p[used]||r.state>M16_FAILED||r.attempts>65535||r.result>WM_REJECT){c->blocked=1;break;}
   int i=raw_index(c,b,seq);if(i<0||c->group[c->raw_group[i]].head!=(unsigned)i){c->blocked=1;break;}
   unsigned g=c->raw_group[i];r.head=(unsigned)i;r.count=c->group[g].count;c->group[g]=r;
  }else {c->blocked=1;break;}
 }if(ferror(f))c->blocked=1;fclose(f);}
 if(c->blocked)return -5;
 if(!seen){if(c->raw.count){c->blocked=1;return -6;}if(append(c,context))return -7;}
 for(unsigned g=0;g<c->groups;g++){
  m16_group r=c->group[g];const wk_event *e=c->raw.events+r.head;
  if(r.state==M16_INFLIGHT){r.state=M16_UNKNOWN;if(group_save(c,g,&r))return -8;}
  /* New boot cannot reuse a previous uptime retry deadline. */
  if(strcmp(e->boot_id,boot))c->group[g].next_ms=0;
  if(r.state==M16_ACKED&&!c->raw.events[r.head].synced){if(wk_store_ack(&c->raw,c->events,e->boot_id,e->sequence)){c->blocked=1;return -9;}}
 }
 return 0;
}
int m16_arm_help_once(m16_ctx *c,const char *id,int human_authorized){
 if(!c||!id||c->blocked)return -1;
 for(unsigned g=0;g<c->groups;g++){
  const m16_group *r=&c->group[g];const wk_event *e=&c->raw.events[r->head];
  char actual[64];snprintf(actual,sizeof(actual),"%s-%"PRIu64,e->boot_id,e->sequence);
  if(strcmp(id,actual))continue;
  return help_gate_arm(&c->single_help,id,!strcmp(e->boot_id,c->raw.boot_id)
   &&r->state==M16_PENDING,e->keyword==3,!c->raw.storage_fault,human_authorized);
 }
 return -2;
}
int m16_accept(m16_ctx *c,const m16_input *in,int64_t utc,unsigned *index){
 if(!c||!in||!index||c->blocked||in->command<1||in->command>3||!isfinite(in->probability)||in->probability<0||in->probability>1)return -1;
 for(unsigned i=0;i<c->raw.count;i++)if(c->native_available[i]&&!strcmp(c->raw.events[i].boot_id,c->raw.boot_id)&&c->native_seq[i]==in->native_seq){if(c->raw.events[i].keyword!=in->command||c->native_us[i]!=in->uptime_us||c->raw.events[i].kws_score!=in->probability)return -5;*index=i;return 1;}
 wk_detection d={.keyword=in->command,.score=in->probability,.score_kind=1};wk_event e;
 if(m16_v1_exact(&c->raw,c->events,&d,in->uptime_us/1000,utc,&e)){c->blocked=1;return -2;}
 unsigned i=c->raw.count-1;if(group_raw(c,i)<0){c->blocked=1;return -3;}
 char payload[180];snprintf(payload,sizeof(payload),"D|%s|%"PRIu64"|%"PRIu64"|%"PRIu64"|1",e.boot_id,e.sequence,in->native_seq,in->uptime_us);
 if(append(c,payload))return -4;c->native_seq[i]=in->native_seq;c->native_us[i]=in->uptime_us;c->native_available[i]=1;*index=i;return 0;
}
int m16_claim(m16_ctx *c,uint64_t now,int ready,m16_work *w){
 if(!c||!w||c->blocked)return -1;if(!ready||now<c->next_send_ms)return 0;
 for(unsigned g=0;g<c->groups;g++)if(c->group[g].state==M16_INFLIGHT)return 0;
 for(unsigned g=0;g<c->groups;g++){
  m16_group r=c->group[g];const wk_event *e=c->raw.events+r.head;
  if(e->keyword!=3)continue; /* M17 MVP: only HELP may trigger a live notification. */
  if(r.state!=M16_PENDING||now<r.next_ms)continue;
  if(!strcmp(e->boot_id,c->raw.boot_id)&&(now<e->uptime_ms||now-e->uptime_ms<c->cooldown_ms))continue;
  memset(w,0,sizeof(*w));w->group=g;w->telegram.stage=1;w->telegram.index=g;w->telegram.slot=-1;
  snprintf(w->telegram.event_id,sizeof(w->telegram.event_id),"%s-%"PRIu64,e->boot_id,e->sequence);
  if(c->single_help.state!=HELP_ARMED||strcmp(c->single_help.event_id,w->telegram.event_id))continue;
  int n=snprintf(w->telegram.text,sizeof(w->telegram.text),"WearableKWS HELP event_id=%s device=%.*s utc_ms=%"PRId64" uptime_ms=%"PRIu64,w->telegram.event_id,12,e->boot_id,e->utc_ms,e->uptime_ms);
  if(n<0||(size_t)n>=sizeof(w->telegram.text))return -2;
  r.state=M16_INFLIGHT;if(r.attempts<65535)r.attempts++;r.sent_count=r.count;
  if(group_save(c,g,&r))return -3;
  if(help_gate_intent_durable(&c->single_help,w->telegram.event_id,1)
    ||help_gate_begin_send(&c->single_help,w->telegram.event_id,1))return -4;
  c->next_send_ms=now+2000;return 1;
 }return 0;
}
int m16_complete(m16_ctx *c,const m16_work *w,const ta_result *result,uint64_t now){
 if(!c||!w||!result||c->blocked||w->group>=c->groups||c->group[w->group].state!=M16_INFLIGHT)return -1;
 m16_group r=c->group[w->group];unsigned outcome=result->outcome;
 if(outcome>WM_REJECT)return -2;if(outcome==WM_OK&&(!result->message_id||result->message_id>UINT64_C(4503599627370496)))outcome=WM_UNCERTAIN;
 uint64_t delay=UINT64_C(1000)<<(r.attempts>8?8:r.attempts);if(delay>300000)delay=300000;
 if(result->retry_ms>delay)delay=result->retry_ms;if(delay>86400000)delay=86400000;
 r.state=outcome==WM_OK?M16_ACKED:outcome==WM_UNSENT?M16_PENDING:outcome==WM_REJECT?M16_FAILED:M16_UNKNOWN;
 r.result=outcome;r.message_id=outcome==WM_OK?result->message_id:0;r.next_ms=outcome==WM_UNSENT?now+delay:0;
 if(group_save(c,w->group,&r))return -3;
 if(outcome==WM_OK){const wk_event *e=c->raw.events+r.head;if(wk_store_ack(&c->raw,c->events,e->boot_id,e->sequence)){
   /* The HTTP response was positive, but the raw ACK is not durable. Never
    * mark the one-shot gate complete or authorize a retry. */
   (void)help_gate_finish(&c->single_help,1,0,0);c->blocked=1;return -4;
  }}
 (void)help_gate_finish(&c->single_help,outcome!=WM_OK,outcome==WM_OK,result->message_id);
 return 0;
}
