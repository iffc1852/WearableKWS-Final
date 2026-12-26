#ifndef WK_M10A_H
#define WK_M10A_H
#include "wk_m10.h"
#include <stdint.h>
#define TA_RESPONSE_MAX 4096
typedef struct {void *context;int (*open)(void *,unsigned,const char *,size_t);int (*write)(void *,const void *,size_t);int (*headers)(void *);int (*read)(void *,void *,size_t);int (*complete)(void *);void (*close)(void *);uint64_t (*now_ms)(void *);} ta_io;
typedef struct {unsigned outcome,retry_ms;uint64_t message_id;int http_status;} ta_result;
typedef struct {const int16_t *pcm;size_t samples;} ta_wav;
int ta_chat_valid(const char *);
int ta_token_valid(const char *);
int ta_parse(int http,const char *json,size_t bytes,const char *chat,ta_result *);
size_t ta_wav_read(const ta_wav *,size_t offset,void *,size_t capacity);
/* All blocking I/O is delegated to network worker. Unknown after any attempted
 * body write unless a definite API rejection or positive Message is received. */
int ta_send(const wm_work *,const char *chat,const ta_wav *,const uint8_t nonce[16],const ta_io *,ta_result *);
int ta_export_json(const wm_ctx *,int wifi,int telegram_configured,char *,size_t);
int ta_export_csv(const wm_ctx *,char *,size_t);
int ta_partition_allowed(uint32_t flash,uint32_t app_offset,uint32_t app_size,uint32_t offset,uint32_t size,unsigned subtype,int runtime_write_authorized);
#endif
