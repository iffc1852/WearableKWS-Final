#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define M17_MAGIC 0x4d313743u
#define M17_DEADLINE_MS 600000u
typedef struct {
 uint32_t magic,checksum;
 char ssid[33],password[64],token[128],chat[24];
 int64_t utc_ms;
} m17_config;
uint32_t m17_checksum(const m17_config *c);
int m17_valid(const m17_config *c,int (*token_valid)(const char *),int (*chat_valid)(const char *));
int m17_should_commit(int secret_ready,int got_ip,uint64_t elapsed_ms);
typedef enum {
 M17_SEED_NOT_TARGET=0,
 M17_SEED_EXISTING_VALID=1,
 M17_SEED_COMMITTED_VERIFIED=2,
 M17_SEED_BLOCKED_NO_RETRY=-1,
 M17_SEED_CONFIG_INVALID=-2,
 M17_SEED_NVS_UNAVAILABLE=-3,
 M17_SEED_EVENT_STORE_UNAVAILABLE=-4
} m17_seed_result;
m17_seed_result m17_test_seed_once(void);
bool m17_seed_allows_config(m17_seed_result result);
const char *m17_seed_result_name(m17_seed_result result);
