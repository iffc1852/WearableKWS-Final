/* One-shot development credential seed. No raw flash erase or partition rewrite.
 * The checked-in synthetic target MAC does not match the designated board. */
#include "m17_policy.h"
#ifndef M17_RUNTIME_NO_SEED
#define M17_RUNTIME_NO_SEED 0
#endif
#if M17_RUNTIME_NO_SEED
m17_seed_result m17_test_seed_once(void){return M17_SEED_NOT_TARGET;}
#else
#ifndef M17_SEED_HEADER
#define M17_SEED_HEADER "m17_test_seed_local.h"
#endif
#include M17_SEED_HEADER
#include "m16.h"
#include "m16_blob.h"
#include "wk_m10a.h"
#include "esp_partition.h"
#include "esp_mac.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "mbedtls/platform_util.h"
#include "esp_heap_caps.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

/* The attempt marker is committed BEFORE active. An interrupted commit never
 * causes an automatic second seed attempt on a later boot. */
m17_seed_result m17_test_seed_once(void){
 static const uint8_t expected[6]=M17_SEED_TARGET_MAC;
 uint8_t actual[6];
 if(esp_efuse_mac_get_default(actual)!=ESP_OK)return M17_SEED_BLOCKED_NO_RETRY;
 if(memcmp(actual,expected,6))return M17_SEED_NOT_TARGET;
 const esp_partition_t *p=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_NVS,"m17safe");
 if(!p||p->address!=0x610000||p->size!=0x10000)return M17_SEED_NVS_UNAVAILABLE;
 /* nvs_flash_init_partition has no erase-on-error fallback. */
 if(nvs_flash_init_partition("m17safe")!=ESP_OK)return M17_SEED_NVS_UNAVAILABLE;
 nvs_stats_t stats;
 if(nvs_get_stats("m17safe",&stats)!=ESP_OK||stats.free_entries<64)return M17_SEED_NVS_UNAVAILABLE;
 nvs_handle_t h;
 if(nvs_open_from_partition("m17safe","m17cfg_v1",NVS_READWRITE,&h)!=ESP_OK)return M17_SEED_NVS_UNAVAILABLE;
 size_t existing=0;esp_err_t prior=nvs_get_blob(h,"active",NULL,&existing);
 if(prior==ESP_OK){
  m17_config old={0};size_t n=sizeof(old);
  esp_err_t read=nvs_get_blob(h,"active",&old,&n);nvs_close(h);
  int valid=read==ESP_OK&&n==sizeof(old)&&m17_valid(&old,ta_token_valid,ta_chat_valid);
  mbedtls_platform_zeroize(&old,sizeof(old));
  return valid?M17_SEED_EXISTING_VALID:M17_SEED_CONFIG_INVALID;
 }
 if(prior!=ESP_ERR_NVS_NOT_FOUND){nvs_close(h);return M17_SEED_CONFIG_INVALID;}
 uint8_t attempt=0;prior=nvs_get_u8(h,"seed_try",&attempt);
 if(prior!=ESP_ERR_NVS_NOT_FOUND){nvs_close(h);return M17_SEED_BLOCKED_NO_RETRY;}
 /* Inspect existing event keys; unexpected NVS errors fail closed. */
 nvs_handle_t ev;
 esp_err_t ev_open=nvs_open_from_partition("m17safe","m16evt_v1",NVS_READONLY,&ev);
 if(ev_open==ESP_OK){
  const char *keys[]={"raw_v1","notify_v1"};
  uint64_t boot_seq=0;
  esp_err_t sequence=nvs_get_u64(ev,"boot_seq",&boot_seq);
  if(sequence!=ESP_OK&&sequence!=ESP_ERR_NVS_NOT_FOUND){nvs_close(ev);nvs_close(h);return M17_SEED_EVENT_STORE_UNAVAILABLE;}
  for(int i=0;i<2;i++){
   size_t n=0;esp_err_t rc=nvs_get_blob(ev,keys[i],NULL,&n);
   if(rc!=ESP_OK&&rc!=ESP_ERR_NVS_NOT_FOUND){nvs_close(ev);nvs_close(h);return M17_SEED_EVENT_STORE_UNAVAILABLE;}
   if(rc==ESP_OK){
    if(n<16||n>8208){nvs_close(ev);nvs_close(h);return M17_SEED_EVENT_STORE_UNAVAILABLE;}
    size_t capacity=n;
    unsigned char *raw=heap_caps_malloc(capacity,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    unsigned char *unpacked=heap_caps_malloc(8192,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!raw||!unpacked){free(raw);free(unpacked);nvs_close(ev);nvs_close(h);return M17_SEED_EVENT_STORE_UNAVAILABLE;}
    size_t used=0;rc=nvs_get_blob(ev,keys[i],raw,&n);
    int valid=rc==ESP_OK&&m16_blob_unpack(raw,n,unpacked,8192,&used)==0;
    mbedtls_platform_zeroize(raw,capacity);mbedtls_platform_zeroize(unpacked,8192);
    free(raw);free(unpacked);
    if(!valid){nvs_close(ev);nvs_close(h);return M17_SEED_EVENT_STORE_UNAVAILABLE;}
   }
  }
  nvs_close(ev);
 }else if(ev_open!=ESP_ERR_NVS_NOT_FOUND){nvs_close(h);return M17_SEED_EVENT_STORE_UNAVAILABLE;}
 m17_config c={0};
 c.magic=M17_MAGIC;
 if(strlen(M17_SEED_SSID)>=sizeof(c.ssid)||strlen(M17_SEED_PASSWORD)>=sizeof(c.password)||
    strlen(M17_SEED_TOKEN)>=sizeof(c.token)||strlen(M17_SEED_CHAT)>=sizeof(c.chat)){
  nvs_close(h);return M17_SEED_CONFIG_INVALID;
 }
 memcpy(c.ssid,M17_SEED_SSID,sizeof(M17_SEED_SSID));
 memcpy(c.password,M17_SEED_PASSWORD,sizeof(M17_SEED_PASSWORD));
 memcpy(c.token,M17_SEED_TOKEN,sizeof(M17_SEED_TOKEN));
 memcpy(c.chat,M17_SEED_CHAT,sizeof(M17_SEED_CHAT));
 c.utc_ms=M17_SEED_UTC_MS;c.checksum=m17_checksum(&c);
 m16_settings s={.ssid=c.ssid,.password=c.password,.token=c.token,.chat=c.chat,
   .cooldown_ms=5000,.storage=1,.telegram=1,.utc_ms=c.utc_ms};
 if(!m17_valid(&c,ta_token_valid,ta_chat_valid)||m16_settings_valid(&s)!=0){
  mbedtls_platform_zeroize(&c,sizeof(c));nvs_close(h);return M17_SEED_CONFIG_INVALID;
 }
 esp_err_t rc=nvs_set_u8(h,"seed_try",1);
 if(rc==ESP_OK)rc=nvs_commit(h);
 if(rc!=ESP_OK){mbedtls_platform_zeroize(&c,sizeof(c));nvs_close(h);return M17_SEED_BLOCKED_NO_RETRY;}
 rc=nvs_set_blob(h,"active",&c,sizeof(c));
 if(rc==ESP_OK)rc=nvs_commit(h);
 mbedtls_platform_zeroize(&c,sizeof(c));nvs_close(h);
 if(rc!=ESP_OK)return M17_SEED_BLOCKED_NO_RETRY;
 if(nvs_open_from_partition("m17safe","m17cfg_v1",NVS_READONLY,&h)!=ESP_OK)return M17_SEED_BLOCKED_NO_RETRY;
 size_t n=sizeof(c);rc=nvs_get_blob(h,"active",&c,&n);nvs_close(h);
 int valid=rc==ESP_OK&&n==sizeof(c)&&m17_valid(&c,ta_token_valid,ta_chat_valid);
 mbedtls_platform_zeroize(&c,sizeof(c));
 return valid?M17_SEED_COMMITTED_VERIFIED:M17_SEED_BLOCKED_NO_RETRY;
}
#endif
