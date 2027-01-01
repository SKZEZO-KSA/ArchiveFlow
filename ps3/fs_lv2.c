/* PSL1GHT v2 backend. Compiled only for PPU. Not hardware validated.
 * Direct LV2 64-bit read/write/seek; avoids newlib off_t truncation. */
#include "af.h"
#include <sys/file.h>
#include <lv2/sysfs.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <sys/stat.h>
static int writable(const char*p){return (!strncmp(p,"/dev_hdd0/",10)||!strncmp(p,"/dev_usb",8));}
int lv_open(const char*p,int write){if(write&&!writable(p))return -1;s32 fd=-1;int flags=write?(SYS_O_WRONLY|SYS_O_CREAT|SYS_O_EXCL):SYS_O_RDONLY;
 if(sysLv2FsOpen(p,flags,&fd,0644,NULL,0))return -1;return fd;}
int64_t lv_read(int f,void*b,size_t n){u64 done=0;if(sysLv2FsRead(f,b,(u64)n,&done)||done>n)return -1;return (int64_t)done;}
int64_t lv_write(int f,const void*b,size_t n){u64 done=0;if(sysLv2FsWrite(f,b,(u64)n,&done)||done>n)return -1;return (int64_t)done;}
int64_t lv_seek(int f,int64_t o,int w){u64 pos=0;if(sysLv2FsLSeek64(f,o,w,&pos)||pos>INT64_MAX)return -1;return (int64_t)pos;}
int lv_close(int f){return sysLv2FsClose(f)?-1:0;}
int lv_stat(const char*p,af_info*i){sysFSStat s;if(sysLv2FsStat(p,&s))return -1;i->size=s.st_size;i->directory=(s.st_mode&0170000)==0040000;i->link=(s.st_mode&0170000)!=0100000&&!i->directory;return 0;}
int lv_mkdir(const char*p){if(!writable(p))return -1;return sysLv2FsMkdir(p,0755)?-1:0;}
int lv_rename(const char*a,const char*b){if(!writable(a)||!writable(b))return -1;return sysLv2FsRename(a,b)?-1:0;}
int lv_unlink(const char*p){if(!writable(p))return -1;return sysLv2FsUnlink(p)?-1:0;}
int lv_rmdir(const char*p){if(!writable(p))return -1;return sysLv2FsRmdir(p)?-1:0;}
int lv_list(const char*p,af_visit visitor,void*v){s32 fd=-1;if(sysLv2FsOpenDir(p,&fd))return -1;sysFSDirent e;u64 count;int rc=0;
 for(;;){count=0;if(sysLv2FsReadDir(fd,&e,&count)){rc=-1;break;}if(!count)break;
 if(!strcmp(e.d_name,".")||!strcmp(e.d_name,".."))continue;char q[AF_PATH];af_info st;
 if(snprintf(q,sizeof q,"%s/%s",p,e.d_name)>=(int)sizeof q||lv_stat(q,&st)){rc=-1;break;}if((rc=visitor(q,&st,v)))break;}
 sysLv2FsCloseDir(fd);return rc;}
/* LV2 syscall 840 returns total and available BYTES, both u64.
 * Keep the query separate from the archive worker so waiting can be cancelled.
 * A timed-out/cancelled query owns its static context until it returns; no free,
 * thread kill or reused stack pointers. Only one query can be in flight.
 */
#include <sys/thread.h>
#include <sys/systime.h>
static int mount_path(const char*p,char*out){if(!p||p[0]!='/')return -1;const char*slash=strchr(p+1,'/');size_t n=slash?(size_t)(slash-p):strlen(p);if(n+2>32||n<2)return -1;memcpy(out,p,n);out[n]='/';out[n+1]=0;return 0;}
static s32 disk_free(const char*p,u64*total,u64*available){lv2syscall3(840,(u64)p,(u64)total,(u64)available);return_to_user_prog(s32);}
uint64_t lv_free_space(const char*p){char mount[32];u64 total=0,available=0;if(mount_path(p,mount)||disk_free(mount,&total,&available)||available>total)return UINT64_MAX;return available;}
typedef struct {char mount[32];u64 total,available;int rc;volatile unsigned done;} space_request;
static space_request request;static int request_used;
static void space_thread(void*unused){(void)unused;
#ifdef AF_TEST_SPACE_DELAY_US
 sysUsleep(AF_TEST_SPACE_DELAY_US);
#endif
 request.rc=disk_free(request.mount,&request.total,&request.available);
 __sync_synchronize();request.done=1;sysThreadExit(0);
}
/* Main-thread display and archive preflight share one request. The front end
 * starts display requests only when idle and waits for them before file jobs. */
static int begin_space_request(const char*p){
 if(request_used&&!request.done)return -1;
 __sync_synchronize();request_used=0;memset(&request,0,sizeof request);if(mount_path(p,request.mount))return -1;
 sys_ppu_thread_t thread;
 if(sysThreadCreate(&thread,space_thread,NULL,1200,0x10000,0,"ArchiveFlow space"))return -1;
 request_used=1;return 0;
}
static int poll_space_request(uint64_t*out){
 if(!request_used)return -1;if(!request.done)return 1;
 __sync_synchronize();if(request.rc||request.available>request.total)return -1;
 *out=request.available;return 0;
}
int lv_hdd_space_begin(void){return begin_space_request("/dev_hdd0/");}
int lv_hdd_space_poll(uint64_t*out){return poll_space_request(out);}
int lv_space_query(const char*p,uint64_t*out,af_poll poll,void*u){
 if(poll&&poll(u))return -2;if(begin_space_request(p))return -1;
 u64 started=(u64)sysGetSystemTime();int rc;
 while((rc=poll_space_request(out))==1){if(poll&&poll(u))return -2;if((u64)sysGetSystemTime()-started>=3000000)return -1;sysUsleep(20000);}
 if(poll&&poll(u))return -2;return rc;
}
int lv_is_fat32(const char*p){return !strncmp(p,"/dev_usb",8);}

int lv_space_pending(void){return request_used&&!request.done;}
