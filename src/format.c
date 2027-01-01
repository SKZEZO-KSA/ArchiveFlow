#include "af.h"
#include <ff.h>
#include "../vendor/fatfs/source/diskio.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
static int error(af_result*r,const char*s){snprintf(r->error,sizeof r->error,"%s",s);return -1;}
int af_format_volume(const af_usb_target*t,int exfat,af_notify notify,void*u,af_result*r){
 memset(r,0,sizeof *r);
 if(!t||t->index>=8||(exfat!=0&&exfat!=1)||!t->writable||t->sectors>UINT32_MAX||t->sector_size<512||t->sector_size>4096||(t->sector_size&(t->sector_size-1))||t->sectors<64*1024*1024/t->sector_size||t->sectors>UINT64_C(2199023255552)/t->sector_size)return error(r,"Unsupported USB geometry (64 MiB to 2 TiB)");
 if(!exfat&&t->sectors<131072)return error(r,"USB too small for FAT32 with this sector size");
 unsigned char*work=malloc(AF_BLOCK);if(!work)return error(r,"Cannot allocate formatter buffer");int rc=-1;af_progress p={0,0,0,0,exfat?"exFAT":"FAT32"};
 if(notify&&notify(&p,u)){error(r,"Format cancelled before writing");goto out;}
 LBA_t sectors=0;WORD size=0;
 if(disk_initialize(t->index)&(STA_NOINIT|STA_PROTECT)||disk_ioctl(t->index,GET_SECTOR_COUNT,&sectors)!=RES_OK||disk_ioctl(t->index,GET_SECTOR_SIZE,&size)!=RES_OK||sectors!=t->sectors||size!=t->sector_size){error(r,"USB changed or is read-only");goto out;}
 p.phase=6;if(notify&&notify(&p,u)){error(r,"Format cancelled before writing");goto out;}
 /* No cancellation beyond this commit point. Clear stale GPT headers/tables
  * at both ends; this is quick formatting, not secure data erasure. */
 memset(work,0,AF_BLOCK);UINT chunk=AF_BLOCK/size;LBA_t wipe=1024*1024/size;
 for(int end=0;end<2;end++)for(LBA_t n=0;n<wipe;n+=chunk){LBA_t at=(end?sectors-wipe:0)+n;UINT count=wipe-n<chunk?(UINT)(wipe-n):chunk;if(disk_write(t->index,work,at,count)!=RES_OK){error(r,"USB format write failed; reconnect and reformat");goto out;}if(notify)notify(&p,u);}
 char path[8];snprintf(path,sizeof path,"%u:",t->index);MKFS_PARM opt={.fmt=exfat?FM_EXFAT:FM_FAT32,.n_fat=exfat?1:2,.align=1024*1024/size};
 FRESULT fr=f_mkfs(path,&opt,work,AF_BLOCK);if(fr!=FR_OK){snprintf(r->error,sizeof r->error,"Format failed (FatFs %d); reconnect USB",fr);goto out;}
 if(disk_ioctl(t->index,CTRL_SYNC,NULL)!=RES_OK){error(r,"USB synchronization failed");goto out;}
 FATFS fs;memset(&fs,0,sizeof fs);fr=f_mount(&fs,path,1);if(fr!=FR_OK||fs.fs_type!=(exfat?FS_EXFAT:FS_FAT32)){f_mount(NULL,path,0);error(r,"Filesystem verification failed");goto out;}f_mount(NULL,path,0);rc=0;
 out:free(work);return rc;
}
