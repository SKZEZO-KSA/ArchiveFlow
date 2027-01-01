/* Unified 64-bit handles: LV2 internal/FAT32, FatFs exFAT, libntfs_ext read-only.
 * Driver integration compiled for PPU; physical USB testing is still required. */
#include "af.h"
#include <ppu-types.h>
#include <ff.h>
#include <fflib.h>
#include <ntfs.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <errno.h>
int lv_open(const char*,int);int64_t lv_read(int,void*,size_t);int64_t lv_write(int,const void*,size_t);int64_t lv_seek(int,int64_t,int);int lv_close(int);
int lv_stat(const char*,af_info*);int lv_mkdir(const char*);int lv_unlink(const char*);int lv_list(const char*,af_visit,void*);uint64_t lv_free_space(const char*);int lv_is_fat32(const char*);
_Static_assert(sizeof(((struct stat*)0)->st_size)>=8,"NTFS stat must retain 64-bit sizes");
_Static_assert(sizeof(FSIZE_t)>=8,"exFAT requires 64-bit sizes");
#define HANDLES 32
static struct {int type,native;FIL*fat;} handles[HANDLES];
static FATFS fats[8];static int attached[8],mounted[8];static ntfs_md*ntfs_mounts;static int ntfs_count;
static int fat_index(const char*p){if(strlen(p)<7||strncmp(p,"/fat",4)||p[4]<'0'||p[4]>'7'||p[5]!=':'||p[6]!='/')return -1;return p[4]-'0';}
static int ntfs_path(const char*p){return !strncmp(p,"/ntfs",5)||!strncmp(p,"/ext",4);}
static int kind(const char*p){return fat_index(p)>=0?2:ntfs_path(p)?3:1;}
/* A removed mount must not be passed to libntfs' device-table dispatcher. */
static int ntfs_available(const char*p){for(int i=0;i<ntfs_count;i++){char prefix[64];int n=snprintf(prefix,sizeof prefix,"/%s:",ntfs_mounts[i].name);
 if(n>0&&n<(int)sizeof prefix&&!strncmp(p,prefix,(size_t)n)&&(p[n]=='/'||!p[n]))return 1;}return 0;}
static void fat_path(const char*p,char*out){snprintf(out,AF_PATH,"%c:%s",p[4],p+6);}
static int root_volume(const char*p){return fat_index(p)>=0&&strlen(p)==7;}
static int alloc_handle(void){for(int i=0;i<HANDLES;i++)if(!handles[i].type)return i;return -1;}
static int valid(int h){return h>=0&&h<HANDLES&&handles[h].type;}
int af_storage_init(void){
 af_storage_shutdown();fflib_init();
 for(int i=0;i<8;i++){u64 id=i<6?UINT64_C(0x10300000000000A)+i:UINT64_C(0x10300000000001F)+i-6;
 if(fflib_attach(i,id,0)==0){attached[i]=1;char p[8];snprintf(p,sizeof p,"%d:/",i);if(f_mount(&fats[i],p,1)==FR_OK)mounted[i]=1;}}
 ntfs_count=ntfsMountAll(&ntfs_mounts,NTFS_DEFAULT|NTFS_READ_ONLY);if(ntfs_count<0)ntfs_count=0;return 0;}
void af_storage_shutdown(void){for(int i=0;i<HANDLES;i++)if(handles[i].type)af_close(i);
 for(int i=0;i<ntfs_count;i++)ntfsUnmount(ntfs_mounts[i].name,false);free(ntfs_mounts);ntfs_mounts=NULL;ntfs_count=0;
 for(int i=0;i<8;i++){if(mounted[i]){char p[8];snprintf(p,sizeof p,"%d:/",i);f_mount(NULL,p,0);}if(attached[i])fflib_detach(i);mounted[i]=attached[i]=0;}}
int af_open(const char*p,int writing){int h=alloc_handle();if(h<0)return -1;int t=kind(p),fd=-1;
 if(t==2){int i=fat_index(p);if(!mounted[i]||(writing&&fats[i].fs_type!=FS_EXFAT))return -1;FIL*f=calloc(1,sizeof *f);if(!f)return -1;char path[AF_PATH];fat_path(p,path);
 if(f_open(f,path,writing?(FA_WRITE|FA_CREATE_NEW):FA_READ)!=FR_OK){free(f);return -1;}handles[h].fat=f;}
 else if(t==3){if(writing||!ntfs_available(p))return -1;fd=ps3ntfs_open(p,O_RDONLY,0);if(fd<0)return -1;}
 else{fd=lv_open(p,writing);if(fd<0)return -1;}
 handles[h].type=t;handles[h].native=fd;return h;}
