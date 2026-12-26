#pragma once
#include "m18_notice.h"
#include <math.h>
/* Eligibility is independent of the build's diagnostic no-outbound gate. */
static inline int m19_notify_allowed(unsigned id){return id>=1 && id<=20;}
static inline m18_word m19_notice_word(unsigned id){
 return m19_notify_allowed(id)?(m18_word)(id<=3?id:id+3):(m18_word)0;
}

static inline int m19_notify_admit(unsigned id,float score,int diagnostic){return !diagnostic && m19_notify_allowed(id) && isfinite(score) && score>=0 && score<=1;}
