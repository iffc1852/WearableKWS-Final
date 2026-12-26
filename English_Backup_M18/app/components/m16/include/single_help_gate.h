#pragma once
#include <stdint.h>

/* Offline candidate. The caller must durably store the intent before transmit.
 * No event is armed by default, and UNKNOWN never becomes retryable. */
typedef enum { HELP_DISARMED, HELP_ARMED, HELP_INTENT_DURABLE,
               HELP_ACKED, HELP_UNKNOWN, HELP_FAILED } help_state;
typedef struct {
    char event_id[64];
    help_state state;
    unsigned send_attempts;
} help_gate;

void help_gate_init(help_gate *gate);
int help_gate_arm(help_gate *gate, const char *event_id, int is_new,
                  int is_help, int storage_healthy, int human_authorized);
int help_gate_intent_durable(help_gate *gate, const char *event_id,
                             int persistent_commit_ok);
int help_gate_begin_send(help_gate *gate, const char *event_id,
                         int storage_healthy);
int help_gate_finish(help_gate *gate, int tls_or_http_unknown,
                     int api_ok, uint64_t message_id);
