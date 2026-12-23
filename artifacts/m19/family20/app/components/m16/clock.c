#include "wkws.h"
#include <string.h>
void wk_clock_init(wk_clock *c,uint64_t age){memset(c,0,sizeof(*c));c->max_age_ms=age;}
int wk_clock_now(const wk_clock *c,uint64_t mono,int64_t *utc){
 if(utc){*utc=-1;}if(!c||!utc||!c->synchronized||mono<c->mono_ms||mono-c->mono_ms>c->max_age_ms){return 0;}
 *utc=c->utc_ms+(int64_t)(mono-c->mono_ms);return 1;
}
int wk_clock_sync(wk_clock *c,uint64_t mono,int64_t utc){
 if(!c||!c->max_age_ms||utc<1704067200000LL||utc>4102444800000LL){return -1;}
 int64_t prior=-1;if(c->synchronized&&mono<c->mono_ms){return -2;}
 if(wk_clock_now(c,mono,&prior)&&utc<prior-5000){return -3;}
 c->mono_ms=mono;c->utc_ms=utc;c->synchronized=true;return 0;
}
void wk_secure_zero(void *data,size_t count){volatile unsigned char *p=data;while(count--){*p++=0;}}
int wk_token_valid(const char *s){
 if(!s){return 0;}size_t n=strlen(s);if(n<20||n>127){return 0;}
 unsigned colons=0;for(size_t i=0;i<n;i++){char c=s[i];if(c==':'){if(i<8||i>12||i==n-1||colons){return 0;}colons++;continue;}
  if(!colons){if(c<'0'||c>'9'){return 0;}}
  else if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-')){return 0;}
 }return colons==1;
}
int wk_dashboard_authorized(const char *key,const char *header){
 if(!key||!header){return 0;}size_t n=strlen(key),h=strlen(header);if(n<16||n>96||h!=n+7){return 0;}
 unsigned diff=0;const char *prefix="Bearer ";for(size_t i=0;i<7;i++){diff|=(unsigned char)header[i]^(unsigned char)prefix[i];}
 for(size_t i=0;i<n;i++){unsigned char c=(unsigned char)key[i];if(c<33||c>126){return 0;}diff|=c^(unsigned char)header[i+7];}return diff==0;
}
