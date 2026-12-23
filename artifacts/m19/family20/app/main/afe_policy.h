#pragma once
#include <stdbool.h>
#include <stdint.h>
/* ESP-SR 2.6.1 local header + matching prebuilt archive, not guessed API codes. */
enum {AFE_VALID=0,AFE_WAIT_EMPTY=1,AFE_NULL=2,AFE_BAD_RET=3,AFE_BAD_POINTER=4,AFE_BAD_LENGTH=5};
static inline int m15b_fetch_classify(bool present,int ret,bool data,int bytes,int expected){
    if(!present)return AFE_NULL;
    /* Matching archive sets data_size=0 and ret_value=-1 on an empty/short read. */
    if(ret==-1 && bytes==0)return AFE_WAIT_EMPTY;
    if(ret!=0)return AFE_BAD_RET;
    if(!data)return AFE_BAD_POINTER;
    if(bytes!=expected)return AFE_BAD_LENGTH;
    return AFE_VALID;
}
static inline bool m15b_wait_exhausted(unsigned consecutive,uint64_t stale_us){
    return consecutive>=5 || stale_us>=2000000;
}
