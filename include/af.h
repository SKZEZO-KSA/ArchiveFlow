#ifndef AF_H
#define AF_H
#include <stdint.h>
#include <stddef.h>
#define AF_PATH 1024
#define AF_BLOCK 524288
#define AF_FAT32_MAX UINT64_C(4294967295)
typedef struct {uint64_t size; int directory; int link;} af_info;
typedef int (*af_visit)(const char*, const af_info*, void*);
/* Every size/offset crossing the backend boundary is 64 bit. */
int af_open(const char*,int); /* 0 read, 1 exclusive write */
int64_t af_read(int,void*,size_t);
int64_t af_write(int,const void*,size_t);
int64_t af_seek(int,int64_t,int);
int af_close(int);
int af_stat(const char*,af_info*);
int af_mkdir(const char*);
int af_unlink(const char*);
int af_rmdir(const char*);
int af_rename_path(const char*,const char*);
/* Visitor: 0 continues, positive stops cleanly, negative aborts; return preserved. */
int af_list(const char*,af_visit,void*);
uint64_t af_free_space(const char*);
typedef int (*af_poll)(void*);
/* 0 success (UINT64_MAX means unknown), -1 query failure/timeout, -2 cancelled. */
int af_space_query(const char*,uint64_t*,af_poll,void*);
int af_space_pending(void);
int af_is_fat32(const char*);
#ifdef AF_PS3
/* Nonblocking native internal-HDD display: poll returns 1 pending, 0 valid, -1 unavailable. */
int af_hdd_space_begin(void);
int af_hdd_space_poll(uint64_t*);
int af_destination_writable(const char*); /* Existing writable destination directory. */
int af_usb_presence_begin(void);
int af_usb_presence_poll(uint64_t*);
int af_usb_presence_pending(void);
int af_storage_init(void);
void af_storage_shutdown(void);
#endif
typedef struct {uint64_t bytes,total,files; int phase; const char* name;} af_progress;
typedef int (*af_notify)(const af_progress*,void*); /* return nonzero to cancel */
typedef struct {uint64_t bytes,files,largest; char error[512];} af_result;
typedef struct {uint64_t id,sectors;uint32_t sector_size;unsigned index;char name[8];int writable;} af_usb_target;
int af_format_volume(const af_usb_target*,int,af_notify,void*,af_result*);
#ifdef AF_PS3
int af_usb_format_scan(af_usb_target*,af_notify,void*,af_result*);
int af_usb_format(const af_usb_target*,int,af_notify,void*,af_result*);
#endif
int af_extract(const char*,const char*,af_notify,void*,af_result*);
int af_test(const char*,af_notify,void*,af_result*);
int af_pack(const char*,const char*,const char*,af_notify,void*,af_result*);
int af_copy(const char*,const char*,af_notify,void*,af_result*);
int af_move(const char*,const char*,af_notify,void*,af_result*);
int af_rename_item(const char*,const char*,af_result*);
int af_paste(const char*,const char*,af_notify,void*,af_result*,int,int);
int af_safe_name(const char*);
#endif