int64_t af_read(int h,void*b,size_t n){if(!valid(h))return -1;if(handles[h].type==1)return lv_read(handles[h].native,b,n);
 if(handles[h].type==3)return ps3ntfs_read(handles[h].native,b,n);
 UINT done=0;if(n>UINT_MAX||f_read(handles[h].fat,b,(UINT)n,&done)!=FR_OK)return -1;return done;}
int64_t af_write(int h,const void*b,size_t n){if(!valid(h))return -1;if(handles[h].type==1)return lv_write(handles[h].native,b,n);if(handles[h].type==3)return -1;
 UINT done=0;if(n>UINT_MAX||f_write(handles[h].fat,b,(UINT)n,&done)!=FR_OK)return -1;return done;}
int64_t af_seek(int h,int64_t o,int w){if(!valid(h))return -1;if(handles[h].type==1)return lv_seek(handles[h].native,o,w);if(handles[h].type==3)return ps3ntfs_seek64(handles[h].native,o,w);
 FIL*f=handles[h].fat;uint64_t base=w==0?0:w==1?f_tell(f):w==2?f_size(f):UINT64_MAX;if(base>INT64_MAX)return -1;
 uint64_t target;if(o<0){uint64_t magnitude=(uint64_t)(-(o+1))+1;if(magnitude>base)return -1;target=base-magnitude;}else{if((uint64_t)o>INT64_MAX-base)return -1;target=base+(uint64_t)o;}
 if(f_lseek(f,(FSIZE_t)target)!=FR_OK||f_tell(f)!=target)return -1;return (int64_t)target;}
int af_close(int h){if(!valid(h))return -1;int rc=0;if(handles[h].type==1)rc=lv_close(handles[h].native);else if(handles[h].type==3)rc=ps3ntfs_close(handles[h].native);else{rc=f_close(handles[h].fat)==FR_OK?0:-1;free(handles[h].fat);}memset(&handles[h],0,sizeof handles[h]);return rc;}
int af_stat(const char*p,af_info*st){if(strlen(p)==6&&!strncmp(p,"/fat",4)&&p[4]>='0'&&p[4]<='7'&&p[5]==':'){if(!mounted[p[4]-'0'])return -1;st->size=0;st->directory=1;st->link=0;return 0;}if(!strcmp(p,"/")){st->size=0;st->directory=1;st->link=0;return 0;}
 int t=kind(p);if(t==1)return lv_stat(p,st);if(t==2){int i=fat_index(p);if(!mounted[i])return -1;if(root_volume(p)){st->size=0;st->directory=1;st->link=0;return 0;}
 char path[AF_PATH];fat_path(p,path);FILINFO info;if(f_stat(path,&info)!=FR_OK)return -1;st->size=info.fsize;st->directory=!!(info.fattrib&AM_DIR);st->link=0;return 0;}
 if(!ntfs_available(p))return -1;struct stat s;if(ps3ntfs_stat(p,&s))return -1;st->size=(uint64_t)s.st_size;st->directory=S_ISDIR(s.st_mode);st->link=!S_ISDIR(s.st_mode)&&!S_ISREG(s.st_mode);return 0;}
int af_destination_writable(const char*p){
 /* NTFS is read-only. Reject before calling its driver, including absent mounts. */
 int t=kind(p);if(t==3)return 0;
 af_info st;if(af_stat(p,&st)||!st.directory||st.link)return 0;
 if(t==2){int i=fat_index(p);return mounted[i]&&fats[i].fs_type==FS_EXFAT;}
 if(t!=1)return 0;
 if(!strcmp(p,"/dev_hdd0")||!strncmp(p,"/dev_hdd0/",10))return 1;
 /* Match a complete native USB mount, not a similarly named system path. */
 if(strncmp(p,"/dev_usb",8))return 0;
 const char*q=p+8;int digits=0;while(*q>='0'&&*q<='9'){q++;digits++;}
 return digits==3&&(!*q||*q=='/');
}
int af_mkdir(const char*p){int t=kind(p);if(t==1)return lv_mkdir(p);if(t==3)return -1;int i=fat_index(p);if(!mounted[i]||fats[i].fs_type!=FS_EXFAT)return -1;char path[AF_PATH];fat_path(p,path);return f_mkdir(path)==FR_OK?0:-1;}
int af_unlink(const char*p){int t=kind(p);if(t==1)return lv_unlink(p);if(t==3)return -1;int i=fat_index(p);if(!mounted[i]||fats[i].fs_type!=FS_EXFAT)return -1;char path[AF_PATH];fat_path(p,path);return f_unlink(path)==FR_OK?0:-1;}
extern int lv_rmdir(const char*);
int af_rmdir(const char*p){int t=kind(p);if(t==1)return lv_rmdir(p);if(t==3)return -1;af_info info;if(af_stat(p,&info)||!info.directory)return -1;return af_unlink(p);}
static int emit_root(af_visit f,void*v){af_info st={0,1,0};int rc;if((rc=f("/dev_hdd0",&st,v)))return rc;
 for(int i=0;i<8;i++){char p[32];snprintf(p,sizeof p,"/dev_usb%03d",i);if(!lv_stat(p,&st)&&(rc=f(p,&st,v)))return rc;
 /* Native FAT32 already appears above; expose raw driver only for exFAT. */
 if(mounted[i]&&fats[i].fs_type==FS_EXFAT){snprintf(p,sizeof p,"/fat%d:/",i);st.size=0;st.directory=1;st.link=0;if((rc=f(p,&st,v)))return rc;}}
 for(int i=0;i<ntfs_count;i++){char p[64];snprintf(p,sizeof p,"/%s:/",ntfs_mounts[i].name);st.size=0;st.directory=1;st.link=0;if((rc=f(p,&st,v)))return rc;}return 0;}
