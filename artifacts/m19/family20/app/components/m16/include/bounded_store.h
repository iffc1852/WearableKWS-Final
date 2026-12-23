#pragma once
#include <stddef.h>
#include <stdint.h>

/* Isolated v2 candidate: two CRC-protected 16 KiB generations.
 * Production migration is deliberately separate from this library. */
#define BD_CAP 16384u
#define BD_MAX 144u
#define BD_ID 64u
enum { BD_OK=0, BD_FULL=-1, BD_DUP=-2, BD_INVALID=-3, BD_IO=-4,
       BD_CORRUPT=-5, BD_NOT_FOUND=-6 };
enum { BD_PENDING=0, BD_INFLIGHT=1, BD_UNKNOWN=2, BD_ACKED=3 };
typedef struct { char id[BD_ID]; uint64_t sequence,uptime_ms,native_seq,message_id;
                 int64_t utc_ms; uint32_t score_bits; uint16_t attempts;
                 uint8_t keyword,state,exported,source; } bd_record;
typedef struct { uint64_t generation; uint16_t count; bd_record rows[BD_MAX];
                 unsigned active; } bd_store;
typedef int (*bd_read)(void *,unsigned,void *,size_t *);
typedef int (*bd_write)(void *,unsigned,const void *,size_t);
int bd_recover(bd_store *,void *,bd_read);
int bd_insert(bd_store *,const bd_record *);
int bd_mark(bd_store *,const char *,unsigned state,int exported);
int bd_ack_verified(bd_store *,const char *,uint64_t telegram_message_id);
int bd_compact(bd_store *);
int bd_commit(bd_store *,void *,bd_write);
size_t bd_encoded_size(const bd_store *);
