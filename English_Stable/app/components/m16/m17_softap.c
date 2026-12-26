/* M17 candidate: ESP-IDF Security 1 SoftAP provisioning. No USB OPEN dependency.
 * Pairing PoP must be provisioned per device into m17pair/pop; absent PoP fails closed. */
#include "m16.h"
#include "m17_policy.h"
#include "m17_rotation.h"
#include "wk_m10a.h"
#include "wifi_provisioning/manager.h"
#include "wifi_provisioning/scheme_softap.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "cJSON.h"
#include "mbedtls/platform_util.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <inttypes.h>
#include <stdatomic.h>

static struct {char token[128],chat[24];int64_t utc_ms;bool ready;} stage;
static _Atomic bool got_ip;
static SemaphoreHandle_t guard;
static int load(m17_config *c){
 nvs_handle_t h;
 if(nvs_open_from_partition("m17safe","m17cfg_v1",NVS_READONLY,&h)!=ESP_OK)return -1;
 uint8_t selected=0;
 esp_err_t selection=nvs_get_u8(h,"rot_sel",&selected);
 if(selection!=ESP_OK&&selection!=ESP_ERR_NVS_NOT_FOUND){nvs_close(h);return -1;}
 m17_config old={0},next={0};size_t n=sizeof(old);
 esp_err_t read=nvs_get_blob(h,"active",&old,&n);
 if(read!=ESP_OK||n!=sizeof(old)){
  nvs_close(h);mbedtls_platform_zeroize(&old,sizeof(old));
  return selection==ESP_ERR_NVS_NOT_FOUND&&read==ESP_ERR_NVS_NOT_FOUND?0:-1;
 }
 if(selection==ESP_OK&&selected==1){
  n=sizeof(next);read=nvs_get_blob(h,"rot_next",&next,&n);
  if(read!=ESP_OK||n!=sizeof(next)){
   nvs_close(h);mbedtls_platform_zeroize(&old,sizeof(old));mbedtls_platform_zeroize(&next,sizeof(next));return -1;
  }
 }
 int chosen=m17_rotation_select(selection==ESP_OK?0:1,selected,&old,&next,
                                ta_token_valid,ta_chat_valid);
 if(chosen>=0)*c=chosen?next:old;
 nvs_close(h);
 mbedtls_platform_zeroize(&old,sizeof(old));mbedtls_platform_zeroize(&next,sizeof(next));
 /* A selected but damaged candidate is never silently rolled back. */
 return chosen<0?-1:1;
}
static int save(const m17_config *c){
 nvs_handle_t h;
 if(nvs_open_from_partition("m17safe","m17cfg_v1",NVS_READWRITE,&h)!=ESP_OK)return -1;
 size_t n=0;esp_err_t prior=nvs_get_blob(h,"active",NULL,&n);
 if(prior!=ESP_ERR_NVS_NOT_FOUND){nvs_close(h);return -2;} /* never overwrite */
 esp_err_t rc=nvs_set_blob(h,"active",c,sizeof(*c));
 if(rc==ESP_OK)rc=nvs_commit(h);
 nvs_close(h);return rc==ESP_OK?0:-3;
}
static void net_event(void *ctx,esp_event_base_t base,int32_t id,void *data){
 (void)ctx;(void)data;
 if(base==WIFI_EVENT&&id==WIFI_EVENT_STA_DISCONNECTED){
  atomic_store(&got_ip,false);
 }
 if(base==IP_EVENT&&id==IP_EVENT_STA_GOT_IP){
  atomic_store(&got_ip,true);
 }
}
static esp_err_t secret_endpoint(uint32_t sid,const uint8_t *in,ssize_t len,uint8_t **out,ssize_t *outlen,void *ctx){
 (void)sid;(void)ctx;
 if(!guard||!in||len<=0||len>240||memchr(in,0,(size_t)len))return ESP_ERR_INVALID_ARG;
 cJSON *j=cJSON_ParseWithLength((const char *)in,(size_t)len);
 if(!j)return ESP_ERR_INVALID_ARG;
 cJSON *token=cJSON_GetObjectItemCaseSensitive(j,"token");
 cJSON *chat=cJSON_GetObjectItemCaseSensitive(j,"chat_id");
 cJSON *utc=cJSON_GetObjectItemCaseSensitive(j,"utc_ms");
 int good=cJSON_IsObject(j)&&cJSON_GetArraySize(j)==3&&cJSON_IsString(token)&&cJSON_IsString(chat)&&
 cJSON_IsNumber(utc)&&utc->valuedouble>=1704067200000.&&utc->valuedouble<=4102444800000.&&
 utc->valuedouble==(double)(int64_t)utc->valuedouble&&
 ta_token_valid(token->valuestring)&&ta_chat_valid(chat->valuestring);
 if(good&&xSemaphoreTake(guard,pdMS_TO_TICKS(100))==pdTRUE){
  if(stage.ready){good=0;}else{
   snprintf(stage.token,sizeof(stage.token),"%s",token->valuestring);
   snprintf(stage.chat,sizeof(stage.chat),"%s",chat->valuestring);
   stage.utc_ms=(int64_t)utc->valuedouble;stage.ready=true;
  }
  xSemaphoreGive(guard);
 }else good=0;
 if(cJSON_IsString(token)&&token->valuestring)mbedtls_platform_zeroize(token->valuestring,strlen(token->valuestring));
 if(cJSON_IsString(chat)&&chat->valuestring)mbedtls_platform_zeroize(chat->valuestring,strlen(chat->valuestring));
 cJSON_Delete(j);
 if(!good)return ESP_ERR_INVALID_ARG;
 *out=(uint8_t *)strdup("STAGED");if(!*out)return ESP_ERR_NO_MEM;
 *outlen=6;return ESP_OK;
}
static void worker(void *arg){
 (void)arg;
 m17_config config={0};
 char pop[33]={0};size_t pop_len=sizeof(pop);
 esp_netif_t *sta=NULL,*ap=NULL;
 bool netif_ready=false,loop_ready=false,wifi_ready=false,event_ready=false,mgr_ready=false,keep_wifi=false;
 esp_err_t rc=nvs_flash_init_partition("m17safe");
 if(rc!=ESP_OK){printf("WK_M17_STOP nvs_init=%d\n",rc);goto done;}
 int loaded=load(&config);
 if(loaded<0){printf("WK_M17_STOP config_rotation_invalid no_rollback=1\n");goto done;}
 if(loaded==1){
  m16_settings s={.ssid=config.ssid,.password=config.password,.token=config.token,.chat=config.chat,
   .cooldown_ms=5000,.storage=1,.telegram=1,.utc_ms=config.utc_ms};
  int applied=m16_configure(&s);
  printf("WK_M17_RESTORE configured=%d\n",applied==0);
  goto done;
 }
 /* A malformed existing blob is never silently replaced. */
 nvs_handle_t h;
 if(nvs_open_from_partition("m17safe","m17cfg_v1",NVS_READONLY,&h)==ESP_OK){
  size_t n=0;esp_err_t prior=nvs_get_blob(h,"active",NULL,&n);nvs_close(h);
  if(prior!=ESP_ERR_NVS_NOT_FOUND){printf("WK_M17_STOP invalid_existing_config\n");goto done;}
 }
 if(nvs_open_from_partition("m17safe","m17pair",NVS_READONLY,&h)!=ESP_OK){printf("WK_M17_STOP pop_missing\n");goto done;}
 rc=nvs_get_str(h,"pop",pop,&pop_len);nvs_close(h);
 if(rc!=ESP_OK||pop_len<17||pop_len>33){printf("WK_M17_STOP pop_invalid\n");goto done;}
 for(unsigned i=0;i<300&&!m16_audio_ready();i++)vTaskDelay(pdMS_TO_TICKS(100));
 if(!m16_audio_ready()){printf("WK_M17_STOP audio_not_ready\n");goto done;}
 guard=xSemaphoreCreateMutex();if(!guard)goto done;
 if(esp_netif_init()!=ESP_OK)goto done;netif_ready=true;
 if(esp_event_loop_create_default()!=ESP_OK)goto done;loop_ready=true;
 sta=esp_netif_create_default_wifi_sta();
 ap=esp_netif_create_default_wifi_ap();
 if(!sta||!ap)goto done;
 wifi_init_config_t wi=WIFI_INIT_CONFIG_DEFAULT();wi.nvs_enable=0;
 if(esp_wifi_init(&wi)!=ESP_OK)goto done;wifi_ready=true;
 if(esp_wifi_set_storage(WIFI_STORAGE_RAM)!=ESP_OK)goto done;
 if(esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,net_event,NULL)!=ESP_OK)goto done;
 if(esp_event_handler_register(WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,net_event,NULL)!=ESP_OK){
  esp_event_handler_unregister(IP_EVENT,IP_EVENT_STA_GOT_IP,net_event);goto done;
 }
 event_ready=true;
 wifi_prov_mgr_config_t mgr={.scheme=wifi_prov_scheme_softap,.scheme_event_handler=WIFI_PROV_EVENT_HANDLER_NONE};
 if(wifi_prov_mgr_init(mgr)!=ESP_OK)goto done;mgr_ready=true;
 if(wifi_prov_mgr_endpoint_create("m17-secret")!=ESP_OK||wifi_prov_mgr_disable_auto_stop(1000)!=ESP_OK)goto stop;
 unsigned char mac[6];if(esp_efuse_mac_get_default(mac)!=ESP_OK)goto stop;
 char name[20];snprintf(name,sizeof(name),"WKWS_%02X%02X%02X",mac[3],mac[4],mac[5]);
 rc=wifi_prov_mgr_start_provisioning(WIFI_PROV_SECURITY_1,pop,name,NULL);
 mbedtls_platform_zeroize(pop,sizeof(pop));
 if(rc!=ESP_OK)goto stop;
 if(wifi_prov_mgr_endpoint_register("m17-secret",secret_endpoint,NULL)!=ESP_OK)goto stop;
 printf("WK_M17_SOFTAP active=1 security=1 timeout_ms=%u\n",M17_DEADLINE_MS);
 uint64_t began=(uint64_t)esp_timer_get_time()/1000;
 uint64_t next_sta_attempt=began;
 while((uint64_t)esp_timer_get_time()/1000-began<M17_DEADLINE_MS){
  bool ready;
  xSemaphoreTake(guard,portMAX_DELAY);ready=stage.ready;xSemaphoreGive(guard);
  /* One-phone setup: after sending hotspot credentials, the phone must leave
   * SoftAP and enable its hotspot. Keep trying STA within the finite window. */
  uint64_t now=(uint64_t)esp_timer_get_time()/1000;
  if(ready&&!atomic_load(&got_ip)&&now>=next_sta_attempt){
   wifi_config_t pending={0};
   if(esp_wifi_get_config(WIFI_IF_STA,&pending)==ESP_OK&&pending.sta.ssid[0])
    (void)esp_wifi_connect();
   mbedtls_platform_zeroize(&pending,sizeof(pending));
   next_sta_attempt=now+10000;
  }
  if(m17_should_commit(ready,atomic_load(&got_ip),(uint64_t)esp_timer_get_time()/1000-began)){
   wifi_config_t w={0};
   if(esp_wifi_get_config(WIFI_IF_STA,&w)!=ESP_OK)break;
   size_t sl=strnlen((char *)w.sta.ssid,sizeof(w.sta.ssid));
   size_t pl=strnlen((char *)w.sta.password,sizeof(w.sta.password));
   if(!sl||sl>32||pl>63){mbedtls_platform_zeroize(&w,sizeof(w));break;}
   config.magic=M17_MAGIC;memcpy(config.ssid,w.sta.ssid,sl);memcpy(config.password,w.sta.password,pl);
   mbedtls_platform_zeroize(&w,sizeof(w));
   xSemaphoreTake(guard,portMAX_DELAY);
   memcpy(config.token,stage.token,sizeof(config.token));memcpy(config.chat,stage.chat,sizeof(config.chat));
   config.utc_ms=stage.utc_ms;xSemaphoreGive(guard);
   config.checksum=m17_checksum(&config);
   m16_settings s={.ssid=config.ssid,.password=config.password,.token=config.token,.chat=config.chat,
     .cooldown_ms=5000,.storage=1,.telegram=1,.utc_ms=config.utc_ms};
   if(m17_valid(&config,ta_token_valid,ta_chat_valid)&&m16_settings_valid(&s)==0&&save(&config)==0){
    wifi_prov_mgr_stop_provisioning();wifi_prov_mgr_wait();wifi_prov_mgr_deinit();
    mgr_ready=false;
    m16_wifi_adopt(); /* Set handoff before m16_configure publishes configured. */
    keep_wifi=m16_configure(&s)==0;
    printf("WK_M17_COMMIT configured=%d\n",keep_wifi);
    if(ap){esp_netif_destroy_default_wifi(ap);ap=NULL;}
    goto done;
   }
   printf("WK_M17_STOP commit_failed\n");break;
  }
  vTaskDelay(pdMS_TO_TICKS(100));
 }
 stop:
 printf("WK_M17_SOFTAP active=0 committed=0\n");
 done:
 if(mgr_ready){wifi_prov_mgr_stop_provisioning();wifi_prov_mgr_wait();wifi_prov_mgr_deinit();}
 if(event_ready){esp_event_handler_unregister(IP_EVENT,IP_EVENT_STA_GOT_IP,net_event);esp_event_handler_unregister(WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,net_event);}
 if(!keep_wifi){
  if(wifi_ready){(void)esp_wifi_stop();(void)esp_wifi_deinit();}
  if(ap)esp_netif_destroy_default_wifi(ap);
  if(sta)esp_netif_destroy_default_wifi(sta);
  if(loop_ready)(void)esp_event_loop_delete_default();
  (void)netif_ready;
 }
 mbedtls_platform_zeroize(&config,sizeof(config));
 mbedtls_platform_zeroize(pop,sizeof(pop));
 if(guard){xSemaphoreTake(guard,portMAX_DELAY);mbedtls_platform_zeroize(&stage,sizeof(stage));xSemaphoreGive(guard);vSemaphoreDelete(guard);guard=NULL;}
 vTaskDelete(NULL);
}
int m17_softap_start(void){
 return xTaskCreatePinnedToCore(worker,"m17_softap",8192,NULL,1,NULL,1)==pdPASS?0:-1;
}
