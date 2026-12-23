#pragma once
#include <stdint.h>
/* Pinned ESP-SR 2.6.1 1mic archive: 512-sample output ring frames.
 * Static conservative bound, NOT a private occupancy measurement. */
static inline uint64_t m19_afe_required_bytes(int vad,unsigned speech_ms,unsigned delay_ms,unsigned feed,unsigned credit){
 return (vad?(uint64_t)(speech_ms+delay_ms)*16*2:0)+(uint64_t)(credit+feed)*2;
}
static inline int m19_afe_budget_ok(int vad,unsigned speech_ms,unsigned delay_ms,
 unsigned ring_frames,unsigned feed,unsigned fetch,unsigned credit){
 if(!feed||fetch!=512||ring_frames!=8||speech_ms!=128||delay_ms!=0)return 0;
 return m19_afe_required_bytes(vad,speech_ms,delay_ms,feed,credit) < (uint64_t)ring_frames*fetch*2;
}

static inline int m19_feed_return_ok(int rc,uint64_t samples){return samples>0 && samples<=2048 && rc==(int)(samples*2);}
