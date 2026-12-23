#include "bounded_store.h"
#include <string.h>
#include <stdlib.h>

/* All integer fields are little endian; fixed 112 byte records avoid padding ABI. */
#define HEADER 20u
#define ROW 112u
static void p16(uint8_t *p,uint16_t n){p[0]=n;p[1]=n>>8;}
static void p32(uint8_t *p,uint32_t n){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(n>>(i*8));}
static void p64(uint8_t *p,uint64_t n){for(unsigned i=0;i<8;i++)p[i]=(uint8_t)(n>>(i*8));}
static uint16_t g16(const uint8_t *p){return (uint16_t)(p[0]|(uint16_t)p[1]<<8);}
static uint32_t g32(const uint8_t *p){uint32_t n=0;for(unsigned i=0;i<4;i++)n|=(uint32_t)p[i]<<(i*8);return n;}
static uint64_t g64(const uint8_t *p){uint64_t n=0;for(unsigned i=0;i<8;i++)n|=(uint64_t)p[i]<<(i*8);return n;}
static uint32_t crc(const uint8_t *p,size_t n){uint32_t c=~0u;for(size_t i=0;i<n;i++){c^=p[i];for(int k=0;k<8;k++)c=(c>>1)^((0u-(c&1u))&0xedb88320u);}return ~c;}
static int id_valid(const char *s){size_t n=0;if(!s)return 0;while(n<BD_ID&&s[n])n++;
 if(n<34||n>=BD_ID||s[32]!='-')return 0;
 for(unsigned i=0;i<32;i++)if(!((s[i]>='0'&&s[i]<='9')||(s[i]>='a'&&s[i]<='f')))return 0;
 for(size_t i=33;i<n;i++)if(s[i]<'0'||s[i]>'9')return 0;
 return 1;}
static int find(const bd_store *s,const char *id){for(unsigned i=0;i<s->count;i++)if(!strcmp(s->rows[i].id,id))return (int)i;return -1;}
size_t bd_encoded_size(const bd_store *s){return s?HEADER+(size_t)s->count*ROW:0;}
int bd_insert(bd_store *s,const bd_record *r){if(!s||!r||!id_valid(r->id)||r->keyword<1||r->keyword>3||r->state>BD_ACKED||r->exported>1)return BD_INVALID;
 if(find(s,r->id)>=0)return BD_DUP;
 if(s->count>=BD_MAX||HEADER+((size_t)s->count+1)*ROW>BD_CAP)return BD_FULL;
 s->rows[s->count++]=*r;return BD_OK;}
int bd_mark(bd_store *s,const char *id,unsigned state,int exported){if(!s||!id||state>BD_ACKED||exported<0||exported>1)return BD_INVALID;
 int i=find(s,id);if(i<0)return BD_NOT_FOUND;
 bd_record *r=s->rows+i;
 /* A generic state update may never requeue an uncertain send or ACK it. */
 if(state!=r->state && !((r->state==BD_PENDING&&state==BD_INFLIGHT)||
    (r->state==BD_INFLIGHT&&state==BD_UNKNOWN)))return BD_INVALID;
 if(r->exported&&!exported)return BD_INVALID;
 r->state=(uint8_t)state;r->exported=(uint8_t)exported;return BD_OK;}
int bd_ack_verified(bd_store *s,const char *id,uint64_t message_id){
 if(!s||!id||!message_id)return BD_INVALID;
 int i=find(s,id);if(i<0)return BD_NOT_FOUND;
 bd_record *r=s->rows+i;
 if(r->state!=BD_INFLIGHT&&r->state!=BD_UNKNOWN)return BD_INVALID;
 r->state=BD_ACKED;r->message_id=message_id;return BD_OK;}
int bd_compact(bd_store *s){if(!s)return BD_INVALID;unsigned out=0,removed=0;
 for(unsigned i=0;i<s->count;i++){
  bd_record *r=s->rows+i;
  if(r->state==BD_ACKED&&r->exported){removed++;continue;}
  if(out!=i)s->rows[out]=*r;
  out++;
 }
 s->count=(uint16_t)out;return (int)removed;}
