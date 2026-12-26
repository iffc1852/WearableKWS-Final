/* Low-priority store and network workers. No I/O or mutex wait on audio path. */
#include "m16.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_http_client.h"
#include "m17_policy.h"
#include "m17_demo_once.h"
#include "m17_auto_policy.h"
#include "m18_notice.h"
#include "m19_notify_policy.h"
#ifndef M19_DIAG_NO_TELEGRAM
#define M19_DIAG_NO_TELEGRAM 1
#endif
#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#include <math.h>
#include <sys/time.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include "esp_random.h"
#include "esp_mac.h"
#include "nvs.h"
#include "nvs_flash.h"
static struct {char ssid[33],password[64],token[128],chat[24];int storage,telegram;unsigned cooldown;} cfg;
static _Atomic int configured,online,storage_state,worker_fault,time_authoritative;
/* Recovery build: historical Pending must never drain on Wi-Fi reconnection. */
#define M17_OUTBOUND_DISABLED 1
static int demo_operator_proof_available(void){return 0;}
static _Atomic int demo_queued,demo_transmitting;
static _Atomic int auto_transmitting;
static _Atomic uint32_t auto_candidate_drop,auto_attempts;
static uint8_t auto_boot_nonce[8];
static demo_once demo_gate;
static _Atomic int storage_first_failure_recorded;
static void storage_failure_once(const char *stage,int code){
 if(!atomic_exchange(&storage_first_failure_recorded,1))
  printf("WK_M17_STORAGE_FIRST_FAILURE stage=%s code=%d no_erase=1\n",stage,code);
}
static _Atomic int local_storage_mode;
static _Atomic int wifi_adopted;
static _Atomic uint32_t enqueue_max,queue_age_max,flash_max,http_max,queue_drop,raw_saved,persist_rejected,group_count,pending_count,acked_count,unknown_count,wifi_attempts;
static QueueHandle_t input_queue,work_queue,result_queue,auto_queue;
static wk_clock utc_clock;static portMUX_TYPE clock_mux=portMUX_INITIALIZER_UNLOCKED;
static void maximum(_Atomic uint32_t *p,uint64_t x){uint32_t n=x>UINT32_MAX?UINT32_MAX:(uint32_t)x,old=atomic_load(p);while(n>old&&!atomic_compare_exchange_weak(p,&old,n)){};}
static uint64_t now_ms(void){return (uint64_t)esp_timer_get_time()/1000;}
int m16_configured(void){return atomic_load_explicit(&configured,memory_order_acquire);}
void m16_wifi_adopt(void){atomic_store(&wifi_adopted,1);atomic_store(&online,1);}
int64_t m16_time_at(uint64_t mono){int64_t utc=-1;portENTER_CRITICAL(&clock_mux);wk_clock_now(&utc_clock,mono,&utc);portEXIT_CRITICAL(&clock_mux);return utc;}
static int clean(const char *s,size_t cap){if(!s||strlen(s)>=cap)return 0;for(const unsigned char *p=(const unsigned char*)s;*p;p++)if(*p<32||*p==127)return 0;return 1;}
int m16_settings_valid(const m16_settings *s){
 if(!s||!clean(s->ssid,33)||!clean(s->password,64)||s->cooldown_ms<100||s->cooldown_ms>60000)return -1;
 if(M16_LOCAL_ONLY && s->telegram)return -5;
 if(s->telegram&&(!s->storage||!*s->ssid||!ta_token_valid(s->token)||!ta_chat_valid(s->chat)||s->utc_ms<1704067200000LL||s->utc_ms>4102444800000LL))return -2;
 return 0;
}
int m16_configure(const m16_settings *s){
 int valid=m16_settings_valid(s);
 if(valid)return valid;
 if(m16_configured())return -1;
 memset(&cfg,0,sizeof(cfg));snprintf(cfg.ssid,sizeof(cfg.ssid),"%s",s->ssid);snprintf(cfg.password,sizeof(cfg.password),"%s",s->password);
 if(s->telegram){snprintf(cfg.token,sizeof(cfg.token),"%s",s->token);snprintf(cfg.chat,sizeof(cfg.chat),"%s",s->chat);}
 cfg.storage=s->storage!=0;cfg.telegram=s->telegram!=0;cfg.cooldown=s->cooldown_ms;
 wk_clock_init(&utc_clock,UINT64_C(7)*86400000);
 if(s->utc_ms>=1704067200000LL&&s->utc_ms<=4102444800000LL){
  if(wk_clock_sync(&utc_clock,now_ms(),s->utc_ms))return -3;
  /* A provisioning timestamp is not authoritative. SNTP sets system time later. */
 }
 atomic_store_explicit(&configured,1,memory_order_release);return 0;
}
void m16_flash_metric(uint32_t us){maximum(&flash_max,us);}
int m16_submit(unsigned command,float probability,uint64_t seq,uint64_t uptime,uint64_t samples){
 uint64_t began=(uint64_t)esp_timer_get_time();m16_input in={command,probability,seq,uptime,samples,began};
 /* Candidate A LIVE_ONLY: never append new Raw/Notify to legacy journals. */
 /* A disconnected detection is never queued for later reconnect replay. */
 if(m19_notify_admit(command,probability,M19_DIAG_NO_TELEGRAM)&&
    auto_queue&&m16_configured()&&cfg.telegram&&
    atomic_load(&online)&&atomic_load(&time_authoritative)&&
    xQueueSend(auto_queue,&in,0)!=pdTRUE)atomic_fetch_add(&auto_candidate_drop,1);
 maximum(&enqueue_max,(uint64_t)esp_timer_get_time()-began);return 0;
}
#if !M16_LOCAL_ONLY
static void wifi_event(void *ctx,esp_event_base_t base,int32_t id,void *data){(void)ctx;
 if(base==IP_EVENT&&id==IP_EVENT_STA_GOT_IP){atomic_store(&online,1);printf("WK_M17_WIFI_GOT_IP dhcp=1\n");}
 if(base==WIFI_EVENT&&id==WIFI_EVENT_STA_DISCONNECTED){
  atomic_store(&online,0);
  const wifi_event_sta_disconnected_t *event=data;
  printf("WK_M17_WIFI_DISCONNECTED reason=%u\n",event?(unsigned)event->reason:0u);
 }
}
static void wifi_poll(void){
 static int started,failed;static uint64_t next;static unsigned failures;
 if(!m16_configured()||!cfg.ssid[0]||failed)return;
 if(!started){
  if(atomic_load(&wifi_adopted)){
   if(esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,wifi_event,NULL)!=ESP_OK||esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,wifi_event,NULL)!=ESP_OK){failed=1;return;}
   started=1;return;
  }
  esp_log_level_set("wifi",ESP_LOG_WARN);esp_err_t rc=esp_netif_init();if(rc!=ESP_OK&&rc!=ESP_ERR_INVALID_STATE){failed=1;return;}
  rc=esp_event_loop_create_default();if((rc!=ESP_OK&&rc!=ESP_ERR_INVALID_STATE)||!esp_netif_create_default_wifi_sta()){failed=1;return;}
  wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();init.nvs_enable=0;
  if(esp_wifi_init(&init)!=ESP_OK||esp_wifi_set_storage(WIFI_STORAGE_RAM)!=ESP_OK){failed=1;return;}
  if(esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,wifi_event,NULL)!=ESP_OK||esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,wifi_event,NULL)!=ESP_OK){failed=1;return;}
  wifi_config_t w={0};memcpy(w.sta.ssid,cfg.ssid,strlen(cfg.ssid));memcpy(w.sta.password,cfg.password,strlen(cfg.password));w.sta.pmf_cfg.capable=true;
  if(esp_wifi_set_mode(WIFI_MODE_STA)!=ESP_OK||esp_wifi_set_config(WIFI_IF_STA,&w)!=ESP_OK||esp_wifi_start()!=ESP_OK){failed=1;return;}started=1;
 }
 if(atomic_load(&online)){failures=0;return;}
 uint64_t now=now_ms();if(now<next)return;
 esp_err_t connect_rc=esp_wifi_connect();atomic_fetch_add(&wifi_attempts,1);
 if(connect_rc!=ESP_OK)printf("WK_M17_WIFI_CONNECT_ERROR code=%d\n",(int)connect_rc);
 if(failures<6)failures++;next=now+(UINT64_C(1000)<<failures);
}
typedef struct {esp_http_client_handle_t client;char url[256];int64_t deadline;} native;
static int remaining(native *n){int64_t us=n->deadline-esp_timer_get_time();return us<=0?0:(int)(us/1000)+1;}
static int send_ready(void){
 if(M19_DIAG_NO_TELEGRAM||M17_OUTBOUND_DISABLED||atomic_load(&storage_state)!=1)return 0;
 if(!m16_configured()||!cfg.telegram||!atomic_load(&online)||!atomic_load(&time_authoritative))return 0;
 int64_t anchor=m16_time_at(now_ms());struct timeval tv;gettimeofday(&tv,NULL);int64_t system=(int64_t)tv.tv_sec*1000+tv.tv_usec/1000;
 return anchor>=0&&llabs(system-anchor)<5000;
}
static int demo_network_ready(void){
 return m16_configured()&&cfg.telegram&&atomic_load(&online)&&
        atomic_load(&time_authoritative)&&ta_token_valid(cfg.token)&&ta_chat_valid(cfg.chat);
}
/* A single persistent attempt marker prevents reboot replay. No erase path. */
static int demo_commit_attempt(void){
 nvs_handle_t h;uint8_t prior=0;
 if(nvs_flash_init_partition("m17safe")!=ESP_OK)return -1;
 if(nvs_open_from_partition("m17safe","m17demo",NVS_READWRITE,&h)!=ESP_OK)return -1;
 esp_err_t rc=nvs_get_u8(h,"demo_try",&prior);
 if(rc!=ESP_ERR_NVS_NOT_FOUND){nvs_close(h);return -1;}
 rc=nvs_set_u8(h,"demo_try",1);if(rc==ESP_OK)rc=nvs_commit(h);
 nvs_close(h);return rc==ESP_OK?0:-1;
}
/* M18 fallback is LIVE_ONLY: no quota reads/writes and no historical replay.
 * Old quota_v1/used keys remain untouched for an M17 rollback. */
