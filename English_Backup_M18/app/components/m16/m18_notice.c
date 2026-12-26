#include "m18_notice.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define COOLDOWN_US UINT64_C(2000000)
#define MAX_EVENT_AGE_US UINT64_C(2000000)

static const char *keyword(m18_word word) {
    static const char *const names[] = {"", "STOP", "YES", "HELP", "停止", "確認", "救命"};
    return word >= M18_WORD_STOP_EN && word <= M18_WORD_HELP_ZH ? names[word] : NULL;
}

static const char *kind(m18_word word) {
    static const char *const names[] = {"", "STOP", "YES", "HELP", "STOP", "YES", "HELP"};
    return word >= M18_WORD_STOP_EN && word <= M18_WORD_HELP_ZH ? names[word] : NULL;
}

m18_notice_decision m18_notice_consider(m18_notice_state *state,
    const m18_notice_event *event, int wifi_online, uint64_t now_us) {
    if (!state || !event || !keyword(event->word) || !event->utterance_id ||
        !event->monotonic_us || now_us < event->monotonic_us) return M18_INVALID;
    /* Native result sequence is monotonic within one boot. Reject old replay too. */
    if (state->has_last && event->utterance_id <= state->last_utterance_id)
        return M18_DUPLICATE;
    if (!wifi_online) return M18_OFFLINE;
    if (now_us - event->monotonic_us > MAX_EVENT_AGE_US) return M18_STALE;
    if (state->has_last && now_us < state->last_emit_us)
        return M18_INVALID;
    if (state->has_last && now_us - state->last_emit_us < COOLDOWN_US)
        return M18_COOLDOWN;
    state->last_utterance_id = event->utterance_id;
    state->last_emit_us = now_us; /* Admission before HTTPS, including failure/UNKNOWN. */
    state->has_last = 1;
    return M18_ALLOW;
}

/* Howard Hinnant civil_from_days; no timezone database or local clock changes. */
static void civil_from_days(int64_t z, int *y, unsigned *m, unsigned *d) {
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = (unsigned)(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    *y = (int)(yoe + era * 400);
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    *d = doy - (153 * mp + 2) / 5 + 1;
    *m = mp + (mp < 10 ? 3 : (unsigned)-9);
    *y += *m <= 2;
}

int m18_notice_format(const m18_notice_event *event, char *out, size_t cap) {
    if (!event || !out || !cap || !keyword(event->word)) return -1;
    char time_text[48] = "未同步";
    if (event->time_trusted) {
        if (event->utc_ms < INT64_C(1704067200000) ||
            event->utc_ms > INT64_C(4102444800000)) return -1;
        int64_t local_seconds = event->utc_ms / 1000 + 8 * 3600;
        int y; unsigned m, d;
        civil_from_days(local_seconds / 86400, &y, &m, &d);
        int sec = (int)(local_seconds % 86400);
        int n = snprintf(time_text, sizeof time_text, "%04d/%02u/%02u %02d:%02d:%02d",
                         y, m, d, sec / 3600, (sec / 60) % 60, sec % 60);
        if (n < 0 || (size_t)n >= sizeof time_text) return -1;
    }
    char score_text[32] = "未提供";
    if (event->native_score_valid && isfinite(event->native_score) &&
        event->native_score >= 0.0f && event->native_score <= 1.0f) {
        int n = snprintf(score_text, sizeof score_text, "%.3f", (double)event->native_score);
        if (n < 0 || (size_t)n >= sizeof score_text) return -1;
    }
    int n = snprintf(out, cap,
        "LIVE_ONLY｜語音關鍵字偵測通知\n關鍵字：%s\n辨識語言：%s\n事件類型：%s\n"
        "偵測時間：%s%s\n模型分數：%s\n裝置：WearableKWS ESP32-S3",
        keyword(event->word), event->word <= M18_WORD_HELP_EN ? "英文" : "中文",
        kind(event->word), time_text, event->time_trusted ? "（台灣時間）" : "", score_text);
    if (n < 0 || (size_t)n >= cap) { out[0] = 0; return -1; }
    return 0;
}
