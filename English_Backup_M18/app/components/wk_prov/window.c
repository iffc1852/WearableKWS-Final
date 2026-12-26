#include "wk_window.h"
int wc_open(wc_window *w,uint64_t now,int gates){if(!w||!gates||w->consumed)return -1;w->consumed=1;w->active=1;w->opened=now;return 0;}
int wc_active(wc_window *w,uint64_t now){if(!w||!w->active)return 0;if(now<w->opened||now-w->opened>=60000){w->active=0;return 0;}return 1;}
void wc_finish(wc_window *w){if(w)w->active=0;}

int wc_plain_dashboard(int requested){return requested?-1:0;}
int wc_live_event_allowed(int demo_only){return !demo_only;}
