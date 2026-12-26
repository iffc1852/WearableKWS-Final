/* Dormant adapter for an explicitly authorized future credential input path.
 * This file registers no Serial, SoftAP, or automatic switch command. */
#include "m17_rotation.h"
#include "m16.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "mbedtls/platform_util.h"
#include <string.h>

static int get(void *context,const char *key,void *value,size_t *length){
 nvs_handle_t h=*(nvs_handle_t *)context;
 esp_err_t rc=!strcmp(key,"rot_sel")?nvs_get_u8(h,key,value):nvs_get_blob(h,key,value,length);
 if(rc==ESP_ERR_NVS_NOT_FOUND)return 1;
 return rc==ESP_OK?0:-1;
}
static int put(void *context,const char *key,const void *value,size_t length){
 nvs_handle_t h=*(nvs_handle_t *)context;
 esp_err_t rc=!strcmp(key,"rot_sel")&&length==1?nvs_set_u8(h,key,*(const uint8_t *)value):
              nvs_set_blob(h,key,value,length);
 if(rc!=ESP_OK)return -1;
 return nvs_commit(h)==ESP_OK?0:-1;
}

/* No runtime caller exists. A reviewed local input channel must gate this API. */
int m17_rotation_commit_telegram_once(const char *token,const char *chat){
 if(!token||!chat)return M17_ROT_INVALID;
 nvs_stats_t stats;
 if(nvs_flash_init_partition("m17safe")!=ESP_OK||
    nvs_get_stats("m17safe",&stats)!=ESP_OK)return M17_ROT_STAGE_FAILED;
 if(stats.free_entries<32)return M17_ROT_SPACE_LOW;
 nvs_handle_t handle;
 if(nvs_open_from_partition("m17safe","m17cfg_v1",NVS_READWRITE,&handle)!=ESP_OK)
  return M17_ROT_STAGE_FAILED;
 m17_config old={0},candidate={0};size_t length=sizeof(old);
 esp_err_t rc=nvs_get_blob(handle,"active",&old,&length);
 if(rc!=ESP_OK||length!=sizeof(old)||!m17_valid(&old,ta_token_valid,ta_chat_valid)){
  nvs_close(handle);mbedtls_platform_zeroize(&old,sizeof(old));return M17_ROT_INVALID;
 }
 candidate=old;
 size_t token_len=strnlen(token,sizeof(candidate.token));
 size_t chat_len=strnlen(chat,sizeof(candidate.chat));
 int result=M17_ROT_INVALID;
 if(token_len<sizeof(candidate.token)&&chat_len<sizeof(candidate.chat)){
  memset(candidate.token,0,sizeof(candidate.token));
  memset(candidate.chat,0,sizeof(candidate.chat));
  memcpy(candidate.token,token,token_len);
  memcpy(candidate.chat,chat,chat_len);
  candidate.checksum=m17_checksum(&candidate);
  m17_rotation_io io={get,put,&handle};
  result=m17_rotation_stage_once(io,&old,&candidate,stats.free_entries,
                                 ta_token_valid,ta_chat_valid);
 }
 mbedtls_platform_zeroize(&old,sizeof(old));
 mbedtls_platform_zeroize(&candidate,sizeof(candidate));
 nvs_close(handle);
 return result;
}

int m17_rotation_revert_to_active_once(void){
 if(nvs_flash_init_partition("m17safe")!=ESP_OK)return M17_ROT_STAGE_FAILED;
 nvs_handle_t handle;
 if(nvs_open_from_partition("m17safe","m17cfg_v1",NVS_READWRITE,&handle)!=ESP_OK)
  return M17_ROT_STAGE_FAILED;
 m17_config old={0};size_t length=sizeof(old);uint8_t selected=0;
 esp_err_t old_rc=nvs_get_blob(handle,"active",&old,&length);
 esp_err_t sel_rc=nvs_get_u8(handle,"rot_sel",&selected);
 int valid=old_rc==ESP_OK&&length==sizeof(old)&&m17_valid(&old,ta_token_valid,ta_chat_valid);
 mbedtls_platform_zeroize(&old,sizeof(old));
 if(!valid||sel_rc!=ESP_OK||selected!=1){nvs_close(handle);return M17_ROT_INVALID;}
 if(nvs_set_u8(handle,"rot_sel",0)!=ESP_OK||nvs_commit(handle)!=ESP_OK){
  nvs_close(handle);return M17_ROT_SWITCH_UNKNOWN;
 }
 selected=1;sel_rc=nvs_get_u8(handle,"rot_sel",&selected);nvs_close(handle);
 return sel_rc==ESP_OK&&selected==0?M17_ROT_OK:M17_ROT_SWITCH_UNKNOWN;
}
