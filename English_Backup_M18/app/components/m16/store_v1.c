#include "wkws.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#include <stdarg.h>
#include <math.h>
#ifdef _WIN32
#include <io.h>
#include <windows.h>
static FILE *wk_fopen_utf8(const char *path,const char *mode){
 wchar_t wp[1024],wm[8];
 if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,wp,1024)){return NULL;}
 if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,mode,-1,wm,8)){return NULL;}
 return _wfopen(wp,wm);
}
#define fopen wk_fopen_utf8
#define WK_SYNC(f) _commit(_fileno(f))
#else
#include <unistd.h>
#define WK_SYNC(f) fsync(fileno(f))
#endif
static uint32_t crc32(const char *p){uint32_t c=~0u;while(*p){c^=(unsigned char)*p++;for(int k=0;k<8;k++)c=(c>>1)^((0u-(c&1))&0xedb88320u);}return ~c;}
static int valid_kws_score(float score,unsigned kind){return isfinite(score)&&score>=0&&(kind==0||(kind==1&&score<=1));}
static int valid_boot(const char *s){if(!s||strlen(s)!=32){return 0;}for(int i=0;i<32;i++){if(!((s[i]>='0'&&s[i]<='9')||(s[i]>='a'&&s[i]<='f'))){return 0;}}return 1;}
int wk_store_append_raw(const char *path,const char *payload){
 if(!path||!payload||strlen(payload)>400||strchr(payload,'\n')){return -1;}
 FILE *f=fopen(path,"ab");if(!f){return -2;}
 int ok=fprintf(f,"\n%08"PRIx32"|%s\n",crc32(payload),payload)>0;
 if(fflush(f)!=0){ok=0;} if(ok&&WK_SYNC(f)!=0){ok=0;} if(fclose(f)!=0){ok=0;}
 return ok?0:-3;
}
static int find(const wk_store *s,const char *boot,uint64_t seq){for(unsigned i=0;i<s->count;i++){if(s->events[i].sequence==seq&&!strcmp(s->events[i].boot_id,boot)){return (int)i;}}return -1;}
static int parse(wk_store *s,const char *p){
 char type=0,boot[33]={0};uint64_t seq=0;if(sscanf(p,"%c|%32[0-9a-f]|%"SCNu64,&type,boot,&seq)!=3||!valid_boot(boot)){return -1;}
 int idx=find(s,boot,seq);
 if(type=='E'){
  if(idx>=0){return 0;}if(s->count>=WK_EVENTS){return -2;}
  wk_event e={0};unsigned source=0,kind=0;
  int n=sscanf(p,"E|%32[0-9a-f]|%"SCNu64"|%"SCNu64"|%"SCNd64"|%"SCNu32"|%f|%u|%f|%u",e.boot_id,&e.sequence,&e.uptime_ms,&e.utc_ms,&e.keyword,&e.kws_score,&source,&e.wearer_score,&kind);
  if(n!=9||!valid_kws_score(e.kws_score,kind)||!wk_keyword_known(e.keyword)||source>2||!isfinite(e.kws_score)||!isfinite(e.wearer_score)){return -1;}
  e.score_kind=kind;e.version=1;e.source=(wk_source)source;s->events[s->count++]=e;
  if(!strcmp(e.boot_id,s->boot_id)&&e.sequence>s->sequence)s->sequence=e.sequence;
 }else if(type=='A'){
  if(idx<0){return -1;}s->events[idx].synced=1;
 }else if(type=='R'){
  unsigned attempts=0;uint64_t next=0;
  if(idx<0||sscanf(p,"R|%32[0-9a-f]|%"SCNu64"|%u|%"SCNu64,boot,&seq,&attempts,&next)!=4||attempts>65535){return -1;}
  s->events[idx].attempts=(uint16_t)attempts;
  /* New boot has a different uptime epoch: retry immediately, never reuse old uptime. */
  s->events[idx].next_retry_ms=!strcmp(boot,s->boot_id)?next:0;
 }else return -1;
 return 0;
}
int wk_store_open(wk_store *s,const char *boot,const char *path){
 if(!s||!valid_boot(boot)||!path){return -1;}memset(s,0,sizeof(*s));strcpy(s->boot_id,boot);
 FILE *f=fopen(path,"rb");if(!f){f=fopen(path,"ab");if(!f){return -2;}return fclose(f);}
 char line[512];while(fgets(line,sizeof(line),f)){
  size_t len=strlen(line);if(len==1&&line[0]=='\n')continue;
  if(!len||line[len-1]!='\n'){s->storage_fault=true;while(!feof(f)&&fgetc(f)!='\n'){}continue;}
  line[len-1]=0;uint32_t expected=0;int pos=0;
  if(sscanf(line,"%8"SCNx32"|%n",&expected,&pos)!=1||pos!=9||crc32(line+pos)!=expected||parse(s,line+pos)!=0)s->storage_fault=true;
 }
 int err=ferror(f);fclose(f);return err?-3:0;
}
static int store_event(wk_store *s,const char *path,const wk_detection *d,wk_source source,float wearer,uint64_t uptime,int64_t utc,wk_event *out,uint64_t dedup_ms){
 if(!s||!d||!path||!wk_keyword_known(d->keyword)||source>2||!valid_kws_score(d->score,d->score_kind)||!isfinite(wearer)){return -1;}
 if(s->write_blocked){return -5;}
 if(s->count>=WK_EVENTS){return -2;}
 for(unsigned i=0;i<s->count;i++){
  wk_event *e=&s->events[i];if(!strcmp(e->boot_id,s->boot_id)&&e->keyword==d->keyword&&uptime>=e->uptime_ms&&uptime-e->uptime_ms<dedup_ms){return 1;}
 }
 wk_event e={0};e.version=1;strcpy(e.boot_id,s->boot_id);e.sequence=s->sequence+1;e.uptime_ms=uptime;e.utc_ms=utc;
 e.score_kind=d->score_kind;e.keyword=d->keyword;e.kws_score=d->score;e.source=source;e.wearer_score=wearer;
 char payload[400];int n=snprintf(payload,sizeof(payload),"E|%s|%"PRIu64"|%"PRIu64"|%"PRId64"|%"PRIu32"|%.9g|%u|%.9g|%u",e.boot_id,e.sequence,e.uptime_ms,e.utc_ms,e.keyword,e.kws_score,(unsigned)e.source,e.wearer_score,(unsigned)e.score_kind);
 if(n<0||(size_t)n>=sizeof(payload)){return -3;}
 if(wk_store_append_raw(path,payload)!=0){s->storage_fault=true;s->write_blocked=true;return -4;}
 s->events[s->count++]=e;s->sequence=e.sequence;if(out)*out=e;return 0;
}
int wk_store_event(wk_store *s,const char *path,const wk_detection *d,wk_source source,float wearer,uint64_t uptime,int64_t utc,wk_event *out){return store_event(s,path,d,source,wearer,uptime,utc,out,1000);}
int wk_store_stream_event(wk_store *s,const char *path,const wk_stream_event *event,wk_source source,float wearer,int64_t utc,wk_event *out){
 if(!event||!wk_keyword_enabled(event->keyword)||event->word_times_known||event->support_start_ms>=event->support_end_ms||event->trigger_ms!=event->support_end_ms){return -1;}
 wk_detection d={.keyword=event->keyword,.score=event->peak,.start_ms=event->support_start_ms,.end_ms=event->support_end_ms,.score_kind=1};
 /* The upstream stream FSM owns repetition separation. Only exact replay is deduped here. */
 return store_event(s,path,&d,source,wearer,event->trigger_ms,utc,out,1);
}
int wk_store_ack(wk_store *s,const char *path,const char *boot,uint64_t seq){
 if(!s||!valid_boot(boot)){return -1;}int i=find(s,boot,seq);if(i<0){return -2;}if(s->events[i].synced){return 0;}
 char p[100];snprintf(p,sizeof(p),"A|%s|%"PRIu64,boot,seq);if(wk_store_append_raw(path,p)!=0){return -3;}s->events[i].synced=1;return 0;
}
int wk_store_retry(wk_store *s,const char *path,const char *boot,uint64_t seq,uint64_t now){
 if(!s||!valid_boot(boot)){return -1;}int i=find(s,boot,seq);if(i<0){return -2;}
 wk_event *e=&s->events[i];unsigned attempts=e->attempts<65535?e->attempts+1:65535;
 unsigned shift=attempts>8?8:attempts;uint64_t wait=(uint64_t)1000<<shift;if(wait>300000)wait=300000;
 char p[120];snprintf(p,sizeof(p),"R|%s|%"PRIu64"|%u|%"PRIu64,boot,seq,attempts,now+wait);
 if(wk_store_append_raw(path,p)!=0){return -3;}e->attempts=(uint16_t)attempts;e->next_retry_ms=now+wait;return 0;
}
static int emit(char *out,size_t cap,size_t *pos,const char *fmt,...){
 if(*pos>=cap){return -1;}va_list a;va_start(a,fmt);int n=vsnprintf(out+*pos,cap-*pos,fmt,a);va_end(a);
 if(n<0||(size_t)n>=cap-*pos){return -1;}*pos+=(size_t)n;return 0;
}
int wk_store_json(const wk_store *s,char *out,size_t cap){
 if(!s||!out||cap<3){return -1;}size_t n=0;if(emit(out,cap,&n,"[")){return -1;}
 for(unsigned i=0;i<s->count;i++){
  const wk_event *e=&s->events[i];char utc[30],wearer[30];if(e->utc_ms<0)strcpy(utc,"null");else snprintf(utc,sizeof(utc),"%"PRId64,e->utc_ms);
  if(e->wearer_score<0)strcpy(wearer,"null");else snprintf(wearer,sizeof(wearer),"%.8g",e->wearer_score);
  if(emit(out,cap,&n,"%s{\"schema_version\":1,\"event_id\":\"%s-%"PRIu64"\",\"boot_id\":\"%s\",\"uptime_ms\":%"PRIu64",\"utc_ms\":%s,\"event_type\":\"keyword_detected\",\"keyword\":\"%s\",\"kws_score\":%.8g,\"score_type\":\"%s\",\"source\":\"%s\",\"wearer_score\":%s,\"sync_status\":\"%s\",\"attempts\":%u,\"next_retry_uptime_ms\":%"PRIu64"}",i?",":"",e->boot_id,e->sequence,e->boot_id,e->uptime_ms,utc,wk_keyword(e->keyword),e->kws_score,e->score_kind?"probability":"distance",wk_source_name(e->source),wearer,e->synced?"sent":"pending",e->attempts,e->next_retry_ms)){return -1;}
 }
 if(emit(out,cap,&n,"]")){return -1;}return (int)n;
}
int wk_store_csv(const wk_store *s,char *out,size_t cap){
 if(!s||!out){return -1;}size_t n=0;if(emit(out,cap,&n,"event_id,boot_id,uptime_ms,utc_ms,event_type,keyword,kws_score,score_type,source,wearer_score,sync_status,attempts\r\n")){return -1;}
 for(unsigned i=0;i<s->count;i++){
  const wk_event *e=&s->events[i];char utc[30]={0},wearer[30]={0};if(e->utc_ms>=0)snprintf(utc,sizeof(utc),"%"PRId64,e->utc_ms);if(e->wearer_score>=0)snprintf(wearer,sizeof(wearer),"%.8g",e->wearer_score);
  if(emit(out,cap,&n,"%s-%"PRIu64",%s,%"PRIu64",%s,keyword_detected,%s,%.8g,%s,%s,%s,%s,%u\r\n",e->boot_id,e->sequence,e->boot_id,e->uptime_ms,utc,wk_keyword(e->keyword),e->kws_score,e->score_kind?"probability":"distance",wk_source_name(e->source),wearer,e->synced?"sent":"pending",e->attempts,e->next_retry_ms)){return -1;}
 }return (int)n;
}

/* M16: no dedup at raw-accepted audit layer; v1 wire format is unchanged. */
int m16_v1_exact(wk_store *s,const char *path,const wk_detection *d,uint64_t mono,int64_t utc,wk_event *out){return store_event(s,path,d,WK_SOURCE_UNKNOWN,-1,mono,utc,out,0);}
