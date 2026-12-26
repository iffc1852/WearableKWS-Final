/* Encrypted application USB provisioning, not RX-only monitoring or ROM.
 * Trusted-PC confirmation + one window/boot; optional physical button is NOT
 * required. No hardware identity attestation or protection from hostile host. */
#include "sdkconfig.h"
#include "wk_prov.h"
#include "wk_window.h"
#include "m16.h"
#include <errno.h>

#include "esp_mac.h"
#include "esp_app_desc.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "bootloader_random.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/platform_util.h"
#include <unistd.h>
#include <fcntl.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
extern int m16_audio_ready(void);
static int entropy(void *v,unsigned char *p,size_t n){(void)v;esp_fill_random(p,n);return 0;}
static int rng(void *v,unsigned char *p,size_t n){return mbedtls_ctr_drbg_random(v,p,n);}
static void hex(char *out,const unsigned char *p,size_t n){static const char h[]="0123456789abcdef";for(size_t i=0;i<n;i++){out[2*i]=h[p[i]>>4];out[2*i+1]=h[p[i]&15];}out[n*2]=0;}
static int unhex(const char *s,unsigned char *out,size_t n){if(!s||strlen(s)!=n*2)return -1;for(size_t i=0;i<n;i++){unsigned a=(unsigned char)s[2*i],b=(unsigned char)s[2*i+1];if(a>='0'&&a<='9')a-='0';else if(a>='a'&&a<='f')a=a-'a'+10;else return -1;if(b>='0'&&b<='9')b-='0';else if(b>='a'&&b<='f')b=b-'a'+10;else return -1;out[i]=(unsigned char)((a<<4)|b);}return 0;}
static int apply(void *v,const wp_payload *p){(void)v;m16_settings cfg={.ssid=p->ssid,.password=p->password,.token=p->token,.chat=p->chat_id,.cooldown_ms=p->cooldown_ms,.storage=p->storage,.telegram=p->telegram,.utc_ms=p->utc_ms};return m16_configure(&cfg);}