static int decode(bd_store *s,const uint8_t *p,size_t n){
 if(n<HEADER||memcmp(p,"WKB2",4)||g16(p+4)!=1||g16(p+6)>BD_MAX||
    n!=HEADER+(size_t)g16(p+6)*ROW||g32(p+16)!=crc(p+HEADER,n-HEADER))return BD_CORRUPT;
 memset(s,0,sizeof(*s));s->count=g16(p+6);s->generation=g64(p+8);
 for(unsigned i=0;i<s->count;i++){
  const uint8_t *a=p+HEADER+i*ROW;bd_record *r=s->rows+i;
  memcpy(r->id,a,BD_ID);r->sequence=g64(a+64);r->uptime_ms=g64(a+72);
  r->utc_ms=(int64_t)g64(a+80);r->native_seq=g64(a+88);r->message_id=g64(a+96);
  r->score_bits=g32(a+104);r->attempts=g16(a+108);
  r->keyword=a[110];r->state=a[111]&3;r->exported=(a[111]>>2)&1;
  r->source=(a[111]>>3)&3;
  if(!memchr(r->id,0,BD_ID)||!id_valid(r->id)||r->keyword<1||r->keyword>3||
     r->state>BD_ACKED||r->exported>1||a[111]&0xe0)return BD_CORRUPT;
  for(unsigned j=0;j<i;j++)if(!strcmp(s->rows[j].id,r->id))return BD_CORRUPT;
 }
 return BD_OK;}
int bd_recover(bd_store *s,void *ctx,bd_read read){if(!s||!read)return BD_INVALID;
 uint8_t *bytes=malloc(BD_CAP);bd_store *best=malloc(sizeof(*best));
 if(!bytes||!best){free(bytes);free(best);return BD_IO;}
 int found=0,nonempty=0;unsigned slot=0,answer=BD_OK;
 for(unsigned i=0;i<2;i++){
  size_t n=BD_CAP;int rc=read(ctx,i,bytes,&n);if(rc==BD_NOT_FOUND)continue;
  if(rc!=BD_OK){answer=BD_IO;goto done;}
  nonempty=1;if(n>BD_CAP||decode(s,bytes,n))continue;
  if(!found||s->generation>best->generation){*best=*s;slot=i;found=1;}
 }
 if(!found){memset(s,0,sizeof(*s));answer=nonempty?BD_CORRUPT:BD_NOT_FOUND;goto done;}
 *s=*best;s->active=slot;
 done:free(bytes);free(best);return answer;}
int bd_commit(bd_store *s,void *ctx,bd_write write){if(!s||!write||s->count>BD_MAX||s->generation==UINT64_MAX)return BD_INVALID;
 size_t n=bd_encoded_size(s);if(n>BD_CAP)return BD_FULL;
 uint8_t *bytes=calloc(1,n);if(!bytes)return BD_IO;
 memcpy(bytes,"WKB2",4);p16(bytes+4,1);p16(bytes+6,s->count);p64(bytes+8,s->generation+1);
 for(unsigned i=0;i<s->count;i++){
  const bd_record *r=s->rows+i;uint8_t *a=bytes+HEADER+i*ROW;
  if(!id_valid(r->id)||r->state>BD_ACKED||r->exported>1){free(bytes);return BD_INVALID;}
  memcpy(a,r->id,strlen(r->id)+1);p64(a+64,r->sequence);p64(a+72,r->uptime_ms);
  p64(a+80,(uint64_t)r->utc_ms);p64(a+88,r->native_seq);p64(a+96,r->message_id);
  p32(a+104,r->score_bits);p16(a+108,r->attempts);a[110]=r->keyword;
  a[111]=(uint8_t)(r->state|(r->exported<<2)|(r->source<<3));
 }
 p32(bytes+16,crc(bytes+HEADER,n-HEADER));unsigned target=s->generation?1-s->active:0;
 int rc=write(ctx,target,bytes,n);free(bytes);if(rc!=BD_OK)return BD_IO;
 s->generation++;s->active=target;return BD_OK;}
