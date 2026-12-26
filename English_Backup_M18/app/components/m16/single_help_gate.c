#include "single_help_gate.h"
#include <string.h>

void help_gate_init(help_gate *g) { if (g) memset(g, 0, sizeof(*g)); }
static int valid_id(const char *s) {
    size_t n = s ? strlen(s) : 0;
    if (n < 34 || n >= 64 || s[32] != '-') return 0;
    for (size_t i=0;i<32;i++) if (!((s[i]>='0'&&s[i]<='9') ||
        (s[i]>='a'&&s[i]<='f'))) return 0;
    for (size_t i=33;i<n;i++) if (s[i]<'0'||s[i]>'9') return 0;
    return 1;
}
int help_gate_arm(help_gate *g,const char *id,int fresh,int help,int healthy,int authorized) {
    if (!g || g->state != HELP_DISARMED || !valid_id(id) ||
        !fresh || !help || !healthy || !authorized) return -1;
    memcpy(g->event_id,id,strlen(id)+1);g->state=HELP_ARMED;return 0;
}
int help_gate_intent_durable(help_gate *g,const char *id,int committed) {
    if (!g || g->state!=HELP_ARMED || !id || strcmp(g->event_id,id)) return -1;
    if (!committed) { g->state=HELP_FAILED;return -2; }
    g->state=HELP_INTENT_DURABLE;return 0;
}
int help_gate_begin_send(help_gate *g,const char *id,int healthy) {
    if (!g || g->state!=HELP_INTENT_DURABLE || !id ||
        strcmp(g->event_id,id) || !healthy || g->send_attempts) return -1;
    g->send_attempts=1;g->state=HELP_UNKNOWN;return 0;
}
int help_gate_finish(help_gate *g,int unknown,int api_ok,uint64_t message_id) {
    if (!g || g->state!=HELP_UNKNOWN || g->send_attempts!=1) return -1;
    if (!unknown && api_ok && message_id) {g->state=HELP_ACKED;return 0;}
    g->state=HELP_UNKNOWN;return -2;
}
