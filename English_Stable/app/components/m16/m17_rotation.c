#include "m17_rotation.h"
#include <string.h>

int m17_rotation_candidate_valid(const m17_config *old_config,
                                 const m17_config *candidate,
                                 int (*token_valid)(const char *),
                                 int (*chat_valid)(const char *)){
 if(!m17_valid(old_config,token_valid,chat_valid)||
    !m17_valid(candidate,token_valid,chat_valid))return 0;
 /* This operation may change only Telegram identity, never network credentials. */
 return memcmp(old_config->ssid,candidate->ssid,sizeof(old_config->ssid))==0&&
        memcmp(old_config->password,candidate->password,sizeof(old_config->password))==0&&
        old_config->utc_ms==candidate->utc_ms&&
        strcmp(old_config->token,candidate->token)!=0;
}

int m17_rotation_select(int selector_state,unsigned char selected,
                        const m17_config *old_config,const m17_config *candidate,
                        int (*token_valid)(const char *),
                        int (*chat_valid)(const char *)){
 if(!m17_valid(old_config,token_valid,chat_valid))return -1;
 if(selector_state==1)return 0;
 if(selector_state==0&&selected==0)return 0; /* manual rollback marker */
 return selector_state==0&&selected==1&&
        m17_rotation_candidate_valid(old_config,candidate,token_valid,chat_valid)?1:-1;
}

int m17_rotation_stage_once(m17_rotation_io io,const m17_config *old_config,
                            const m17_config *candidate,unsigned free_entries,
                            int (*token_valid)(const char *),
                            int (*chat_valid)(const char *)){
 if(!io.get||!io.put||!m17_rotation_candidate_valid(old_config,candidate,token_valid,chat_valid))
  return M17_ROT_INVALID;
 /* A new blob may span several NVS entries. Leave margin for the selector,
  * boot_seq, quota and existing event store; actual NVS errors still fail closed. */
 if(free_entries<32)return M17_ROT_SPACE_LOW;
 unsigned char selector=0;size_t length=sizeof(selector);
 int found=io.get(io.ctx,"rot_sel",&selector,&length);
 if(found!=1)return found==0?M17_ROT_ALREADY_PRESENT:M17_ROT_STAGE_FAILED;
 m17_config existing={0};length=sizeof(existing);
 found=io.get(io.ctx,"rot_next",&existing,&length);
 if(found!=1){memset(&existing,0,sizeof(existing));return found==0?M17_ROT_ALREADY_PRESENT:M17_ROT_STAGE_FAILED;}
 if(io.put(io.ctx,"rot_next",candidate,sizeof(*candidate)))return M17_ROT_STAGE_UNKNOWN;
 length=sizeof(existing);
 found=io.get(io.ctx,"rot_next",&existing,&length);
 int match=found==0&&length==sizeof(existing)&&memcmp(&existing,candidate,sizeof(existing))==0;
 memset(&existing,0,sizeof(existing));
 if(!match)return M17_ROT_STAGE_UNKNOWN;
 selector=1;
 if(io.put(io.ctx,"rot_sel",&selector,sizeof(selector)))return M17_ROT_SWITCH_UNKNOWN;
 selector=0;length=sizeof(selector);
 found=io.get(io.ctx,"rot_sel",&selector,&length);
 return found==0&&length==1&&selector==1?M17_ROT_OK:M17_ROT_SWITCH_UNKNOWN;
}
