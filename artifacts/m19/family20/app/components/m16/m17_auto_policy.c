#include "m17_auto_policy.h"
#include <string.h>
#define HOUR_MS UINT64_C(3600000)
#define DAY_MS UINT64_C(86400000)
#define MIN_UTC_MS UINT64_C(1704067200000)
#define MAX_UTC_MS UINT64_C(4102444800000)
void m17_auto_init(m17_auto_policy *p){
 if(p){memset(p,0,sizeof(*p));p->magic=M17_AUTO_MAGIC;p->version=M17_AUTO_VERSION;}
}
int m17_auto_valid(const m17_auto_policy *p){
 if(!p||p->magic!=M17_AUTO_MAGIC||p->version!=M17_AUTO_VERSION||
    p->day_count>M17_AUTO_DAY_LIMIT||p->hour_count>M17_AUTO_HOUR_LIMIT||
    p->hour_count>p->day_count)return 0;
 if(!p->day_count)return !p->hour_count&&!p->last_utc_ms&&!p->day_bucket&&!p->hour_bucket;
 return p->last_utc_ms>=MIN_UTC_MS&&p->last_utc_ms<=MAX_UTC_MS&&
        p->day_bucket==p->last_utc_ms/DAY_MS&&
        p->hour_bucket==p->last_utc_ms/HOUR_MS;
}
m17_auto_decision m17_auto_check(const m17_auto_policy *p,unsigned command,
 int wifi,int trusted,uint64_t age,uint64_t utc){
 if(!m17_auto_valid(p)||command<1||command>3)return M17_AUTO_INVALID;
 if(!wifi)return M17_AUTO_OFFLINE;
 if(!trusted||utc<MIN_UTC_MS||utc>MAX_UTC_MS)return M17_AUTO_TIME_UNTRUSTED;
 if(age>M17_AUTO_MAX_AGE_US)return M17_AUTO_STALE;
 if(p->last_utc_ms&&utc<p->last_utc_ms)return M17_AUTO_CLOCK_ROLLBACK;
 if(p->last_utc_ms&&utc-p->last_utc_ms<M17_AUTO_COOLDOWN_MS)return M17_AUTO_COOLDOWN;
 if(p->day_count&&p->day_bucket==utc/DAY_MS){
  if(p->day_count>=M17_AUTO_DAY_LIMIT)return M17_AUTO_DAY_LIMITED;
  if(p->hour_bucket==utc/HOUR_MS&&p->hour_count>=M17_AUTO_HOUR_LIMIT)
   return M17_AUTO_HOUR_LIMITED;
 }
 return M17_AUTO_ALLOW;
}
int m17_auto_next(const m17_auto_policy *p,unsigned command,uint64_t utc,
 m17_auto_policy *next){
 if(!next||m17_auto_check(p,command,1,1,0,utc)!=M17_AUTO_ALLOW)return -1;
 *next=*p;
 uint32_t day=(uint32_t)(utc/DAY_MS),hour=(uint32_t)(utc/HOUR_MS);
 if(!next->day_count||day!=next->day_bucket){next->day_bucket=day;next->day_count=0;next->hour_count=0;}
 if(!next->hour_count||hour!=next->hour_bucket){next->hour_bucket=hour;next->hour_count=0;}
 next->day_count++;next->hour_count++;next->last_utc_ms=utc;
 return m17_auto_valid(next)?0:-1;
}
