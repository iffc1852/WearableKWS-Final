#pragma once
#include <stddef.h>
#include <stdint.h>

/* Standalone, offline candidate. It does not change the deployed M17 Runtime. */
typedef enum {
    M19_WORD_NEED_HELP = 1, M19_WORD_CALL_FAMILY, M18_WORD_HELP_EN,
    M18_WORD_STOP_ZH, M18_WORD_YES_ZH, M18_WORD_HELP_ZH,
    M19_WORD_NEED_WATER, M19_WORD_NEED_FOOD, M19_WORD_THIRSTY,
    M19_WORD_HUNGRY, M19_WORD_HURT, M19_WORD_CANNOT_BREATHE,
    M19_WORD_CALL_POLICE, M19_WORD_CALL_AMBULANCE, M19_WORD_EMERGENCY,
    M19_WORD_LOST, M19_WORD_LEAVE_ALONE, M19_WORD_DONT_TOUCH,
    M19_WORD_FUCK, M19_WORD_BITCH, M19_WORD_SHIT, M19_WORD_ASSHOLE,
    M19_WORD_IDIOT
} m18_word;

typedef struct {
    m18_word word;
    uint64_t utterance_id;       /* One stable ID shared by both models for one speech segment. */
    uint64_t monotonic_us;       /* Recognition time, not HTTPS send time. */
    int time_trusted;
    int64_t utc_ms;              /* Captured at detection, only when time_trusted. */
    int native_score_valid;
    float native_score;          /* Native model score; never called a calibrated probability. */
} m18_notice_event;

typedef struct {
    uint64_t last_utterance_id;
    uint64_t last_emit_us;
    int has_last;
} m18_notice_state;

typedef enum {
    M18_ALLOW = 0, M18_DUPLICATE, M18_COOLDOWN, M18_OFFLINE,
    M18_STALE, M18_INVALID
} m18_notice_decision;

/* No hourly/day quota or NVS writes. The caller must drop rejected events. */
m18_notice_decision m18_notice_consider(m18_notice_state *state,
    const m18_notice_event *event, int wifi_online, uint64_t now_us);

/* UTF-8 Traditional Chinese; returns 0 on success and -1 on invalid/truncated. */
int m18_notice_format(const m18_notice_event *event, char *out, size_t cap);
