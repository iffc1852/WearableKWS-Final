#ifndef WKWS_H
#define WKWS_H
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#define WK_BANDS 13
#define WK_TEMPLATE_MAX 128
#define WK_KEYWORDS 32 /* Bounded catalog capacity, independent of model class count. */
#define WK_TEMPLATES 9
#define WK_EVENTS 128
#define WK_RING 32000
#define WK_FRAME 400
#define WK_HOP 160
#define WK_RATE 16000
/* Scores: template distance is not a probability; wearer UNKNOWN is production default. */
typedef enum { WK_SOURCE_UNKNOWN=0, WK_SOURCE_WEARER=1, WK_SOURCE_OTHER=2 } wk_source;
typedef struct { uint32_t id; float threshold; uint16_t frames; float features[WK_TEMPLATE_MAX][WK_BANDS]; } wk_template;
typedef struct { uint32_t keyword; float score; uint64_t start_ms,end_ms; uint32_t score_kind; } wk_detection;
typedef struct {
 wk_template templates[WK_TEMPLATES]; unsigned template_count;
 float prev[WK_TEMPLATES][WK_TEMPLATE_MAX+1]; uint64_t starts[WK_TEMPLATES][WK_TEMPLATE_MAX+1];
 int feature_mode; int16_t ring[WK_RING]; uint32_t ring_pos; uint64_t samples; float dc_x,dc_y;
 int16_t frame[WK_FRAME]; unsigned frame_n,hop_n; float vad_rms;
 uint64_t last_keyword_ms[WK_KEYWORDS]; uint64_t feature_frames;
} wk_audio;
typedef struct { uint32_t version; char boot_id[33]; uint64_t sequence,uptime_ms; int64_t utc_ms;
 uint32_t keyword; uint32_t score_kind; float kws_score; wk_source source; float wearer_score;
 uint8_t synced; uint16_t attempts; uint64_t next_retry_ms; } wk_event;
typedef struct { char boot_id[33]; uint64_t sequence; wk_event events[WK_EVENTS]; unsigned count; bool storage_fault; bool write_blocked; } wk_store;
void wk_audio_init(wk_audio *a);
int wk_audio_feature_mode(wk_audio *a,int mode);
int wk_features_mfcc(const int16_t *pcm,float *features,float *rms);
int wk_template_add(wk_audio *a,uint32_t id,const float *features,unsigned frames,float threshold);
int wk_features(const int16_t *pcm,float *features,float *rms);
int wk_audio_push(wk_audio *a,const int16_t *pcm,size_t count,wk_detection *detections,size_t capacity);
/* direct-frame entry point for deterministic DTW algorithm tests; never represents speech accuracy */
int wk_kws_frame(wk_audio *a,const float *features,float rms,uint64_t end_ms,wk_detection *out);
wk_source wk_wearer_unavailable(const int16_t *pcm,size_t count,float *score);
int wk_store_open(wk_store *s,const char *boot_id,const char *journal);
int wk_store_event(wk_store *s,const char *journal,const wk_detection *d,wk_source source,float wearer_score,uint64_t uptime_ms,int64_t utc_ms,wk_event *out);
int wk_store_ack(wk_store *s,const char *journal,const char *boot_id,uint64_t seq);
int wk_store_retry(wk_store *s,const char *journal,const char *boot_id,uint64_t seq,uint64_t now_ms);
int wk_store_json(const wk_store *s,char *out,size_t cap);
int wk_store_csv(const wk_store *s,char *out,size_t cap);
int wk_store_append_raw(const char *journal,const char *payload); /* CRC-framed append, fault-injection accessible */
const char *wk_keyword(uint32_t id);
int wk_keyword_slot(uint32_t id);
int wk_keyword_known(uint32_t id);
int wk_keyword_enabled(uint32_t id);
typedef struct {uint32_t keyword;float on,off;uint32_t confirm_frames,release_frames,min_gap_ms,max_hop_ms;} wk_stream_config;
typedef struct {wk_stream_config config;uint32_t high,low;uint64_t candidate_start,last_end,last_fire;float peak;bool seen,fired,latched;} wk_stream;
typedef struct {uint32_t keyword;uint64_t trigger_ms,support_start_ms,support_end_ms;float peak;bool word_times_known;} wk_stream_event;
int wk_stream_init(wk_stream *state,const wk_stream_config *config);
int wk_stream_score(wk_stream *state,float probability,uint64_t window_start_ms,uint64_t window_end_ms,wk_stream_event *out);
int wk_store_stream_event(wk_store *store,const char *journal,const wk_stream_event *event,wk_source source,float wearer_score,int64_t utc_ms,wk_event *out);
enum {WK_CONTEXT_UNKNOWN=0,WK_CONTEXT_ORDINARY=1,WK_CONTEXT_QUOTATION=2,WK_CONTEXT_LITERAL=3};
enum {WK_POLICY_SUPPRESS=0,WK_POLICY_REVIEW=1,WK_POLICY_LEXICAL_CANDIDATE=2};
int wk_policy_decide(uint32_t keyword,wk_source source,int verified_context);
const char *wk_source_name(wk_source s);
/* Experimental personalization baseline. Enrollment must be real/consented; no enrollment => UNKNOWN. */
typedef struct { float centroid[2][WK_BANDS]; uint32_t count[2]; float max_distance,margin; } wk_wearer;
void wk_wearer_init(wk_wearer *w,float max_distance,float margin);
int wk_wearer_enroll(wk_wearer *w,wk_source label,const float *features);
wk_source wk_wearer_classify(const wk_wearer *w,const float *features,float *score);

/* UTC is derived only from a validated synchronization anchor, expires offline. */
typedef struct { uint64_t mono_ms,max_age_ms; int64_t utc_ms; bool synchronized; } wk_clock;
void wk_clock_init(wk_clock *clock,uint64_t max_age_ms);
int wk_clock_sync(wk_clock *clock,uint64_t mono_ms,int64_t utc_ms);
int wk_clock_now(const wk_clock *clock,uint64_t mono_ms,int64_t *utc_ms);
void wk_secure_zero(void *data,size_t count);
int wk_token_valid(const char *token);
int wk_dashboard_authorized(const char *secret,const char *header);
#endif
