/* Test only. Use isolated directories without links. */
#define _FILE_OFFSET_BITS 64
#define _POSIX_C_SOURCE 200809L
#include "af.h"
#include <sys/stat.h>
#include <io.h>
#include <direct.h>
#define O_NOFOLLOW O_BINARY
#define lstat _stat64
#define stat _stat64
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
_Static_assert(sizeof(long long)>=8,"64-bit file offsets required");
int af_open(const char*p,int w){return open(p,w?O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW:O_RDONLY|O_NOFOLLOW,0644);}
int64_t af_read(int f,void*b,size_t n){ssize_t r;do{r=read(f,b,n);}while(r<0&&errno==EINTR);return r;}
int64_t af_write(int f,const void*b,size_t n){ssize_t r;do{r=write(f,b,n);}while(r<0&&errno==EINTR);return r;}
int64_t af_seek(int f,int64_t o,int w){return _lseeki64(f,(long long)o,w);}
int af_close(int f){return close(f);}
int af_stat(const char*p,af_info*i){struct stat s;if(lstat(p,&s))return -1;i->size=(uint64_t)s.st_size;i->directory=S_ISDIR(s.st_mode);i->link=!S_ISREG(s.st_mode)&&!S_ISDIR(s.st_mode);return 0;}
int af_mkdir(const char*p){return _mkdir(p);}
int af_unlink(const char*p){return unlink(p);}
int af_rmdir(const char*p){return rmdir(p);}
int af_rename_path(const char*a,const char*b){af_info info;if(!af_stat(b,&info))return -1;return rename(a,b); }
int af_list(const char*p,af_visit f,void*v){DIR*d=opendir(p);if(!d)return -1;struct dirent*e;int rc=0;
 while((e=readdir(d))){if(!strcmp(e->d_name,".")||!strcmp(e->d_name,".."))continue;char q[AF_PATH];af_info st;if(snprintf(q,sizeof q,"%s/%s",p,e->d_name)>=(int)sizeof q||af_stat(q,&st)){rc=-1;break;}if((rc=f(q,&st,v)))break;}closedir(d);return rc;}
uint64_t af_free_space(const char*p){(void)p;return UINT64_MAX;}
int af_is_fat32(const char*p){return !strncmp(p,"/dev_usb",8);}

int af_space_query(const char*p,uint64_t*out,af_poll poll,void*u){if(poll&&poll(u))return -2;*out=af_free_space(p);return poll&&poll(u)?-2:0;}

int af_space_pending(void){return 0;}
