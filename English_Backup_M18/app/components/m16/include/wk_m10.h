#ifndef WK_M10_H
#define WK_M10_H
#include "wkws.h"
#define WM_ROWS WK_EVENTS
#define WM_WAL_MAX 262144u
enum {WM_PENDING,WM_INFLIGHT,WM_SENT,WM_UNKNOWN,WM_FAILED,WM_META_MISSING};
enum {WM_DISABLED,WM_COLLECTING,WM_READY,WM_AUDIO_INFLIGHT,WM_AUDIO_SENT,WM_AUDIO_UNKNOWN,WM_AUDIO_FAILED,WM_LOST,WM_UNAVAILABLE,WM_GAP,WM_CAPACITY};
enum {WM_OK,WM_UNSENT,WM_UNCERTAIN,WM_REJECT};
typedef struct {unsigned epoch,text,audio,attempts_a,attempts_b;uint64_t sample,message_a,message_b,next_a,next_b;int slot;unsigned synthetic;} wm_row;
/* ONE storage/sender owner. Audio lives in separate worker; no capture/ISR I/O.
 * No network call is made inside this engine. CRC sidecar keeps v1 format. */
typedef struct {wk_store v1;wm_row rows[WM_ROWS];unsigned count,blocked,consent;char journal[256],sidecar[256];uint64_t next_send;uint32_t wal_bytes;} wm_ctx;
typedef struct {unsigned index,stage;char event_id[64],text[400];uint64_t reply_message_id;int slot;} wm_work;
size_t wm_bytes(void);
int wm_open(wm_ctx *,const char *journal,const char *sidecar,const char *boot,int audio_consent);
int wm_accept(wm_ctx *,const wk_stream_event *,uint32_t epoch,uint64_t window_end_sample,unsigned *index);
int wm_accept_synthetic(wm_ctx *,const wk_stream_event *,uint32_t,uint64_t,unsigned *);
int wm_audio(wm_ctx *,unsigned index,unsigned status,int slot);
int wm_claim(wm_ctx *,uint64_t now_ms,int online,int tls_verified,wm_work *);
int wm_complete(wm_ctx *,const wm_work *,unsigned outcome,uint64_t message_id,uint64_t now_ms,unsigned retry_after_ms);
#endif
