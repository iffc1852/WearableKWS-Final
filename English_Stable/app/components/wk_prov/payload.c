#include "wk_prov.h"
#include "wk_m10a.h"
#include "cJSON.h"
#include "mbedtls/platform_util.h"
#include <string.h>
static int clean(const char *s,size_t cap){if(!s||strlen(s)>=cap)return 0;for(const unsigned char *p=(const unsigned char*)s;*p;p++)if(*p<32||*p==127)return 0;return 1;}
int wp_payload_apply(unsigned char *plain,size_t n,wp_apply_fn apply,void *context){
 if(!plain||!n||n>WP_MAX||!apply)return -1;int rc=-1;cJSON *root=NULL;const char *end=NULL;
 if(memchr(plain,0,n))goto done;plain[n]=0;
 if(strstr((char*)plain,"\\u0000"))goto done;
 /* Settings schema is flat: nested arrays/objects are forbidden. */
 int string=0,esc=0;unsigned depth=0;for(size_t i=0;i<n;i++){unsigned char c=plain[i];if(string){if(esc)esc=0;else if(c=='\\')esc=1;else if(c=='"')string=0;}else if(c=='"')string=1;else if(c=='{'||c=='['){if(++depth>1)goto done;}else if(c=='}'||c==']'){if(!depth)goto done;depth--;}}
 if(string||depth)goto done;
 root=cJSON_ParseWithLengthOpts((char*)plain,n,&end,0);if(!cJSON_IsObject(root)||(cJSON_GetArraySize(root)<9||cJSON_GetArraySize(root)>12))goto done;while(end<(char*)plain+n&&(*end==' '||*end=='\r'||*end=='\n'||*end=='\t'))end++;if(end!=(char*)plain+n)goto done;
 const char *names[]={"ssid","password","token","chat_id","web_key","telegram","storage","dashboard","sntp","demo_once","utc_ms","cooldown_ms"};cJSON *j[12]={0};
 for(cJSON *a=root->child;a;a=a->next){unsigned k=0;for(;k<12;k++)if(a->string&&!strcmp(a->string,names[k]))break;if(k==12||j[k])goto done;j[k]=a;}
 for(unsigned k=0;k<5;k++)if(!j[k]||!cJSON_IsString(j[k]))goto done;for(unsigned k=5;k<9;k++)if(!j[k]||!cJSON_IsBool(j[k]))goto done;
 if(!clean(j[0]->valuestring,33)||!clean(j[1]->valuestring,64)||!clean(j[2]->valuestring,128)||!clean(j[3]->valuestring,24)||!clean(j[4]->valuestring,97))goto done;
 wp_payload p={j[0]->valuestring,j[1]->valuestring,j[2]->valuestring,j[3]->valuestring,j[4]->valuestring,cJSON_IsTrue(j[5]),cJSON_IsTrue(j[6]),cJSON_IsTrue(j[7]),cJSON_IsTrue(j[8]),j[9]?cJSON_IsTrue(j[9]):0};
 p.utc_ms=-1;p.cooldown_ms=3000;
 if(j[10]){if(!cJSON_IsNumber(j[10])||j[10]->valuedouble<1704067200000.0||j[10]->valuedouble>4102444800000.0||j[10]->valuedouble!=(double)(int64_t)j[10]->valuedouble)goto done;p.utc_ms=(int64_t)j[10]->valuedouble;}
 if(j[11]){if(!cJSON_IsNumber(j[11])||j[11]->valuedouble<100||j[11]->valuedouble>60000||j[11]->valuedouble!=(double)(unsigned)j[11]->valuedouble)goto done;p.cooldown_ms=(unsigned)j[11]->valuedouble;}
 if(p.dashboard||p.demo_once||p.sntp)goto done;
 if(j[9]&&!cJSON_IsBool(j[9]))goto done;if(p.demo_once&&!p.storage)goto done;
 if(p.telegram&&(!*p.ssid||!ta_token_valid(p.token)||!ta_chat_valid(p.chat_id)||!p.storage||p.utc_ms<1704067200000LL))goto done;
 if(!p.telegram&&(*p.token||*p.chat_id))goto done;if(!*p.ssid&&*p.password)goto done;
 if(p.dashboard&&(!*p.ssid||strlen(p.web_key)<16))goto done;if(!p.dashboard&&*p.web_key)goto done;
 rc=apply(context,&p);
 done:
 if(root){if(cJSON_IsString(root)&&root->valuestring)mbedtls_platform_zeroize(root->valuestring,strlen(root->valuestring));for(cJSON *a=root->child;a;a=a->next)if(cJSON_IsString(a)&&a->valuestring)mbedtls_platform_zeroize(a->valuestring,strlen(a->valuestring));cJSON_Delete(root);}
 mbedtls_platform_zeroize(plain,n+1);return rc;
}