int af_list(const char*p,af_visit visitor,void*v){if(!strcmp(p,"/"))return emit_root(visitor,v);int t=kind(p);if(t==1)return lv_list(p,visitor,v);
 if(t==2){char path[AF_PATH];fat_path(p,path);FDIR dir;if(f_opendir(&dir,path)!=FR_OK)return -1;FILINFO info;int rc=0;for(;;){if(f_readdir(&dir,&info)!=FR_OK){rc=-1;break;}if(!info.fname[0])break;if(!strcmp(info.fname,".")||!strcmp(info.fname,".."))continue;
 char q[AF_PATH];if(snprintf(q,sizeof q,"%s%s%s",p,p[strlen(p)-1]=='/'?"":"/",info.fname)>=AF_PATH){rc=-1;break;}af_info st={info.fsize,!!(info.fattrib&AM_DIR),0};if((rc=visitor(q,&st,v)))break;}f_closedir(&dir);return rc;}
 if(!ntfs_available(p))return -1;DIR_ITER*dir=ps3ntfs_diropen(p);if(!dir)return -1;int rc=0;char name[256];struct stat info;
 while(ps3ntfs_dirnext(dir,name,&info)==0){if(!strcmp(name,".")||!strcmp(name,".."))continue;char q[AF_PATH];if(snprintf(q,sizeof q,"%s%s%s",p,p[strlen(p)-1]=='/'?"":"/",name)>=AF_PATH){rc=-1;break;}af_info st={(uint64_t)info.st_size,S_ISDIR(info.st_mode),!S_ISDIR(info.st_mode)&&!S_ISREG(info.st_mode)};if((rc=visitor(q,&st,v)))break;}ps3ntfs_dirclose(dir);return rc;}
uint64_t af_free_space(const char*p){int t=kind(p);if(t==1)return lv_free_space(p);if(t==3)return 0;
 char path[AF_PATH];fat_path(p,path);DWORD clusters;FATFS*fs;if(f_getfree(path,&clusters,&fs)!=FR_OK)return UINT64_MAX;
 return (uint64_t)clusters*fs->csize*fs->ssize;}
int af_is_fat32(const char*p){if(kind(p)==1)return lv_is_fat32(p);int i=fat_index(p);return i>=0&&fats[i].fs_type!=FS_EXFAT;}

extern int lv_space_query(const char*,uint64_t*,af_poll,void*);
int af_space_query(const char*p,uint64_t*out,af_poll poll,void*u){if(kind(p)==1)return lv_space_query(p,out,poll,u);if(poll&&poll(u))return -2;*out=af_free_space(p);return poll&&poll(u)?-2:0;}

extern int lv_space_pending(void);
int af_space_pending(void){return lv_space_pending();}

extern int lv_hdd_space_begin(void),lv_hdd_space_poll(uint64_t*);
int af_hdd_space_begin(void){return lv_hdd_space_begin();}
int af_hdd_space_poll(uint64_t*out){return lv_hdd_space_poll(out);}

extern int lv_rename(const char*,const char*);
int af_rename_path(const char*a,const char*b){af_info exists;if(!af_stat(b,&exists))return -1;int t=kind(a);if(t!=kind(b)||t==3)return -1;if(t==1)return lv_rename(a,b);int i=fat_index(a);if(i!=fat_index(b)||!mounted[i]||fats[i].fs_type!=FS_EXFAT)return -1;char old[AF_PATH],next[AF_PATH];fat_path(a,old);fat_path(b,next);return f_rename(old,next)==FR_OK?0:-1;}
