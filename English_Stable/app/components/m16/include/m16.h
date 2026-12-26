#pragma once
#include "wkws.h"
#include "wk_m10a.h"
#include "single_help_gate.h"
#include <stdint.h>
#define M16_MODEL "ee88ff4b7ab3bf2cdbbf2ebb2aa4b707b33d5c7058d6b8ad15de79a20ea5b583"
enum {M16_PENDING,M16_INFLIGHT,M16_ACKED,M16_UNKNOWN,M16_FAILED};
typedef struct {uint32_t command;float probability;uint64_t native_seq,uptime_us,processed_samples,queued_us;} m16_input;
typedef struct {unsigned head,count,state,attempts,sent_count;uint64_t message_id,next_ms;unsigned result;} m16_group;
typedef struct {
 wk_store raw;char events[256],journal[256];unsigned cooldown_ms,groups,blocked;
 m16_group group[WK_EVENTS];unsigned raw_group[WK_EVENTS];
 uint64_t native_seq[WK_EVENTS],native_us[WK_EVENTS];unsigned native_available[WK_EVENTS];
 uint64_t next_send_ms;uint32_t journal_bytes;
 help_gate single_help;
} m16_ctx;
typedef struct {unsigned group;wm_work telegram;} m16_work;
int m16_open(m16_ctx *,const char *boot,const char *events,const char *journal,unsigned cooldown_ms);
int m16_accept(m16_ctx *,const m16_input *,int64_t utc_ms,unsigned *index);
int m16_claim(m16_ctx *,uint64_t now_ms,int ready,m16_work *);
int m16_complete(m16_ctx *,const m16_work *,const ta_result *,uint64_t now_ms);
int m16_arm_help_once(m16_ctx *,const char *event_id,int human_authorized);
int m16_json(const m16_ctx *,const char *device,char *,size_t);
int m16_csv(const m16_ctx *,const char *device,char *,size_t);
int m16_v1_exact(wk_store *,const char *,const wk_detection *,uint64_t,int64_t,wk_event *);
/* Sole persistent owner is the store task; only bounded xQueueSend(0) in audio. */
int m16_start(void);
int m16_submit(unsigned command,float probability,uint64_t seq,uint64_t uptime_us,uint64_t samples);
void m16_report(void);
int m16_audio_ready(void);
typedef struct {const char *ssid,*password,*token,*chat;unsigned cooldown_ms;int storage,telegram;int64_t utc_ms;} m16_settings;
int m16_configure(const m16_settings *);
int m16_settings_valid(const m16_settings *);
int m16_provision_start(void);
int m17_softap_start(void);
void m16_wifi_adopt(void);
/* NVS adapter never erases a partition or recovers by formatting. */
int m16_nvs_open(char boot_id[33],char device_id[13]);
int m16_configured(void);
int64_t m16_time_at(uint64_t uptime_ms);
