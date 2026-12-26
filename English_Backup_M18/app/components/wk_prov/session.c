#include "wk_prov.h"
#include "mbedtls/ecp.h"
#include "mbedtls/ecdh.h"
#include "mbedtls/gcm.h"
#include "mbedtls/hkdf.h"
#include "mbedtls/md.h"
#include "mbedtls/sha256.h"
#include "mbedtls/platform_util.h"
#include <stdlib.h>
#include <string.h>
struct wp_session {mbedtls_ecp_keypair key;wp_rng_fn rng;void *rng_context;uint64_t opened;unsigned char device[6],firmware[32],sid[16],pub[32],ackkey[32],request[32],iv[12];int active,ack_ready;};
static int equal(const unsigned char *a,const unsigned char *b,size_t n){unsigned v=0;for(size_t i=0;i<n;i++)v|=a[i]^b[i];return v==0;}
wp_session *wp_new(const unsigned char dev[6],const unsigned char fw[32],wp_rng_fn rng,void *context){
 if(!dev||!fw||!rng)return NULL;wp_session *s=calloc(1,sizeof(*s));if(!s)return NULL;mbedtls_ecp_keypair_init(&s->key);memcpy(s->device,dev,6);memcpy(s->firmware,fw,32);s->rng=rng;s->rng_context=context;return s;
}
void wp_close(wp_session *s){if(!s)return;mbedtls_ecp_keypair_free(&s->key);mbedtls_ecp_keypair_init(&s->key);mbedtls_platform_zeroize(s->ackkey,32);s->active=s->ack_ready=0;}
void wp_free(wp_session *s){if(!s)return;wp_close(s);mbedtls_platform_zeroize(s,sizeof(*s));free(s);}
int wp_begin(wp_session *s,uint64_t now,int physical,int gates){
 if(!s||!physical||!gates)return -1;wp_close(s);
 if(s->rng(s->rng_context,s->sid,16)||mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_CURVE25519,&s->key,s->rng,s->rng_context)||mbedtls_mpi_write_binary_le(&s->key.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(X),s->pub,32)){wp_close(s);return -2;}
 s->opened=now;s->active=1;return 0;
}
int wp_active(wp_session *s,uint64_t now){if(!s||!s->active)return 0;if(now<s->opened||now-s->opened>=WP_WINDOW_MS){wp_close(s);return 0;}return 1;}
int wp_public(wp_session *s,unsigned char sid[16],unsigned char pub[32]){if(!s||!s->active||!sid||!pub)return -1;memcpy(sid,s->sid,16);memcpy(pub,s->pub,32);return 0;}
int wp_decrypt(wp_session *s,uint64_t now,const unsigned char sid[16],const unsigned char peer[32],const unsigned char iv[12],const unsigned char *cipher,size_t n,const unsigned char tag[16],unsigned char *plain,size_t cap){
 if(!s||!sid||!peer||!iv||!cipher||!tag||!plain||n==0||n>WP_MAX||cap<n+1)return -1;
 if(!wp_active(s,now))return -2;s->active=0; /* even invalid sid burns this opening */
 if(!equal(sid,s->sid,16)){wp_close(s);return -3;}
 unsigned char shared[32]={0},keys[64]={0},info[128],digest[WP_MAX+16];size_t at=0;int rc=-4;
 memcpy(info+at,"WKWS-PROV1",10);at+=10;memcpy(info+at,s->device,6);at+=6;memcpy(info+at,s->firmware,32);at+=32;memcpy(info+at,s->sid,16);at+=16;memcpy(info+at,s->pub,32);at+=32;memcpy(info+at,peer,32);at+=32;
 mbedtls_ecp_point q;mbedtls_mpi secret;mbedtls_gcm_context gcm;mbedtls_ecp_point_init(&q);mbedtls_mpi_init(&secret);mbedtls_gcm_init(&gcm);
 if(mbedtls_mpi_read_binary_le(&q.MBEDTLS_PRIVATE(X),peer,32)||mbedtls_mpi_lset(&q.MBEDTLS_PRIVATE(Z),1)||mbedtls_ecdh_compute_shared(&s->key.MBEDTLS_PRIVATE(grp),&secret,&q,&s->key.MBEDTLS_PRIVATE(d),s->rng,s->rng_context)||mbedtls_mpi_write_binary_le(&secret,shared,32))goto done;
 unsigned nonzero=0;for(unsigned i=0;i<32;i++)nonzero|=shared[i];if(!nonzero)goto done;
 if(mbedtls_hkdf(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),sid,16,shared,32,info,at,keys,64)||mbedtls_gcm_setkey(&gcm,MBEDTLS_CIPHER_ID_AES,keys,256)||mbedtls_gcm_auth_decrypt(&gcm,n,iv,12,info,at,tag,16,cipher,plain))goto done;
 plain[n]=0;memcpy(s->ackkey,keys+32,32);memcpy(s->iv,iv,12);memcpy(digest,cipher,n);memcpy(digest+n,tag,16);
 if(mbedtls_sha256(digest,n+16,s->request,0))goto done;s->ack_ready=1;rc=0;
 done:
 mbedtls_ecp_point_free(&q);mbedtls_mpi_free(&secret);mbedtls_gcm_free(&gcm);mbedtls_ecp_keypair_free(&s->key);mbedtls_ecp_keypair_init(&s->key);
 mbedtls_platform_zeroize(shared,sizeof(shared));mbedtls_platform_zeroize(keys,sizeof(keys));mbedtls_platform_zeroize(digest,sizeof(digest));
 if(rc){mbedtls_platform_zeroize(plain,cap);s->ack_ready=0;mbedtls_platform_zeroize(s->ackkey,32);}return rc;
}
int wp_ack(wp_session *s,int applied,unsigned char out[32]){
 if(!s||!s->ack_ready||!out)return -1;unsigned char data[65];memcpy(data,"ACK1",4);memcpy(data+4,s->sid,16);memcpy(data+20,s->iv,12);memcpy(data+32,s->request,32);data[64]=applied?1:0;
 int rc=mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),s->ackkey,32,data,sizeof(data),out);mbedtls_platform_zeroize(s->ackkey,32);s->ack_ready=0;return rc;
}
