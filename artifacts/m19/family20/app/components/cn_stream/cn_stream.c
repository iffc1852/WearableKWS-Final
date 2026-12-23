#include "cn_stream.h"
#include <string.h>
bool cn_init(cn_stream *s,size_t n){
    if(!s || n==0 || n>CN_MAX_FEED)return false;
    memset(s,0,sizeof(*s));s->wanted=n;return true;
}
bool cn_push(cn_stream *s,const int16_t *pcm,size_t n,uint64_t offset,cn_feed_fn feed,void *context){
    if(!s || !pcm || !feed || s->failed || s->wanted==0 || s->wanted>CN_MAX_FEED)return false;
    if(n>UINT64_MAX-offset || (s->initialized && offset!=s->expected)){
        s->failed=true;return false;
    }
    s->initialized=true;s->expected=offset+n;
    for(size_t i=0;i<n;i++){
        s->pcm[s->filled++]=pcm[i];
        if(s->filled==s->wanted){
            if(feed(context,s->pcm,s->wanted)<0){s->failed=true;return false;}
            s->filled=0;
        }
    }
    return true;
}
