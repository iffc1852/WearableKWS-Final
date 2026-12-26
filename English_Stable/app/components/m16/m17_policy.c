#include "m17_policy.h"
#include <string.h>
uint32_t m17_checksum(const m17_config *c){
 const unsigned char *p=(const unsigned char *)&c->ssid;
 uint32_t h=2166136261u;
 for(size_t i=0;i<sizeof(*c)-offsetof(m17_config,ssid);i++)h=(h^p[i])*16777619u;
 return h;
}
int m17_valid(const m17_config *c,int (*token_valid)(const char *),int (*chat_valid)(const char *)){
 return c&&token_valid&&chat_valid&&c->magic==M17_MAGIC&&c->checksum==m17_checksum(c)&&
 memchr(c->ssid,0,sizeof(c->ssid))&&memchr(c->password,0,sizeof(c->password))&&
 memchr(c->token,0,sizeof(c->token))&&memchr(c->chat,0,sizeof(c->chat))&&
 c->ssid[0]&&token_valid(c->token)&&chat_valid(c->chat)&&
 c->utc_ms>=1704067200000LL&&c->utc_ms<=4102444800000LL;
}
int m17_should_commit(int secret_ready,int got_ip,uint64_t elapsed_ms){
 return secret_ready&&got_ip&&elapsed_ms<M17_DEADLINE_MS;
}
bool m17_seed_allows_config(m17_seed_result result){
 return result==M17_SEED_NOT_TARGET||result==M17_SEED_EXISTING_VALID||
        result==M17_SEED_COMMITTED_VERIFIED;
}
const char *m17_seed_result_name(m17_seed_result result){
 switch(result){
  case M17_SEED_NOT_TARGET:return "SEED_DISABLED_OR_NOT_TARGET";
  case M17_SEED_EXISTING_VALID:return "EXISTING_CONFIG_VALID";
  case M17_SEED_COMMITTED_VERIFIED:return "SEED_COMMITTED_VERIFIED";
  case M17_SEED_BLOCKED_NO_RETRY:return "SEED_BLOCKED_NO_RETRY";
  case M17_SEED_CONFIG_INVALID:return "CONFIG_INVALID";
  case M17_SEED_NVS_UNAVAILABLE:return "NVS_UNAVAILABLE";
  case M17_SEED_EVENT_STORE_UNAVAILABLE:return "EVENT_STORE_UNAVAILABLE";
  default:return "UNKNOWN";
 }
}
