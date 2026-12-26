#include "wk_m10a.h"
#include "wk_ab.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <limits.h>
#include <errno.h>
#include <inttypes.h>
int ta_chat_valid(const char *s){
 if(!s||!*s||strlen(s)>17)return 0;const char *p=s;if(*p=='-')p++;if(!*p)return 0;
 while(*p){if(*p<'0'||*p>'9')return 0;p++;}errno=0;long long n=strtoll(s,NULL,10);return !errno&&n&&n>=-4503599627370496LL&&n<=4503599627370496LL;
}
int ta_token_valid(const char *s){
 if(!s||strlen(s)<8||strlen(s)>127)return 0;const char *p=s;unsigned n=0;
 while(*p>='0'&&*p<='9'){p++;n++;}if(!n||*p++!=':'||!*p)return 0;
 while(*p){char c=*p++;if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return 0;}return 1;
}
static int unique(const cJSON *o){for(const cJSON *a=o?o->child:NULL;a;a=a->next){if(!a->string)return 0;for(const cJSON *b=a->next;b;b=b->next)if(b->string&&!strcmp(a->string,b->string))return 0;}return 1;}
static int integer(const cJSON *j){return cJSON_IsNumber(j)&&isfinite(j->valuedouble)&&j->valuedouble==floor(j->valuedouble)&&fabs(j->valuedouble)<=4503599627370496.;}
int ta_parse(int status,const char *body,size_t len,const char *chat,ta_result *r){
 if(!r)return -1;*r=(ta_result){.outcome=WM_UNCERTAIN,.http_status=status};
 if(!body||!ta_chat_valid(chat)||len>TA_RESPONSE_MAX||memchr(body,0,len))return 0;
 int depth=0,in_string=0,escape=0;
 for(size_t i=0;i<len;i++){unsigned char ch=(unsigned char)body[i];if(in_string){if(escape)escape=0;else if(ch=='\\')escape=1;else if(ch=='"')in_string=0;}else if(ch=='"')in_string=1;else if(ch=='{'||ch=='['){if(++depth>16)return 0;}else if(ch=='}'||ch==']'){if(--depth<0)return 0;}}
 if(depth||in_string)return 0;
 const char *end=NULL;cJSON *root=cJSON_ParseWithLengthOpts(body,len,&end,0);if(!root)return 0;
 while(end<body+len&&(*end==' '||*end=='\r'||*end=='\n'||*end=='\t'))end++;
 if(end!=body+len||!cJSON_IsObject(root)||!unique(root)){cJSON_Delete(root);return 0;}
 cJSON *ok=cJSON_GetObjectItemCaseSensitive(root,"ok");cJSON *res=cJSON_GetObjectItemCaseSensitive(root,"result");
 if(status==200&&cJSON_IsTrue(ok)&&cJSON_IsObject(res)&&unique(res)){
  cJSON *mid=cJSON_GetObjectItemCaseSensitive(res,"message_id"),*ch=cJSON_GetObjectItemCaseSensitive(res,"chat");cJSON *id=cJSON_GetObjectItemCaseSensitive(ch,"id");
  if(integer(mid)&&mid->valuedouble>0&&cJSON_IsObject(ch)&&unique(ch)&&integer(id)&&id->valuedouble==(double)strtoll(chat,NULL,10)){r->outcome=WM_OK;r->message_id=(uint64_t)mid->valuedouble;}
 }else if(cJSON_IsFalse(ok)){
  cJSON *code=cJSON_GetObjectItemCaseSensitive(root,"error_code");
  if(integer(code)&&code->valuedouble==status){
   if(status==429){cJSON *params=cJSON_GetObjectItemCaseSensitive(root,"parameters");cJSON *after=cJSON_GetObjectItemCaseSensitive(params,"retry_after");
    if(cJSON_IsObject(params)&&unique(params)&&integer(after)&&after->valuedouble>0&&after->valuedouble<=86400){r->outcome=WM_UNSENT;r->retry_ms=(unsigned)after->valuedouble*1000;}}
   else if(status==400||status==401||status==403||status==404)r->outcome=WM_REJECT;
  }
 }
 cJSON_Delete(root);return 0;
}
size_t ta_wav_read(const ta_wav *w,size_t off,void *out,size_t cap){
 if(!w||!w->pcm||w->samples!=WAB_SAMPLES||!out||off>=192044)return 0;
 if(cap>192044-off)cap=192044-off;uint8_t head[44],*p=out;if(wab_header(head,44,WAB_SAMPLES)!=44)return 0;
 for(size_t i=0;i<cap;i++){size_t at=off+i;if(at<44)p[i]=head[at];else {uint16_t v=(uint16_t)w->pcm[(at-44)/2];p[i]=(uint8_t)(v>>(((at-44)%2)*8));}}return cap;
}
static int expired(const ta_io *io,uint64_t start){uint64_t now=io->now_ms(io->context);return now<start||now-start>=8000;}
static int all(const ta_io *io,const void *data,size_t n,uint64_t start){const uint8_t *p=data;while(n){if(expired(io,start))return -1;int k=io->write(io->context,p,n);if(k<=0||(size_t)k>n)return -1;p+=k;n-=(size_t)k;}return 0;}
int ta_send(const wm_work *w,const char *chat,const ta_wav *wav,const uint8_t nonce[16],const ta_io *io,ta_result *r){
 if(!r)return -1;*r=(ta_result){.outcome=WM_UNSENT};
 if(!w||!ta_chat_valid(chat)||!nonce||!io||!io->open||!io->write||!io->headers||!io->read||!io->complete||!io->close||!io->now_ms||w->stage<1||w->stage>2)return -1;
 char *json=NULL;char prefix[2048],tail[128],content[128],boundary[48];size_t pre=0,post=0,length=0;uint64_t start=io->now_ms(io->context);
 if(w->stage==1){cJSON *o=cJSON_CreateObject();if(!o)return -2;cJSON_AddStringToObject(o,"chat_id",chat);cJSON_AddStringToObject(o,"text",w->text);json=cJSON_PrintUnformatted(o);cJSON_Delete(o);if(!json)return -2;length=strlen(json);snprintf(content,sizeof(content),"application/json");}
 else {
  if(!wav||wav->samples!=WAB_SAMPLES||!wav->pcm||!w->reply_message_id)return -3;
  memcpy(boundary,"wkws-",5);for(unsigned i=0;i<16;i++)snprintf(boundary+5+i*2,3,"%02x",nonce[i]);
  int n=snprintf(prefix,sizeof(prefix),"--%s\r\nContent-Disposition: form-data; name=\"chat_id\"\r\n\r\n%s\r\n--%s\r\nContent-Disposition: form-data; name=\"caption\"\r\n\r\n%s\r\n--%s\r\nContent-Disposition: form-data; name=\"reply_parameters\"\r\n\r\n{\"message_id\":%"PRIu64"}\r\n--%s\r\nContent-Disposition: form-data; name=\"document\"; filename=\"event.wav\"\r\nContent-Type: audio/wav\r\n\r\n",boundary,chat,boundary,w->text,boundary,w->reply_message_id,boundary);
  if(n<0||(size_t)n>=sizeof(prefix))return -3;pre=(size_t)n;n=snprintf(tail,sizeof(tail),"\r\n--%s--\r\n",boundary);if(n<0||(size_t)n>=sizeof(tail))return -3;post=(size_t)n;length=pre+192044+post;snprintf(content,sizeof(content),"multipart/form-data; boundary=%s",boundary);
 }
 if(io->open(io->context,w->stage,content,length)<0){io->close(io->context);cJSON_free(json);return 0;}
 r->outcome=WM_UNCERTAIN;int failed=0;
 if(w->stage==1)failed=all(io,json,length,start);
 else {
  failed=all(io,prefix,pre,start);uint8_t chunk[512];
  for(size_t off=0;!failed&&off<192044;){size_t n=ta_wav_read(wav,off,chunk,sizeof(chunk));if(!n){failed=1;break;}failed=all(io,chunk,n,start);off+=n;}
  if(!failed)failed=all(io,tail,post,start);
 }
 cJSON_free(json);
 if(!failed&&!expired(io,start)){
  int status=io->headers(io->context);char *body=malloc(TA_RESPONSE_MAX+1);size_t used=0;int k=0;
  if(body&&status>0){while(used<TA_RESPONSE_MAX&&!expired(io,start)){k=io->read(io->context,body+used,TA_RESPONSE_MAX-used);if(k<=0)break;if((size_t)k>TA_RESPONSE_MAX-used){k=-1;break;}used+=(size_t)k;}
   if(k>=0&&used<TA_RESPONSE_MAX&&!expired(io,start)&&io->complete(io->context)){body[used]=0;ta_parse(status,body,used,chat,r);}}
  free(body);
 }
 io->close(io->context);return 0;
}
int ta_partition_allowed(uint32_t flash,uint32_t appoff,uint32_t appsize,uint32_t off,uint32_t size,unsigned subtype,int authorized){
 #ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif
#if CONFIG_WKWS_M10A_EXPANDED_LAYOUT
 return authorized&&flash==0x800000&&appoff==0x10000&&appsize==0x140000&&off==0x150000&&size==0x100000&&subtype==0x81;
#else
 return authorized&&flash==0x800000&&appoff==0x10000&&appsize==0x100000&&off==0x110000&&size==0x100000&&subtype==0x81;
#endif
}