static void demo_console_task(void *arg){(void)arg;
 int flags=fcntl(STDIN_FILENO,F_GETFL);
 if(flags<0||fcntl(STDIN_FILENO,F_SETFL,flags|O_NONBLOCK)<0){vTaskDelete(NULL);return;}
 while(!demo_network_ready())vTaskDelay(pdMS_TO_TICKS(200));
 uint8_t random_bytes[16];esp_fill_random(random_bytes,sizeof(random_bytes));
 char challenge[33];static const char hex[]="0123456789abcdef";
 for(unsigned i=0;i<16;i++){challenge[i*2]=hex[random_bytes[i]>>4];challenge[i*2+1]=hex[random_bytes[i]&15];}challenge[32]=0;
 demo_once_init(&demo_gate,challenge,now_ms()+120000);
 uint8_t mac[6];if(esp_efuse_mac_get_default(mac)!=ESP_OK){vTaskDelete(NULL);return;}
 char mac_text[13];for(unsigned i=0;i<6;i++){mac_text[i*2]=hex[mac[i]>>4];mac_text[i*2+1]=hex[mac[i]&15];}mac_text[12]=0;
 printf("WK_M17_DEMO_READY mac=%s expires_in_s=120 challenge=%s\n",mac_text,challenge);
 char line[64];unsigned used=0;int done=0;
 while(!done&&now_ms()<demo_gate.expires_ms){
  char buf[32];int n=(int)read(STDIN_FILENO,buf,sizeof(buf));
  if(n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK)break;
  for(int i=0;i<n;i++){
   if(buf[i]=='\n'){
    line[used]=0;if(used&&line[used-1]=='\r')line[--used]=0;
    if(!strcmp(line,"WKDEMO1 HELLO")){
      printf("WK_M17_DEMO_READY mac=%s expires_in_s=%"PRIu64" challenge=%s\n",mac_text,
         demo_gate.expires_ms>now_ms()?(demo_gate.expires_ms-now_ms())/1000:0,challenge);
    }else if(used==44&&!strncmp(line,"WKDEMO1 ARM ",12)){
      /* A public USB challenge proves freshness, not human authorization.
       * No trusted proof channel exists yet. Fail closed even for a matching
       * challenge; never substitute a hard-coded `approved=1`. */
      printf("WK_M17_DEMO_REJECT reason=operator_auth_unavailable\n");done=1;
    }else {printf("WK_M17_DEMO_REJECT reason=invalid_or_expired\n");done=1;}
    used=0;
   }else if(used<sizeof(line)-1)line[used++]=buf[i];else done=1;
  }
  vTaskDelay(pdMS_TO_TICKS(20));
 }
 memset(challenge,0,sizeof(challenge));memset(line,0,sizeof(line));
 vTaskDelete(NULL);
}
static int open_io(void *v,unsigned stage,const char *content,size_t bytes){native *n=v;
 if(M19_DIAG_NO_TELEGRAM){(void)n;(void)stage;(void)content;(void)bytes;return -1;}
 if(stage!=1||!((atomic_load(&demo_transmitting)||atomic_load(&auto_transmitting))?
      demo_network_ready():send_ready())||bytes>INT32_MAX||remaining(n)<1)return -1;
 int used=snprintf(n->url,sizeof(n->url),"https://api.telegram.org/bot%s/sendMessage",cfg.token);if(used<0||(size_t)used>=sizeof(n->url))return -1;
 const char *tags[]={"HTTP_CLIENT","esp-tls","esp_tls_mbedtls","TRANSPORT_BASE","esp-x509-crt-bundle"};for(unsigned i=0;i<sizeof(tags)/sizeof(tags[0]);i++)esp_log_level_set(tags[i],ESP_LOG_NONE);
 esp_http_client_config_t c={.url=n->url,.crt_bundle_attach=esp_crt_bundle_attach,.skip_cert_common_name_check=false,.disable_auto_redirect=true,.timeout_ms=remaining(n),.buffer_size=1024,.buffer_size_tx=1024,.keep_alive_enable=false};
 n->client=esp_http_client_init(&c);if(!n->client)return -1;
 esp_http_client_set_method(n->client,HTTP_METHOD_POST);esp_http_client_set_header(n->client,"Content-Type",content);return esp_http_client_open(n->client,(int)bytes)==ESP_OK?0:-1;
}
static int write_io(void *v,const void *p,size_t n){native *c=v;int ms=remaining(c);if(!ms)return -1;esp_http_client_set_timeout_ms(c->client,ms);int result=esp_http_client_write(c->client,p,(int)n);vTaskDelay(1);return result;}
static int header_io(void *v){native *c=v;int ms=remaining(c);if(!ms)return -1;esp_http_client_set_timeout_ms(c->client,ms);if(esp_http_client_fetch_headers(c->client)<0)return -1;return esp_http_client_get_status_code(c->client);}
static int read_io(void *v,void *p,size_t n){native *c=v;int ms=remaining(c);if(!ms)return -1;esp_http_client_set_timeout_ms(c->client,ms);return esp_http_client_read(c->client,p,(int)n);}
static int complete_io(void *v){return esp_http_client_is_complete_data_received(((native*)v)->client);}
static void close_io(void *v){native *c=v;if(c->client){esp_http_client_close(c->client);esp_http_client_cleanup(c->client);}wk_secure_zero(c->url,sizeof(c->url));}
static uint64_t now_io(void *v){(void)v;return now_ms();}
typedef struct {m16_work work;ta_result result;} completed;
static void network_task(void *arg){(void)arg;for(;;){
 static m18_notice_state live_policy;
 wifi_poll();m16_work work;
 static int sntp_started;
 if(atomic_load(&online)&&!sntp_started){
  esp_sntp_config_t c=ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
  if(esp_netif_sntp_init(&c)==ESP_OK)sntp_started=1;
 }
 if(sntp_started&&!atomic_load(&time_authoritative)&&esp_netif_sntp_sync_wait(0)==ESP_OK){
  struct timeval tv;gettimeofday(&tv,NULL);
  int64_t utc=(int64_t)tv.tv_sec*1000+tv.tv_usec/1000;
  if(utc>=1704067200000LL&&utc<=4102444800000LL){
   portENTER_CRITICAL(&clock_mux);wk_clock_init(&utc_clock,UINT64_C(7)*86400000);int ok=wk_clock_sync(&utc_clock,now_ms(),utc);portEXIT_CRITICAL(&clock_mux);
   if(!ok){atomic_store(&time_authoritative,1);printf("WK_M17_SNTP_SYNC authoritative=1\n");}
  }
 }
 m16_input detected;
 if(auto_queue&&xQueueReceive(auto_queue,&detected,0)==pdTRUE){
  uint64_t current_us=(uint64_t)esp_timer_get_time();uint64_t current_ms=current_us/1000;
  uint64_t age=current_us>=detected.queued_us?current_us-detected.queued_us:UINT64_MAX;
   if(demo_network_ready()){
   uint8_t mac[6];struct timeval tv;
   if(esp_efuse_mac_get_default(mac)==ESP_OK&&gettimeofday(&tv,NULL)==0){
    int64_t utc_ms=(int64_t)tv.tv_sec*1000+tv.tv_usec/1000;
    int64_t anchor=m16_time_at(current_ms);
    if(utc_ms<1704067200000LL||utc_ms>4102444800000LL||anchor<0||llabs(utc_ms-anchor)>=5000)continue;
     /* M18 IDs 4..6 are reserved for Chinese; M19 English IDs 4..20 map to 7..23. */
     m18_notice_event event={.word=m19_notice_word(detected.command),
       .utterance_id=detected.native_seq,.monotonic_us=detected.queued_us,
       .time_trusted=1,.utc_ms=utc_ms-(int64_t)(age/1000),
       .native_score_valid=isfinite(detected.probability)&&detected.probability>=0&&detected.probability<=1,
       .native_score=detected.probability};
     m18_notice_decision decision=m18_notice_consider(&live_policy,&event,
       atomic_load(&online),current_us);
     if(decision!=M18_ALLOW){
      printf("WK_M18_LIVE_DROP reason=%u retry=0\n",(unsigned)decision);
     continue;
    }
    wm_work live={.stage=1};static const char hex[]="0123456789abcdef";
    for(unsigned i=0;i<6;i++){live.event_id[i*2]=hex[mac[i]>>4];live.event_id[i*2+1]=hex[mac[i]&15];}
    for(unsigned i=0;i<8;i++){live.event_id[12+i*2]=hex[auto_boot_nonce[i]>>4];live.event_id[13+i*2]=hex[auto_boot_nonce[i]&15];}
    snprintf(live.event_id+28,sizeof(live.event_id)-28,"-%"PRIu64,detected.native_seq);
     if(m18_notice_format(&event,live.text,sizeof(live.text))==0){
      atomic_fetch_add(&auto_attempts,1);
      native n={.deadline=esp_timer_get_time()+8000000};uint8_t nonce[16]={0};
      ta_io io={&n,open_io,write_io,header_io,read_io,complete_io,close_io,now_io};
      ta_result result={.outcome=WM_UNSENT};atomic_store(&auto_transmitting,1);
      (void)ta_send(&live,cfg.chat,NULL,nonce,&io,&result);
      atomic_store(&auto_transmitting,0);
       printf("WK_M18_LIVE_RESULT keyword=%u outcome=%u http=%d message_id_present=%d retry=0 raw_event_persistence=UNVERIFIED\n",
        (unsigned)detected.command,result.outcome,result.http_status,result.message_id!=0);
    }
   }
  }
 }
 if(atomic_exchange(&demo_queued,0)){
  native n={.deadline=esp_timer_get_time()+8000000};uint8_t nonce[16]={0};
  ta_io io={&n,open_io,write_io,header_io,read_io,complete_io,close_io,now_io};
  wm_work demo={.stage=1};ta_result result={.outcome=WM_UNSENT};
  snprintf(demo.text,sizeof(demo.text),"WearableKWS DEMO_ONLY connectivity diagnostic. No HELP event was persisted or ACKed.");
  atomic_store(&demo_transmitting,1);
  (void)ta_send(&demo,cfg.chat,NULL,nonce,&io,&result);
  atomic_store(&demo_transmitting,0);
  printf("WK_M17_DEMO_RESULT outcome=%u http=%d message_id_present=%d retry=0\n",result.outcome,result.http_status,result.message_id!=0);
 }
 if(xQueueReceive(work_queue,&work,pdMS_TO_TICKS(200))==pdTRUE){
  uint64_t began=(uint64_t)esp_timer_get_time();native n={.deadline=esp_timer_get_time()+8000000};uint8_t nonce[16]={0};
  ta_io io={&n,open_io,write_io,header_io,read_io,complete_io,close_io,now_io};completed done={.work=work,.result={.outcome=WM_UNSENT}};
  (void)ta_send(&work.telegram,cfg.chat,NULL,nonce,&io,&done.result);maximum(&http_max,(uint64_t)esp_timer_get_time()-began);
  if(xQueueSend(result_queue,&done,0)!=pdTRUE)atomic_store(&worker_fault,1);
 }
 vTaskDelay(1);
}}
#else
static int send_ready(void){return 0;}
static void network_task(void *arg){(void)arg;vTaskDelete(NULL);}
typedef struct {m16_work work;ta_result result;} completed;
#endif
static void store_task(void *arg){(void)arg;
 while(!m16_configured()&&!atomic_load(&local_storage_mode))vTaskDelay(pdMS_TO_TICKS(100));
 if(!cfg.storage){atomic_store(&storage_state,-2);vTaskDelete(NULL);return;}
 char boot[33],device[13];int rc=m16_nvs_open(boot,device);
 m16_ctx *c=heap_caps_calloc(1,sizeof(*c),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
 int open_rc=rc||!c?0:m16_open(c,boot,"/m16/events","/m16/notify",cfg.cooldown);
 if(rc||!c||open_rc){storage_failure_once(rc?"nvs_open":!c?"alloc":"journal_open",rc?rc:!c?-100:open_rc);atomic_store(&storage_state,-1);printf("WK_M16_STORAGE state=unavailable no_format=1 rc=%d\n",rc?rc:open_rc);vTaskDelete(NULL);return;}
 atomic_store(&storage_state,1);
 for(;;){
  completed done;if(xQueueReceive(result_queue,&done,0)==pdTRUE){int complete_rc=m16_complete(c,&done.work,&done.result,now_ms());if(complete_rc){storage_failure_once("complete",complete_rc);atomic_store(&storage_state,-1);}}
  m16_input input;unsigned batch=0;
  while(batch++<32&&xQueueReceive(input_queue,&input,0)==pdTRUE){unsigned index=0;maximum(&queue_age_max,(uint64_t)esp_timer_get_time()-input.queued_us);
   /* Once persistence has failed, never retry this blocked store in this boot.
    * Count rejected inputs while keeping KWS and Wi-Fi workers independent. */
   if(atomic_load(&storage_state)!=1){atomic_fetch_add(&persist_rejected,1);vTaskDelay(1);continue;}
   int added=m16_accept(c,&input,m16_time_at(input.uptime_us/1000),&index);if(added<0){storage_failure_once("accept",added);atomic_store(&storage_state,-1);atomic_fetch_add(&persist_rejected,1);}else if(!added)atomic_fetch_add(&raw_saved,1);
   vTaskDelay(1);
  }
  atomic_store(&group_count,c->groups);unsigned pending=0,acked=0,unknown=0;for(unsigned i=0;i<c->groups;i++){pending+=c->group[i].state==M16_PENDING;acked+=c->group[i].state==M16_ACKED;unknown+=c->group[i].state==M16_UNKNOWN;}atomic_store(&pending_count,pending);atomic_store(&acked_count,acked);atomic_store(&unknown_count,unknown);
  if(!uxQueueMessagesWaiting(input_queue)&&!atomic_load(&worker_fault)){
   m16_work work;int claimed=m16_claim(c,now_ms(),send_ready(),&work);
   if(claimed==1&&xQueueSend(work_queue,&work,0)!=pdTRUE){ta_result unsent={.outcome=WM_UNSENT};if(m16_complete(c,&work,&unsent,now_ms()))atomic_store(&storage_state,-1);}
  }
  vTaskDelay(pdMS_TO_TICKS(20));
 }
}
int m16_start(void){
 /* Complete the one-shot seed before store/network workers can touch NVS. */
 m17_seed_result seed=m17_test_seed_once();
 printf("WK_M17_SEED state=%s\n",m17_seed_result_name(seed));
 if(!m17_seed_allows_config(seed)){
  /* Keep offline event persistence when NVS remains usable. store_task reports
   * storage_state=-1 if the existing event store cannot be opened safely. */
  cfg.storage=1;cfg.telegram=0;cfg.cooldown=5000;
  wk_clock_init(&utc_clock,UINT64_C(7)*86400000);
  atomic_store(&local_storage_mode,1);
 }
 esp_fill_random(auto_boot_nonce,sizeof(auto_boot_nonce));
 input_queue=xQueueCreate(32,sizeof(m16_input));work_queue=xQueueCreate(1,sizeof(m16_work));result_queue=xQueueCreate(1,sizeof(completed));
 auto_queue=xQueueCreate(4,sizeof(m16_input));
 if(!input_queue||!work_queue||!result_queue)return -1;
 if(xTaskCreatePinnedToCore(store_task,"m16_store",8192,NULL,2,NULL,1)!=pdPASS||xTaskCreatePinnedToCore(network_task,"m16_network",12288,NULL,1,NULL,1)!=pdPASS)return -2;
 #if !M16_LOCAL_ONLY
 if(demo_operator_proof_available()&&xTaskCreatePinnedToCore(demo_console_task,"m17_demo_console",4096,NULL,1,NULL,1)!=pdPASS)
  printf("WK_M17_DEMO_UNAVAILABLE reason=task\n");
 #endif
 /* KWS and the event store remain alive after a seed failure. SoftAP/config
  * activation is suppressed until an explicit, separately reviewed recovery. */
 if(!m17_seed_allows_config(seed))return 0;
 return m17_softap_start();
}
void m16_report(void){
 printf("WK_M16_STATUS configured=%d storage=%d wifi=%d raw_saved=%u notification_groups=%u pending=%u acked=%u unknown=%u event_queue_drop=%u persist_rejected=%u event_queue=%u enqueue_max_us=%u queue_age_max_us=%u flash_commit_max_us=%u https_max_us=%u wifi_connect_attempts=%u network_fault=%d auto_attempts=%u auto_candidate_drop=%u\n",m16_configured(),atomic_load(&storage_state),atomic_load(&online),(unsigned)atomic_load(&raw_saved),(unsigned)atomic_load(&group_count),(unsigned)atomic_load(&pending_count),(unsigned)atomic_load(&acked_count),(unsigned)atomic_load(&unknown_count),(unsigned)atomic_load(&queue_drop),(unsigned)atomic_load(&persist_rejected),input_queue?(unsigned)uxQueueMessagesWaiting(input_queue):0,(unsigned)atomic_load(&enqueue_max),(unsigned)atomic_load(&queue_age_max),(unsigned)atomic_load(&flash_max),(unsigned)atomic_load(&http_max),(unsigned)atomic_load(&wifi_attempts),atomic_load(&worker_fault),(unsigned)atomic_load(&auto_attempts),(unsigned)atomic_load(&auto_candidate_drop));
}
