#ifndef WK_PROV_H
#define WK_PROV_H
#include <stddef.h>
#include <stdint.h>
#define WP_MAX 1024
#define WP_WINDOW_MS 60000u
typedef int (*wp_rng_fn)(void *,unsigned char *,size_t);
typedef struct wp_session wp_session;
typedef struct {const char *ssid,*password,*token,*chat_id,*web_key;int telegram,storage,dashboard,sntp,demo_once;int64_t utc_ms;unsigned cooldown_ms;} wp_payload;
typedef int (*wp_apply_fn)(void *,const wp_payload *);
wp_session *wp_new(const unsigned char device[6],const unsigned char firmware[32],wp_rng_fn,void *);
void wp_free(wp_session *);
int wp_begin(wp_session *,uint64_t now_ms,int physical_presence,int gates_passed);
int wp_public(wp_session *,unsigned char sid[16],unsigned char pub[32]);
int wp_active(wp_session *,uint64_t now_ms);
void wp_close(wp_session *);
/* Single authenticated attempt per physical opening. AAD binds device, App,
 * fresh session, device key and client key. Trusted direct USB required. */
int wp_decrypt(wp_session *,uint64_t now,const unsigned char sid[16],const unsigned char client[32],const unsigned char iv[12],const unsigned char *cipher,size_t n,const unsigned char tag[16],unsigned char *plain,size_t cap);
int wp_ack(wp_session *,int applied,unsigned char out[32]);
int wp_payload_apply(unsigned char *plain,size_t n,wp_apply_fn,void *context);
#endif
