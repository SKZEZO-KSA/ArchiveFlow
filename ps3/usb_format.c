#include "af.h"
#ifdef AF_FORMAT_TEST
#include "../tests/format_mock.h"
#else
#include "../vendor/fatfs/source/storage.h"
#include <fflib.h>
#include <sys/file.h>
#endif
#include <stdio.h>
#include <string.h>
/* Strict USB whitelist: internal HDD/flash identifiers cannot enter here. */
static uint64_t usb_id(unsigned i){return i<6?UINT64_C(0x10300000000000A)+i:UINT64_C(0x10300000000001F)+i-6;}
static int error(af_result*r,const char*s){snprintf(r->error,sizeof r->error,"%s",s);return -1;}
int af_usb_format_scan(af_usb_target*out,af_notify notify,void*u,af_result*r){
 memset(r,0,sizeof *r);memset(out,0,sizeof *out);unsigned found=0;
 for(unsigned i=0;i<8;i++){af_progress p={0,0,0,0,"USB"};if(notify&&notify(&p,u))return error(r,"USB scan cancelled");device_info_t info;memset(&info,0,sizeof info);info.unknown03=0x12345678;if(sys_storage_get_device_info(usb_id(i),&info))continue;
 found++;out->id=usb_id(i);out->index=i;out->sectors=info.total_sectors;out->sector_size=info.sector_size;out->writable=info.writable!=0;memcpy(out->name,info.name,7);out->name[7]=0;}
 if(!found)return error(r,"No USB found");if(found!=1)return error(r,"Connect only the USB to format");if(!out->writable)return error(r,"USB is read-only");return 0;
}
static int same(const af_usb_target*a,const af_usb_target*b){return a->id==b->id&&a->index==b->index&&a->sectors==b->sectors&&a->sector_size==b->sector_size&&a->writable==b->writable&&!memcmp(a->name,b->name,8);}
int af_usb_format(const af_usb_target*t,int exfat,af_notify notify,void*u,af_result*r){
 memset(r,0,sizeof *r);if(!t||t->index>=8||t->id!=usb_id(t->index))return error(r,"Invalid USB target");af_usb_target current;
 if(af_usb_format_scan(&current,notify,u,r)||!same(t,&current))return error(r,"USB changed; choose it again");
 if(t->sector_size<512||t->sector_size>4096||(t->sector_size&(t->sector_size-1))||t->sectors>UINT32_MAX||t->sectors>UINT64_C(2199023255552)/t->sector_size)return error(r,"Unsupported USB geometry");
 af_storage_shutdown();extern int lv_stat(const char*,af_info*);
 /* The only physical USB may expose several native partitions. Refuse writes
  * unless all visible USB mounts can be unmounted without force. */
 for(unsigned i=0;i<128;i++){char path[32];snprintf(path,sizeof path,"/dev_usb%03u",i);af_info info;if(!lv_stat(path,&info)&&sysLv2FsUnmount(path))return error(r,"Cannot unmount USB safely; no formatting writes made");}
 if(af_usb_format_scan(&current,notify,u,r)||!same(t,&current))return error(r,"USB changed before formatting; no writes made");
 if(fflib_attach(t->index,t->id,0))return error(r,"Cannot open USB formatter");int rc=af_format_volume(t,exfat,notify,u,r);fflib_detach(t->index);return rc;
}
