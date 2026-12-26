#ifndef WK_WINDOW_H
#define WK_WINDOW_H
#include <stdint.h>
typedef struct {unsigned consumed,active;uint64_t opened;} wc_window;
/* Trusted-host request is NOT proof of human consent or physical presence. */
int wc_open(wc_window *,uint64_t now,int gates);
int wc_active(wc_window *,uint64_t now);
int wc_live_event_allowed(int demo_only);
int wc_plain_dashboard(int requested);
void wc_finish(wc_window *);
#endif