static int open_session(wp_session *s,mbedtls_ctr_drbg_context *d,uint64_t now,const unsigned char *mac,const unsigned char *fw){
 wp_close(s);mbedtls_ctr_drbg_free(d);mbedtls_ctr_drbg_init(d);bootloader_random_enable();int rc=mbedtls_ctr_drbg_seed(d,entropy,NULL,(const unsigned char*)"WKWS-USB-PROV1",14);bootloader_random_disable();
 if(!rc)rc=wp_begin(s,now,1,1);if(rc)return rc;
 unsigned char sid[16],pub[32];char a[33],b[65],c[13],e[65];wp_public(s,sid,pub);hex(a,sid,16);hex(b,pub,32);hex(c,mac,6);hex(e,fw,32);printf("\nWKPROV1 CHALLENGE %s %s %s %s\n",a,b,c,e);return 0;
}
static void task(void *unused){(void)unused;
 mbedtls_ctr_drbg_context drbg;mbedtls_ctr_drbg_init(&drbg);unsigned char mac[6];esp_efuse_mac_get_default(mac);const unsigned char *fw=esp_app_get_description()->app_elf_sha256;
 wp_session *s=wp_new(mac,fw,rng,&drbg);char *line=calloc(1,2300);unsigned char *plain=calloc(1,WP_MAX+1),*cipher=calloc(1,WP_MAX);
 if(!s||!line||!plain||!cipher){printf("\nWKPROV1 UNAVAILABLE memory\n");goto done;}
 int flags=fcntl(STDIN_FILENO,F_GETFL);if(flags<0||fcntl(STDIN_FILENO,F_SETFL,flags|O_NONBLOCK)<0){printf("\nWKPROV1 UNAVAILABLE console\n");goto done;}
 gpio_config_t pin={.pin_bit_mask=1ULL<<GPIO_NUM_0,.mode=GPIO_MODE_INPUT,.pull_up_en=GPIO_PULLUP_ENABLE};if(gpio_config(&pin)!=ESP_OK){printf("\nWKPROV1 UNAVAILABLE button\n");goto done;}
 printf("\nWKPROV1 LOCKED trusted_host_not_human_attestation ram_only=1\n");size_t used=0;uint64_t held=0,ready_at=0;int latched=0,discard=0,computer=0;wc_window window={0};
 while(1){uint64_t now=(uint64_t)esp_timer_get_time()/1000;
  if(!gpio_get_level(GPIO_NUM_0)){if(!held)held=now;if(!latched&&now-held>=2000&&m16_audio_ready()){
   latched=1;computer=0;window.consumed=1;wc_finish(&window);if(open_session(s,&drbg,now,mac,fw))printf("\nWKPROV1 REJECT\n");
  }}else {held=0;latched=0;}
  if(!m16_audio_ready()){wp_close(s);wc_finish(&window);}if(computer&&!wc_active(&window,now))wp_close(s);(void)wp_active(s,now);
#if 1
  if(!window.consumed&&m16_audio_ready()&&now>=ready_at){printf("\nWKPROV1 READY computer_once_per_boot physical_optional\n");ready_at=now+5000;}
#endif
  unsigned char input[128];int n=(int)read(STDIN_FILENO,input,sizeof(input));if(n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK){printf("\nWKPROV1 STOP console\n");goto done;}
  for(int i=0;i<n;i++){
   if(input[i]=='\n'){
    if(!discard&&used){line[used]=0;if(used&&line[used-1]=='\r')line[--used]=0;
#if 1
     if(!strncmp(line,"WKPROV1 OPEN ",13)){
      unsigned char nonce[16];if(wc_open(&window,now,m16_audio_ready())||strlen(line)!=45||unhex(line+13,nonce,16)){wc_finish(&window);printf("\nWKPROV1 REJECT\n");}
      else {computer=1;printf("\nWKPROV1 OPENED %s\n",line+13);if(open_session(s,&drbg,now,mac,fw)){wc_finish(&window);printf("\nWKPROV1 REJECT\n");}}
     }else
#endif
     if(!strncmp(line,"WKPROV1 APPLY ",14)&&wp_active(s,now)&&m16_audio_ready()){
      char *save=NULL,*parts[8];unsigned count=0;for(char *p=strtok_r(line," ",&save);p&&count<8;p=strtok_r(NULL," ",&save))parts[count++]=p;
      unsigned char sid[16],peer[32],iv[12],tag[16],ack[32];int ok=count==7;size_t bytes=ok?strlen(parts[5])/2:0;
      if(ok)ok=bytes&&bytes<=WP_MAX&&strlen(parts[5])==bytes*2&&!unhex(parts[2],sid,16)&&!unhex(parts[3],peer,32)&&!unhex(parts[4],iv,12)&&!unhex(parts[5],cipher,bytes)&&!unhex(parts[6],tag,16);
      if(ok&&!wp_decrypt(s,now,sid,peer,iv,cipher,bytes,tag,plain,WP_MAX+1)){
       wc_finish(&window);int accepted=wp_payload_apply(plain,bytes,apply,NULL)==0;
       if(!wp_ack(s,accepted,ack)){char h[65];hex(h,ack,32);printf("\nWKPROV1 ACK %d %s\n",accepted,h);}else printf("\nWKPROV1 REJECT\n");
       if(accepted)goto done;
      }else {wc_finish(&window);wp_close(s);printf("\nWKPROV1 REJECT\n");}
     }
    }
    mbedtls_platform_zeroize(line,2300);mbedtls_platform_zeroize(cipher,WP_MAX);used=0;discard=0;
   }else if(!discard){if(used>=2298){discard=1;wc_finish(&window);wp_close(s);}else line[used++]=(char)input[i];}
  }
  mbedtls_platform_zeroize(input,sizeof(input));vTaskDelay(pdMS_TO_TICKS(20));
 }
 done:
 wp_free(s);mbedtls_ctr_drbg_free(&drbg);if(line){mbedtls_platform_zeroize(line,2300);free(line);}if(plain){mbedtls_platform_zeroize(plain,WP_MAX+1);free(plain);}if(cipher){mbedtls_platform_zeroize(cipher,WP_MAX);free(cipher);}vTaskDelete(NULL);
}
int m16_provision_start(void){return xTaskCreatePinnedToCore(task,"m10b_usb",12288,NULL,1,NULL,1)==pdPASS?0:-1;}
