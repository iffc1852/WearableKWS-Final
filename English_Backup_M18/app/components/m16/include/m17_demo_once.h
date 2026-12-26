#pragma once
#include <stdint.h>
#include <stddef.h>

/* USB-local, one-boot diagnostic permission. Durable attempt latch is owned by
 * the platform and must be committed before demo_once_begin() succeeds. */
typedef struct { char challenge[33]; uint64_t expires_ms; unsigned armed,attempted; } demo_once;
void demo_once_init(demo_once *,const char challenge[33],uint64_t expires_ms);
int demo_once_arm(demo_once *,const char *challenge,uint64_t now_ms,
                  int local_operator_approved,int credentials_ready);
int demo_once_begin(demo_once *,uint64_t now_ms,int durable_attempt_committed);
int demo_once_can_retry(const demo_once *);
