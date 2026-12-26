#pragma once
#include <stdint.h>

/* One persisted blob, committed before HTTPS. UTC day is the bounded demo
 * window; UTC hour is the burst window. Counts never reset on reboot. */
#define M17_AUTO_MAGIC UINT32_C(0x4d313741)
#define M17_AUTO_VERSION UINT32_C(1)
#ifndef M17_AUTO_DAY_LIMIT
#define M17_AUTO_DAY_LIMIT 12u
#endif
#ifndef M17_AUTO_HOUR_LIMIT
#define M17_AUTO_HOUR_LIMIT 4u
#endif
#ifndef M17_AUTO_COOLDOWN_MS
#define M17_AUTO_COOLDOWN_MS UINT64_C(30000)
#endif
#define M17_AUTO_MAX_AGE_US UINT64_C(2000000)
typedef struct {
 uint32_t magic,version,day_bucket,hour_bucket;
 uint32_t day_count,hour_count;
 uint64_t last_utc_ms;
} m17_auto_policy;
typedef enum {
 M17_AUTO_ALLOW=0,M17_AUTO_INVALID,M17_AUTO_OFFLINE,M17_AUTO_TIME_UNTRUSTED,
 M17_AUTO_STALE,M17_AUTO_CLOCK_ROLLBACK,M17_AUTO_COOLDOWN,
 M17_AUTO_HOUR_LIMITED,M17_AUTO_DAY_LIMITED
} m17_auto_decision;
void m17_auto_init(m17_auto_policy *);
int m17_auto_valid(const m17_auto_policy *);
m17_auto_decision m17_auto_check(const m17_auto_policy *,unsigned command,
 int wifi_online,int time_trusted,uint64_t age_us,uint64_t utc_ms);
int m17_auto_next(const m17_auto_policy *,unsigned command,uint64_t utc_ms,
 m17_auto_policy *next);
