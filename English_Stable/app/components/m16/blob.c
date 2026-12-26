#include "m16_blob.h"
#include <string.h>
static void put(unsigned char *p,uint32_t n){for(unsigned i=0;i<4;i++)p[i]=(unsigned char)(n>>(8*i));}
static uint32_t get(const unsigned char *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
uint32_t m16_crc_bytes(const void *v,size_t n){const unsigned char *p=v;uint32_t c=~0u;while(n--){c^=*p++;for(int i=0;i<8;i++)c=(c>>1)^((0u-(c&1))&0xedb88320u);}return ~c;}
int m16_blob_pack(const void *raw,size_t n,void *out,size_t cap,size_t *used){
 if(!raw||!out||!used||n>8192||cap<n+16)return -1;unsigned char *p=out;memcpy(p,"M16J",4);put(p+4,1);put(p+8,(uint32_t)n);put(p+12,m16_crc_bytes(raw,n));memcpy(p+16,raw,n);*used=n+16;return 0;
}
int m16_blob_unpack(const void *raw,size_t n,void *out,size_t cap,size_t *used){
 if(!raw||!out||!used||n<16)return -1;const unsigned char *p=raw;uint32_t length=get(p+8);
 if(memcmp(p,"M16J",4)||get(p+4)!=1||length>cap||length+16!=n||m16_crc_bytes(p+16,length)!=get(p+12))return -2;
 memcpy(out,p+16,length);*used=length;return 0;
}
