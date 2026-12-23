/* M10 RAM VFS adapter, now durable at fsync via bounded NVS blobs.
 * No partition format, erase API, legacy data migration or secret storage. */
#include "m16.h"
#include "m16_blob.h"
#include "esp_vfs.h"
#include "esp_heap_caps.h"
#include "esp_partition.h"
#include "esp_mac.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_timer.h"
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <stdio.h>
#include <sys/stat.h>
#include <inttypes.h>
static unsigned char *data[2],*scratch;static size_t lengths[2];static int exists[2],blocked;
/* Existing raw_v1 can be 4088 bytes after 46 retained events. Keep the
 * format and key; allow bounded growth without discarding pending history. */
static nvs_handle_t handle;static const size_t limits[2]={8192,6144};
static const size_t blob_capacity=8208;
static int first_nvs_write_failure;
static int capacity_logged;
static const char *keys[2]={"raw_v1","notify_v1"};
static struct {int used,file;size_t pos;} fd[8];
static int which(const char *p){return !strcmp(p,"/events")?0:!strcmp(p,"/notify")?1:-1;}
static int ropen(const char *p,int flags,int mode){(void)mode;int i=which(p);if(i<0){errno=ENOENT;return -1;}if(!exists[i]&&!(flags&O_CREAT)){errno=ENOENT;return -1;}
 if(flags&O_TRUNC){errno=EPERM;return -1;}for(int k=0;k<8;k++)if(!fd[k].used){exists[i]=1;fd[k].used=1;fd[k].file=i;fd[k].pos=flags&O_APPEND?lengths[i]:0;return k;}errno=EMFILE;return -1;}
static int rclose(int k){if(k<0||k>=8||!fd[k].used){errno=EBADF;return -1;}fd[k].used=0;return 0;}
static ssize_t rread(int k,void *p,size_t n){if(k<0||k>=8||!fd[k].used){errno=EBADF;return -1;}int i=fd[k].file;if(fd[k].pos>=lengths[i])return 0;if(n>lengths[i]-fd[k].pos)n=lengths[i]-fd[k].pos;memcpy(p,data[i]+fd[k].pos,n);fd[k].pos+=n;return (ssize_t)n;}
static ssize_t rwrite(int k,const void *p,size_t n){if(k<0||k>=8||!fd[k].used){errno=EBADF;return -1;}int i=fd[k].file;if(blocked||fd[k].pos>limits[i]||n>limits[i]-fd[k].pos){
 if(!capacity_logged++)printf("WK_M17_STORAGE_FULL file=%d committed_length=%u limit=%u no_erase=1\n",i,(unsigned)lengths[i],(unsigned)limits[i]);
 errno=ENOSPC;return -1;}memcpy(data[i]+fd[k].pos,p,n);fd[k].pos+=n;if(lengths[i]<fd[k].pos)lengths[i]=fd[k].pos;return (ssize_t)n;}
static off_t rseek(int k,off_t off,int whence){if(k<0||k>=8||!fd[k].used){errno=EBADF;return -1;}int i=fd[k].file;off_t at=whence==SEEK_SET?off:whence==SEEK_CUR?(off_t)fd[k].pos+off:whence==SEEK_END?(off_t)lengths[i]+off:-1;if(at<0||at>(off_t)limits[i]){errno=EINVAL;return -1;}fd[k].pos=(size_t)at;return at;}
static int rsync(int k){if(k<0||k>=8||!fd[k].used||blocked){errno=EIO;return -1;}int i=fd[k].file;size_t n=0;int64_t began=esp_timer_get_time();
 int pack_rc=m16_blob_pack(data[i],lengths[i],scratch,blob_capacity,&n);
 esp_err_t set_rc=pack_rc?ESP_FAIL:nvs_set_blob(handle,keys[i],scratch,n);
 esp_err_t commit_rc=(pack_rc||set_rc!=ESP_OK)?ESP_FAIL:nvs_commit(handle);
 if(pack_rc||set_rc!=ESP_OK||commit_rc!=ESP_OK){
  if(!first_nvs_write_failure++){printf("WK_M17_NVS_WRITE_FIRST_FAILURE stage=%s code=%d file=%d length=%u no_erase=1\n",pack_rc?"pack":set_rc!=ESP_OK?"set_blob":"commit",(int)(pack_rc?pack_rc:set_rc!=ESP_OK?set_rc:commit_rc),i,(unsigned)lengths[i]);}
  blocked=1;errno=EIO;return -1;
 }
 extern void m16_flash_metric(uint32_t);m16_flash_metric((uint32_t)(esp_timer_get_time()-began));return 0;}
static int rstat(const char *p,struct stat *s){int i=which(p);if(i<0||!exists[i]){errno=ENOENT;return -1;}memset(s,0,sizeof(*s));s->st_mode=S_IFREG|0600;s->st_size=(off_t)lengths[i];return 0;}
static int rfstat(int k,struct stat *s){if(k<0||k>=8||!fd[k].used){errno=EBADF;return -1;}return rstat(fd[k].file?"/notify":"/events",s);}
int m16_nvs_open(char boot[33],char device[13]){
 const esp_partition_t *p=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_NVS,"m17safe");
 if(!p||p->address!=0x610000||p->size!=0x10000)return -1;
 /* NEVER use the common erase-and-reinit example on failure. */
 if(nvs_flash_init_partition("m17safe")!=ESP_OK)return -2;
 nvs_stats_t stats;if(nvs_get_stats("m17safe",&stats)!=ESP_OK||stats.free_entries<32)return -3;
 if(nvs_open_from_partition("m17safe","m16evt_v1",NVS_READWRITE,&handle)!=ESP_OK)return -4;
 uint64_t count=0;esp_err_t rc=nvs_get_u64(handle,"boot_seq",&count);if(rc!=ESP_OK&&rc!=ESP_ERR_NVS_NOT_FOUND)return -5;
 if(rc==ESP_ERR_NVS_NOT_FOUND){size_t existing=0;for(int i=0;i<2;i++){esp_err_t prior=nvs_get_blob(handle,keys[i],NULL,&existing);if(prior!=ESP_ERR_NVS_NOT_FOUND)return -11;}}
 if(count==UINT64_MAX||nvs_set_u64(handle,"boot_seq",count+1)!=ESP_OK||nvs_commit(handle)!=ESP_OK)return -6;
 unsigned char mac[6];if(esp_efuse_mac_get_default(mac)!=ESP_OK)return -7;
 for(unsigned i=0;i<6;i++)snprintf(device+2*i,3,"%02x",mac[i]);snprintf(boot,33,"%.*s%016"PRIx64"0016",12,device,count+1);
 scratch=heap_caps_malloc(blob_capacity,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!scratch)return -8;
 for(int i=0;i<2;i++){
  data[i]=heap_caps_calloc(1,limits[i],MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!data[i])return -8;
  size_t n=blob_capacity;rc=nvs_get_blob(handle,keys[i],scratch,&n);
  if(rc==ESP_ERR_NVS_NOT_FOUND)continue;
  if(rc!=ESP_OK||m16_blob_unpack(scratch,n,data[i],limits[i],&lengths[i]))return -9;exists[i]=1;
 }
 esp_vfs_t v={.flags=ESP_VFS_FLAG_DEFAULT,.open=ropen,.close=rclose,.read=rread,.write=rwrite,.lseek=rseek,.fsync=rsync,.fstat=rfstat,.stat=rstat};
 return esp_vfs_register("/m16",&v,NULL)==ESP_OK?0:-10;
}
