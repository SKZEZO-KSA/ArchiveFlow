/* Read-only hotplug detection. Driver mounts and open files remain owned by
 * the UI/archive worker; this thread never opens or remounts a volume. */
#include "af.h"
#include "../vendor/fatfs/source/storage.h"
#include <sys/thread.h>
#include <stdio.h>
#include <string.h>
static struct {uint64_t signature;volatile unsigned done;} scan;
static int scan_used;
static uint64_t mix(uint64_t h,uint64_t v){return (h^v)*UINT64_C(1099511628211);}
static void scan_usb(void*unused){(void)unused;uint64_t hash=UINT64_C(1469598103934665603);unsigned mask=0;
 for(unsigned i=0;i<8;i++){
  uint64_t id=i<6?UINT64_C(0x10300000000000A)+i:UINT64_C(0x10300000000001F)+i-6;
  device_info_t info;memset(&info,0,sizeof info);info.unknown03=0x12345678;
  int raw=sys_storage_get_device_info(id,&info)==0&&info.sector_size>=512&&info.sector_size<=4096&&!(info.sector_size&(info.sector_size-1));
  char mount[32];snprintf(mount,sizeof mount,"/dev_usb%03u",i);af_info native;
  extern int lv_stat(const char*,af_info*);int visible=lv_stat(mount,&native)==0&&native.directory;
  if(raw||visible){mask|=1u<<i;hash=mix(hash,i);hash=mix(hash,(unsigned)raw|((unsigned)visible<<1));
   if(raw){hash=mix(hash,info.total_sectors);hash=mix(hash,info.sector_size);hash=mix(hash,info.writable);
    for(unsigned n=0;n<sizeof info.name;n++)hash=mix(hash,info.name[n]);}
  }
 }
#ifdef AF_GUI_USB_FAKE_PRESENCE
 /* Diagnostic-only insertion/removal; production always uses real device data. */
 static unsigned probes;probes++;scan.signature=probes<2?0:probes<4?1:0;
#else
 scan.signature=mask?hash:0;
#endif
 __sync_synchronize();scan.done=1;sysThreadExit(0);
}
int af_usb_presence_begin(void){if(scan_used&&!scan.done)return -1;scan_used=0;memset(&scan,0,sizeof scan);sys_ppu_thread_t thread;
 if(sysThreadCreate(&thread,scan_usb,NULL,1200,0x10000,0,"ArchiveFlow USB scan"))return -1;scan_used=1;return 0;}
int af_usb_presence_poll(uint64_t*out){if(!scan_used)return -1;if(!scan.done)return 1;__sync_synchronize();*out=scan.signature;return 0;}
int af_usb_presence_pending(void){return scan_used&&!scan.done;}
