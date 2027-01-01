/* Native Tiny3D front end; physical console validation pending. */
#include "af.h"
#include "af_confirm.h"
#include "af_display_name.h"
#include "ui-atlas.h"
#include <tiny3d.h>
#include <io/pad.h>
#include <sysutil/sysutil.h>
#include <sys/process.h>
#include <sys/systime.h>
#include <sys/thread.h>
#include <sys/mutex.h>
#include <sys/memory.h>
#include <sys/file.h>
#include <sysutil/osk.h>
#include <strings.h>
#ifdef AF_GUI_PROBE
#include <sys/memory.h>
static sys_mem_addr_t probe_reservation;
typedef struct {u32 total,available;} probe_memory;
static s32 probe_memory_query(probe_memory*m){lv2syscall1(352,(u64)m);return_to_user_prog(s32);}
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <locale.h>
#include <time.h>
#define APPDIR "/dev_hdd0/game/ARCF00001/USRDIR"
#define MAX_ITEMS 1024
SYS_PROCESS_PARAM(1001,0x100000);
typedef struct {char name[AF_PATH];af_info info;} item;
typedef struct {char path[AF_PATH];item items[MAX_ITEMS];int count,selected,overflow,error;uint64_t offset,seen;} panel;
/* This marker runs before default runtime constructors and uses only raw
 * LV2 syscalls: no heap, stdio, locale, storage driver or graphics dependency. */
static void __attribute__((constructor(101))) early_boot_marker(void){
 static const char line[]="ArchiveFlow 0.33: early constructor entered\n";
 s32 fd=-1;u64 written=0;
 if(!sysLv2FsOpen(APPDIR "/startup.log",SYS_O_WRONLY|SYS_O_CREAT|SYS_O_TRUNC,&fd,0644,NULL,0)){
  sysLv2FsWrite(fd,line,sizeof(line)-1,&written);sysLv2FsClose(fd);
 }
}
/* Boot markers use native LV2 I/O, independently of USB handle tables. */
static s32 boot_fd=-1;
static void boot_mark(const char *line){
 if(boot_fd>=0){u64 written=0;sysLv2FsWrite(boot_fd,line,strlen(line),&written);sysLv2FsFsync(boot_fd);}
}
static void boot_log_open(void){
 sysLv2FsOpen(APPDIR "/startup.log",SYS_O_WRONLY|SYS_O_CREAT|SYS_O_APPEND,&boot_fd,0644,NULL,0);
 boot_mark("ArchiveFlow 0.33: main entered\n");
}
static int startup_pending;
static volatile unsigned startup_done;
static sys_ppu_thread_t startup_thread;
static void startup_storage(void *unused){
 (void)unused;
#ifdef AF_TEST_STARTUP_DELAY_US
 sysUsleep(AF_TEST_STARTUP_DELAY_US);
#endif
 af_storage_init();__sync_synchronize();startup_done=1;sysThreadExit(0);
}
static u64 rendered_frames;
static panel panes[2];static int active=0,lang=0,menu=-1,busy=0,quit=0,status=13;
static unsigned last=0;static u32 tex;static void*texture;static af_progress progress_state;
static char message[512],current_name[AF_PATH],pending_source[AF_PATH];static int message_label=-1;
static int choosing_destination,exit_confirm,exit_choice=1;
static int format_requested,format_stage,format_exfat,format_choice=1;static af_usb_target format_target;
static int paste_conflict,paste_dialog,paste_choice,replace_job;static char paste_path[AF_PATH];
static int clipboard_cut;static char clipboard[AF_PATH],rename_source[AF_PATH];static int rename_pane,osk_active,osk_unloading,osk_finished;
static sys_mem_container_t osk_container;static u16 osk_initial[256],osk_text[256];static oskCallbackReturnParam osk_result;
static oskParam osk_params;static oskInputFieldInfo osk_input;
static uint64_t hdd_free_bytes;static int hdd_free_valid,hdd_query_active;
static u64 hdd_query_started,hdd_query_next;
static int usb_query_active,usb_refresh_left;static uint64_t usb_signature;
static u64 usb_query_next,usb_refresh_at;
#ifdef AF_GUI_USB_PROBE
static unsigned usb_test_refreshes;
#endif
static u64 last_frame_us,operation_start_us,last_speed_us;
typedef struct {char source[AF_PATH],output[AF_PATH],name[AF_PATH];af_progress progress;af_result result;int which,done,cancel,rc,logfd,logphase;u64 logtime;} archive_job;
#ifdef AF_GUI_FILES_PROBE
static unsigned files_probe_step;
#endif
static archive_job job;static sys_ppu_thread_t worker;static sys_mutex_t job_mutex;
static void job_lock(void){sysMutexLock(job_mutex,0);}
static void job_unlock(void){sysMutexUnlock(job_mutex);}
static uint64_t last_speed_bytes;static int last_phase=-1;static double speed_mib;static int cancel_pending;
static void on_system(u64 event,u64 param,void*u){(void)param;(void)u;if(event==SYSUTIL_EXIT_GAME){quit=1;if(osk_active)oskAbort();}
 if(osk_active&&event==SYSUTIL_OSK_DONE&&!osk_unloading){osk_result.str=osk_text;osk_result.len=255;if(!oskUnloadAsync(&osk_result))osk_unloading=1;else oskAbort();}
 if(osk_active&&event==SYSUTIL_OSK_UNLOADED)osk_finished=1;}
static unsigned buttons(void){padInfo info;padData data;memset(&data,0,sizeof data);ioPadGetInfo(&info);
 for(int i=0;i<7;i++)if(info.status[i]&&ioPadGetData(i,&data)==0&&data.len)return (data.button[2]<<8)|(data.button[3]&255);return 0;}
/* PS3 pad bit layout: high byte SELECT/START/DPAD/L3/R3, low face/L/R. */
#define KEY_SQUARE 0x0080
#define KEY_SELECT 0x0100
#define KEY_START 0x0800
#define KEY_UP 0x1000
#define KEY_RIGHT 0x2000
#define KEY_DOWN 0x4000
#define KEY_LEFT 0x8000
#define KEY_R2 0x0002
#define KEY_L1 0x0004
#define KEY_R1 0x0008
#define KEY_TRIANGLE 0x0010
#define KEY_CIRCLE 0x0020
#define KEY_CROSS 0x0040
static void request_exit(void){exit_confirm=1;exit_choice=1;}
static void exit_dialog_input(unsigned pressed){int rc=af_confirm_input(pressed,&exit_choice);if(rc==1)quit=1;if(rc)exit_confirm=0;}
static void quad(float x,float y,float w,float h,u32 color){tiny3d_SetPolygon(TINY3D_QUADS);tiny3d_VertexPos(x,y,0);tiny3d_VertexColor(color);tiny3d_VertexPos(x+w,y,0);tiny3d_VertexPos(x+w,y+h,0);tiny3d_VertexPos(x,y+h,0);tiny3d_End();}
static void tile_at(af_tile t,float x,float y,float scale,u32 color){tiny3d_SetTexture(0,tex,1024,2048,4096,TINY3D_TEX_FORMAT_A8R8G8B8,1);
 tiny3d_SetPolygon(TINY3D_QUADS);tiny3d_VertexPos(x,y,0);tiny3d_VertexColor(color);tiny3d_VertexTexture(t.x/1024.f,t.y/2048.f);
 tiny3d_VertexPos(x+t.w*scale,y,0);tiny3d_VertexTexture((t.x+t.w)/1024.f,t.y/2048.f);
 tiny3d_VertexPos(x+t.w*scale,y+t.h*scale,0);tiny3d_VertexTexture((t.x+t.w)/1024.f,(t.y+t.h)/2048.f);
 tiny3d_VertexPos(x,y+t.h*scale,0);tiny3d_VertexTexture(t.x/1024.f,(t.y+t.h)/2048.f);tiny3d_End();}
static void label(int id,float x,float y,float scale,u32 color){tile_at(af_tiles[id][lang],x,y,scale,color);}
static void label_align(int id,float left,float right,float y,float scale,u32 color){label(id,lang?right-af_tiles[id][lang].w*scale:left,y,scale,color);}
static void label_center(int id,float center,float y,float scale,u32 color){label(id,center-af_tiles[id][lang].w*scale/2,y,scale,color);}
static int ascii_only(const char*s){for(;*s;s++)if((unsigned char)*s>126)return 0;return 1;}
static float text_width(const char*s){float w=0;for(;*s;s++){unsigned c=(unsigned char)*s;if(c<32||c>126)c='?';w+=af_ascii_advance[c-32]*.65f;}return w;}
static void text(const char*s,float x,float y,int max,u32 color){float width=0,limit=max*10.5f;for(int i=0;s[i]&&i<max;i++){unsigned c=(unsigned char)s[i];if(c<32||c>126)c='?';int j=c-32;float advance=af_ascii_advance[j]*.65f;if(width+advance>limit)break;af_tile t={(j%32)*32,AF_ASCII_Y+(j/32)*32,32,32};tile_at(t,x+width,y,.65f,color);width+=advance;}}
static const char* file_type(const char*name){size_t n=strlen(name);if(n>=4&&!strcasecmp(name+n-4,".001"))return "ARC";const char*e=strrchr(name,'.');if(!e)return "FIL";
 if(!strcasecmp(e,".pkg"))return "PKG";if(!strcasecmp(e,".bin"))return "BIN";if(!strcasecmp(e,".cue"))return "CUE";if(!strcasecmp(e,".iso"))return "ISO";
 const char*formats[]={".zip",".rar",".7z",".tar",".gz",".tgz",".bz2",".tbz",".tbz2",".xz",".txz",".lzma",".Z",".cpio",".cab",NULL};
 for(int i=0;formats[i];i++)if(!strcasecmp(e,formats[i]))return "ARC";return "FIL";}
static int compare(const void*a,const void*b){const item*x=a,*y=b;if(x->info.directory!=y->info.directory)return y->info.directory-x->info.directory;return strcmp(x->name,y->name);}
static int add(const char*p,const af_info*st,void*v){panel*x=v;if(choosing_destination&&x==&panes[1]&&!st->directory)return 0;if(x->seen++<x->offset)return 0;if(x->count>=MAX_ITEMS){x->overflow=1;return 1;}char normal[AF_PATH];snprintf(normal,sizeof normal,"%s",p);size_t length=strlen(normal);while(length>1&&normal[length-1]=='/')normal[--length]=0;const char*n=strrchr(normal,'/');n=n?n+1:normal;if(strlen(n)>=sizeof x->items[0].name)return 0;item*i=&x->items[x->count++];strcpy(i->name,n);i->info=*st;return 0;}
static void refresh(panel*p){p->count=0;p->selected=0;p->overflow=0;p->seen=0;p->error=af_list(p->path,add,p);if(p->overflow&&p->error==1)p->error=0;if(!p->count&&p->offset){p->offset=0;refresh(p);return;}qsort(p->items,p->count,sizeof(item),compare);}
/* This function never waits for the native query or touches archive handles. */
static void service_hdd_space(void){
 u64 now=(u64)sysGetSystemTime();if(busy)return;
 if(hdd_query_active){uint64_t value;int rc=af_hdd_space_poll(&value);
  if(rc==1){if(now-hdd_query_started>=3000000)hdd_free_valid=0;return;}
  hdd_query_active=0;hdd_free_valid=rc==0;if(!rc)hdd_free_bytes=value;hdd_query_next=now+30000000;return;
 }
 if(quit||format_requested||format_stage||menu>=0||(status!=13&&status!=18&&status!=19&&status!=26)||af_space_pending()||now<hdd_query_next)return;
 if(af_hdd_space_begin()){hdd_free_valid=0;hdd_query_next=now+30000000;return;}
 hdd_query_active=1;hdd_query_started=now;
}
static void refresh_usb_panels(void){
 char selected[2][AF_PATH];for(int k=0;k<2;k++)snprintf(selected[k],sizeof selected[k],"%s",panes[k].count?panes[k].items[panes[k].selected].name:"");
 af_storage_init();for(int k=0;k<2;k++){panel*p=&panes[k];af_info info;if(strcmp(p->path,"/")&&(af_stat(p->path,&info)||!info.directory))strcpy(p->path,"/");refresh(p);if(p->error&&strcmp(p->path,"/")){strcpy(p->path,"/");refresh(p);}
  for(int i=0;i<p->count;i++)if(!strcmp(selected[k],p->items[i].name)){p->selected=i;break;}}
 hdd_query_next=0;
#ifdef AF_GUI_USB_PROBE
 usb_test_refreshes++;printf("USB_AUTO refresh=%u signature=%llu PASS\n",usb_test_refreshes,(unsigned long long)usb_signature);fflush(stdout);
#endif
}
static void service_usb(void){
 u64 now=(u64)sysGetSystemTime();if(usb_query_active){uint64_t value;int rc=af_usb_presence_poll(&value);
  if(rc!=1){usb_query_active=0;usb_query_next=now+1000000;if(!rc&&value!=usb_signature){usb_signature=value;usb_refresh_left=3;usb_refresh_at=now+750000;}}
 }
 /* Never invalidate archive handles or remount during an operation/dialog.
  * Two retries allow partitions/native USB mounts time to become ready. */
 if(!busy&&!format_requested&&!format_stage&&!exit_confirm&&menu<0&&!af_space_pending()&&!usb_query_active&&usb_refresh_left&&now>=usb_refresh_at){
  refresh_usb_panels();usb_refresh_left--;usb_refresh_at=now+2000000;
 }
 if(!quit&&!format_requested&&!format_stage&&!(busy&&(job.which==9||job.which==10))&&!usb_query_active&&!af_space_pending()&&now>=usb_query_next){
  if(!af_usb_presence_begin())usb_query_active=1;else usb_query_next=now+1000000;
 }
}
static void render(void){tiny3d_Clear(0xff101b23,TINY3D_CLEAR_ALL);tiny3d_Project2D();
 tiny3d_AlphaTest(1,0x10,TINY3D_ALPHA_FUNC_GEQUAL);
 tiny3d_BlendFunc(1,TINY3D_BLEND_FUNC_SRC_RGB_SRC_ALPHA|TINY3D_BLEND_FUNC_SRC_ALPHA_SRC_ALPHA,TINY3D_BLEND_FUNC_DST_RGB_ONE_MINUS_SRC_ALPHA|TINY3D_BLEND_FUNC_DST_ALPHA_ZERO,TINY3D_BLEND_RGB_FUNC_ADD|TINY3D_BLEND_ALPHA_FUNC_ADD);
 quad(32,24,34,38,0x86bdb4ff);quad(59,24,7,8,0x091321ff);
 for(int i=0;i<5;i++)quad(46+(i&1)*4,30+i*5,4,3,0x091321ff);
 label(0,80,18,1.05f,0xf2f8ffff);label(1,80,56,.65f,0x9daeb9ff);label(2,650,22,.65f,0x86bdb4ff);label(28,435,19,.6f,0x9daeb9ff);label(5,435,65,.45f,0x9daeb9ff);
 char free_text[32];if(hdd_free_valid)snprintf(free_text,sizeof free_text,"%.2f GiB",hdd_free_bytes/(1024.*1024.*1024.));else snprintf(free_text,sizeof free_text,"-- GiB");text(free_text,435,44,18,0x86bdb4ff);
 quad(636,73,5,5,0x86bdb4ff);label(busy?status:af_space_pending()?39:clipboard[0]?56:13,650,62,.65f,0x86bdb4ff);quad(32,90,784,1,0x304950ff);
 for(int k=0;k<2;k++){panel*p=&panes[k];float x=32+k*400;quad(x,102,384,326,k==active?0x1b2b35ff:0x17252fff);label_align(k?(choosing_destination?40:4):3,x+12,x+372,106,.72f,k==active?0x86bdb4ff:0x9daeb9ff);text(p->path,x+12,145,33,0x9daeb9ff);
 int start=p->selected/8*8;for(int i=start;i<p->count&&i<start+8;i++){float y=178+(i-start)*29;if(i==p->selected)quad(x+8,y-2,368,27,k==active?0x304950ff:0x293c46ff);
 item*it=&p->items[i];text(it->info.directory?"DIR":file_type(it->name),x+14,y,3,it->info.directory?0x9daeb9ff:0x86bdb4ff);
 char display_name[24];for(int width=23;width>3;width--){af_display_name(it->name,it->info.directory,display_name,sizeof display_name,width);if(text_width(display_name)<=241.5f)break;}text(display_name,x+58,y,23,0xf2f8ffff);
 if(!it->info.directory){char size[32];snprintf(size,sizeof size,"%.1fG",it->info.size/(1024.*1024.*1024.));text(size,x+310,y,6,0x9daeb9ff);}}
 if(!p->count)label(p->error?19:31,x+20,215,.6f,0x9daeb9ff);if(p->overflow||p->offset){label(29,x+10,410,.45f,0x9daeb9ff);char page[24];snprintf(page,sizeof page,"%llu",(unsigned long long)(p->offset/MAX_ITEMS+1));text(page,x+332,408,4,0x86bdb4ff);}}
 if(choosing_destination){label(43,32,438,.55f,0x9daeb9ff);label(41,360,438,.55f,0x86bdb4ff);label(42,645,438,.55f,0x9daeb9ff);label(44,400,478,.5f,0x9daeb9ff);}
 else{label(22,32,442,.6f,0x9daeb9ff);label(23,390,442,.6f,0x9daeb9ff);label(21,650,442,.6f,0x9daeb9ff);label(32,400,478,.5f,0x9daeb9ff);label(46,280,478,.55f,0x9daeb9ff);}label(30,32,478,.72f,0x86bdb4ff);label(66,32,461,.5f,0x9daeb9ff);quad(650,475,166,31,0x293c46ff);label(24,659,477,.6f,0xf2f8ffff);
 if(menu>=0){quad(215,69,418,384,0x091321ff);for(int i=0;i<10;i++){if(i==menu)quad(229,78+i*32,390,30,0x304950ff);label_align(i==9?27:i<6?7+i:51+i-6,248,606,80+i*32,.78f,0xf2f8ffff);}label(47,229,415,.5f,0x9daeb9ff);}
 if(busy||status==18||status==19||status==26){quad(145,155,558,230,0x091321ff);label(status,166,169,.85f,status==19?0xf39b85ff:0x86bdb4ff);
 if(busy&&job.which==9){label(72,166,212,.75f,0xf2f8ffff);text(current_name,166,248,20,0x86bdb4ff);u64 now=(u64)sysGetSystemTime(),elapsed=(now-operation_start_us)/1000000;quad(166,285,514,9,0x34454eff);float phase=(now/1000%2400)/2400.f;float travel=phase<.5f?phase*2:(1-phase)*2;quad(166+travel*(514-96),285,96,9,0x86bdb4ff);label(36,166,304,.6f,0x9daeb9ff);char elapsed_text[32];snprintf(elapsed_text,sizeof elapsed_text,"%02llu:%02llu:%02llu",(unsigned long long)(elapsed/3600),(unsigned long long)(elapsed/60%60),(unsigned long long)(elapsed%60));text(elapsed_text,345,306,18,0x86bdb4ff);}
 else if(busy){if(progress_state.phase==4)label(39,166,212,.7f,0xf2f8ffff);else if(ascii_only(current_name))text(current_name,166,212,48,0xf2f8ffff);else label(25,166,212,.7f,0xf2f8ffff);char values[64];if(progress_state.phase==4)snprintf(values,sizeof values,"0.00 / %.2f GiB",progress_state.bytes/(1024.*1024.*1024.));else if(progress_state.total)snprintf(values,sizeof values,"%.2f/%.2f GiB %.1f%% | %llu",progress_state.bytes/(1024.*1024.*1024.),progress_state.total/(1024.*1024.*1024.),100.0*progress_state.bytes/progress_state.total,(unsigned long long)progress_state.files);else snprintf(values,sizeof values,"%.2f GiB | %llu",progress_state.bytes/(1024.*1024.*1024.),(unsigned long long)progress_state.files);text(values,166,244,45,0x9daeb9ff);if(progress_state.phase!=4)label(35,174+text_width(values),244,.6f,0x9daeb9ff);
 u64 now=(u64)sysGetSystemTime(),elapsed=(now-operation_start_us)/1000000;
 if(progress_state.phase==0||progress_state.phase==4)snprintf(values,sizeof values,"-- MiB/s |");else snprintf(values,sizeof values,"%.1f MiB/s |",speed_mib);text(values,166,264,20,0x86bdb4ff);
 int has_eta=progress_state.phase!=0&&progress_state.phase!=4&&progress_state.total>progress_state.bytes&&speed_mib>0;
 u64 seconds=has_eta?(u64)((progress_state.total-progress_state.bytes)/(speed_mib*1024*1024)):0;
 label(34,410,262,.55f,0x9daeb9ff);if(has_eta)snprintf(values,sizeof values,"%02llu:%02llu",(unsigned long long)(seconds/60),(unsigned long long)(seconds%60));else snprintf(values,sizeof values,"--:--");text(values,556,264,11,0x86bdb4ff);
 label(36,166,304,.6f,0x9daeb9ff);snprintf(values,sizeof values,"%02llu:%02llu:%02llu",(unsigned long long)(elapsed/3600),(unsigned long long)(elapsed/60%60),(unsigned long long)(elapsed%60));text(values,345,306,18,0x86bdb4ff);
 quad(166,285,514,9,0x34454eff);if(progress_state.phase==0||progress_state.phase==4||!progress_state.total||cancel_pending){float phase=(now/1000%2400)/2400.f;float travel=phase<.5f?phase*2:(1-phase)*2;quad(166+travel*(514-96),285,96,9,0x86bdb4ff);}else{float ratio=progress_state.total?(float)((double)progress_state.bytes/progress_state.total):0;if(ratio>1)ratio=1;quad(166,285,514*ratio,9,0x86bdb4ff);}label(job.which==9?72:job.which==8&&progress_state.phase==5?59:20,166,343,.7f,0xf2f8ffff);}
 else{if(message_label>=0)label(message_label,166,217,.75f,0xf2f8ffff);else if(choosing_destination&&!message[0])label(45,166,217,.75f,0xf2f8ffff);else text(message,166,217,48,0xf2f8ffff);text(message+ (strlen(message)>48?48:strlen(message)),166,242,48,0xf2f8ffff);label(46,166,304,.65f,0x9daeb9ff);}}
 if(format_stage){quad(151,141,546,233,0x091321ff);label_align(60,173,676,151,.85f,0x86bdb4ff);
 char target[64];snprintf(target,sizeof target,"USB%03u  %.2f GiB",format_target.index,format_target.sectors*(double)format_target.sector_size/(1024.*1024.*1024.));text(target,173,188,42,0xf2f8ffff);
 if(format_stage==2){label_align(61,173,676,222,.75f,0xf2f8ffff);quad(176,264,203,38,format_exfat?0x17252fff:0x304950ff);quad(442,264,203,38,format_exfat?0x304950ff:0x17252fff);text("FAT32",217,270,5,0xf2f8ffff);text("exFAT",483,270,5,0xf2f8ffff);label(47,173,335,.6f,0x9daeb9ff);}
 else{label_align(62,173,676,222,.72f,0xf39b85ff);label_align(63,173,676,245,.72f,0xf39b85ff);label_align(64,173,475,272,.75f,0xf2f8ffff);text(format_exfat?"exFAT":"FAT32",520,273,5,0x86bdb4ff);quad(199,310,156,35,format_choice==0?0x304950ff:0x17252fff);quad(468,310,156,35,format_choice==1?0x304950ff:0x17252fff);label_center(49,277,312,.85f,0xf2f8ffff);label_center(50,546,312,.85f,0xf2f8ffff);}}
 if(startup_pending){quad(213,192,422,110,0x091321ff);label_center(41,424,222,.8f,0x86bdb4ff);}
 if(paste_dialog){
 quad(150,180,548,154,0x091321ff);
 label_center(73,424,195,.92f,0xf2f8ffff);
 if(paste_conflict)label_center(74,424,229,.89f,0xf39b85ff);
 quad(paste_choice?448:242,265,158,42,0x304950ff);
 label_center(49,321,269,.85f,0xf2f8ffff);label_center(50,527,269,.85f,0xf2f8ffff);
 }
 if(exit_confirm){quad(213,182,422,164,0x091321ff);label_align(48,236,612,196,.85f,0xf2f8ffff);
 quad(242,254,158,42,exit_choice==0?0x304950ff:0x17252fff);quad(446,254,158,42,exit_choice==1?0x304950ff:0x17252fff);
 label_center(49,321,258,.85f,exit_choice==0?0x86bdb4ff:0x9daeb9ff);label_center(50,525,258,.85f,exit_choice==1?0x86bdb4ff:0x9daeb9ff);label(47,238,308,.55f,0x9daeb9ff);}
 tiny3d_Flip();tiny3d_WaitRSX();rendered_frames++;}
/* Worker callbacks never draw or touch controller/system callbacks. */
static int progress_cb(const af_progress*p,void*u){(void)u;u64 now=(u64)sysGetSystemTime();
 job_lock();job.progress=*p;job.progress.name=NULL;snprintf(job.name,sizeof job.name,"%s",p->name?p->name:"");int stop=job.cancel;job_unlock();
 /* Close logging before starting the native query. Never do disk I/O while
  * a cancelled/timed-out query might still hold a filesystem resource. */
 if(p->phase==4&&job.logfd>=0){const char*line="SPACE QUERY BEGIN\n";af_write(job.logfd,line,strlen(line));af_close(job.logfd);job.logfd=-1;}
 if(job.logfd>=0&&(p->phase!=job.logphase||now-job.logtime>=1000000)){
  char line[256];int n=snprintf(line,sizeof line,"phase=%d bytes=%llu files=%llu name=%.140s\n",p->phase,(unsigned long long)p->bytes,(unsigned long long)p->files,p->name?p->name:"");
  if(n>0)af_write(job.logfd,line,(size_t)n);job.logphase=p->phase;job.logtime=now;
 }
#ifdef AF_GUI_FILES_PROBE
 if(job.which==6&&strstr(job.output,"/cancel.bin")&&p->phase==1&&p->bytes>=AF_BLOCK)stop=1;
#endif
 return stop;}
static void run_job(void*arg){(void)arg;
 if(job.which==9||job.which==10){int rc=job.which==10?af_usb_format_scan(&format_target,progress_cb,NULL,&job.result):af_usb_format(&format_target,format_exfat,progress_cb,NULL,&job.result);job_lock();job.rc=rc;job.done=1;job_unlock();sysThreadExit(0);return;}
 /* Only this worker uses the filesystem while a job is active. */
 af_unlink(APPDIR "/last-job-result.log");af_unlink(APPDIR "/last-job.log");job.logfd=af_open(APPDIR "/last-job.log",1);job.logphase=-1;job.logtime=0;
 if(job.logfd>=0){char line[128];int n=snprintf(line,sizeof line,"START operation=%d\n",job.which);af_write(job.logfd,line,(size_t)n);}
 int rc;if(job.which==0)rc=af_extract(job.source,job.output,progress_cb,NULL,&job.result);
 else if(job.which==1)rc=af_test(job.source,progress_cb,NULL,&job.result);
 else if(job.which==6)rc=af_paste(job.source,job.output,progress_cb,NULL,&job.result,0,replace_job);
 else if(job.which==8)rc=af_paste(job.source,job.output,progress_cb,NULL,&job.result,1,replace_job);
 else if(job.which==7)rc=af_rename_item(job.source,job.output,&job.result);
 else{const char*formats[]={"zip","7z","tgz","tar"};rc=af_pack(job.source,job.output,formats[job.which-2],progress_cb,NULL,&job.result);}
 if(job.logfd<0&&!af_space_pending()){af_unlink(APPDIR "/last-job-result.log");job.logfd=af_open(APPDIR "/last-job-result.log",1);}
 if(job.logfd>=0){char line[640];int n=snprintf(line,sizeof line,"FINISH rc=%d bytes=%llu files=%llu error=%s\n",rc,(unsigned long long)job.result.bytes,(unsigned long long)job.result.files,job.result.error);af_write(job.logfd,line,(size_t)n);af_close(job.logfd);job.logfd=-1;}
 job_lock();job.rc=rc;job.done=1;job_unlock();sysThreadExit(0);
}
static void cancel_job(void){job_lock();job.cancel=1;job_unlock();}
/* UI polling continues during header scanning, decoder work and filesystem I/O. */
static int start_job(int,const char*,const char*);
static void service_job(void){u64 now=(u64)sysGetSystemTime();af_result result;int done,rc;
 job_lock();progress_state=job.progress;snprintf(current_name,sizeof current_name,"%s",job.name);done=job.done;rc=job.rc;cancel_pending=job.cancel;if(done)result=job.result;job_unlock();
 int changed=progress_state.phase!=last_phase;status=job.which==9?65:job.which==10?71:progress_state.phase==4?37:job.which==7?53:(job.which==6||job.which==8)&&progress_state.phase==1?54:job.which==8&&progress_state.phase==5?59:14+progress_state.phase;if(cancel_pending&&!(job.which==8&&progress_state.phase==5)&&!(job.which==9&&progress_state.phase==6))status=38;
 if(changed){last_phase=progress_state.phase;last_speed_us=now;last_speed_bytes=progress_state.bytes;speed_mib=0;}
 if(progress_state.phase==0||progress_state.phase==4)speed_mib=0;
 else if(now-last_speed_us>=500000&&progress_state.bytes>=last_speed_bytes){double sample=(progress_state.bytes-last_speed_bytes)*1000000.0/(now-last_speed_us)/(1024.*1024.);speed_mib=speed_mib?speed_mib*.6+sample*.4:sample;last_speed_bytes=progress_state.bytes;last_speed_us=now;}
 if(done){u64 returned=0;sysThreadJoin(worker,&returned);busy=0;
 if(job.which==10){if(!rc){status=13;format_stage=2;format_exfat=0;format_choice=1;}else{status=19;message_label=strstr(result.error,"No USB")?70:strstr(result.error,"only")?67:68;snprintf(message,sizeof message,"%s",result.error);}return;}
 if(job.which==9){status=rc?19:18;message_label=rc?68:69;snprintf(message,sizeof message,"%s",result.error);clipboard[0]=0;clipboard_cut=0;af_storage_init();for(int k=0;k<2;k++){strcpy(panes[k].path,"/");panes[k].offset=0;refresh(&panes[k]);}hdd_query_next=0;usb_query_next=(u64)sysGetSystemTime()+2000000;return;}
int cancelled=rc&&((cancel_pending&&!(job.which==8&&progress_state.phase==5))||strstr(result.error,"cancel")||strstr(result.error,"Cancel"));status=cancelled?26:rc?19:18;message_label=cancelled?26:rc?-1:18;if(job.which==8&&!rc){clipboard[0]=0;clipboard_cut=0;}if(job.which==7&&!rc&&!strcmp(clipboard,job.source))snprintf(clipboard,sizeof clipboard,"%s",job.output);snprintf(message,sizeof message,"%s",rc?result.error:"Operation completed");if(job.which!=1){hdd_free_valid=0;hdd_query_next=0;if(!af_space_pending()){refresh(&panes[1]);if(job.which==6||job.which==7||job.which==8)refresh(&panes[0]);}}
#ifdef AF_GUI_FILES_PROBE
  af_info check;
  if(files_probe_step==0){if(rc||result.bytes!=1048576){printf("FILES_PROBE copy FAIL\n");quit=1;}else{printf("FILES_PROBE worker copy PASS\n");files_probe_step=1;start_job(7,"/dev_hdd0/af-files-probe/chosen/sample.iso","/dev_hdd0/af-files-probe/chosen/renamed.pkg");}}
  else if(files_probe_step==1){if(rc||af_stat("/dev_hdd0/af-files-probe/chosen/renamed.pkg",&check)||check.size!=1048576||!af_stat("/dev_hdd0/af-files-probe/chosen/sample.iso",&check)){printf("FILES_PROBE rename FAIL\n");quit=1;}else{printf("FILES_PROBE worker rename PASS\n");files_probe_step=2;start_job(6,"/dev_hdd0/af-files-probe/sample.iso","/dev_hdd0/af-files-probe/chosen/cancel.bin");}}
  else{printf("FILES_PROBE cancellation %s\n",rc&&!af_stat("/dev_hdd0/af-files-probe/chosen/cancel.bin",&check)?"FAIL":rc?"PASS":"FAIL");quit=1;}fflush(stdout);
#endif
#if defined(AF_GUI_PROBE) || defined(AF_GUI_DEST_PROBE) || defined(AF_GUI_SPACE_PROBE)
  printf("GUI_PROBE rc=%d bytes=%llu files=%llu error=%s\n",rc,(unsigned long long)result.bytes,(unsigned long long)result.files,result.error);fflush(stdout);quit=1;
#endif
 }}
static int start_job(int which,const char*source,const char*output){/* Archive preflight may reuse the completed native query context. */hdd_query_active=0;memset(&job,0,sizeof job);job.which=which;job.logfd=-1;snprintf(job.source,sizeof job.source,"%s",source);if(output)snprintf(job.output,sizeof job.output,"%s",output);
 busy=1;menu=-1;message[0]=0;message_label=-1;memset(&progress_state,0,sizeof progress_state);current_name[0]=0;
 operation_start_us=(u64)sysGetSystemTime();last_speed_us=operation_start_us;last_phase=-1;speed_mib=0;cancel_pending=0;
 if(sysThreadCreate(&worker,run_job,NULL,1100,0x200000,THREAD_JOINABLE,"ArchiveFlow archive")){busy=0;status=19;snprintf(message,sizeof message,"Cannot start archive worker");return -1;}return 0;}
static int make_output(char*out,const char*name,const char*suffix){panel*dest=&panes[1];for(unsigned i=0;i<10000;i++){if(snprintf(out,AF_PATH,"%s%s%s-%04u%s",dest->path,dest->path[strlen(dest->path)-1]=='/'?"":"/",name,i,suffix)>=AF_PATH)return -1;af_info st;if(af_stat(out,&st))return 0;}return -1;}
static void begin_rename(panel*,const char*);
static void action(int which){message_label=-1;panel*p=&panes[active];if(which==7){if(!clipboard[0]){menu=-1;status=19;message[0]=0;message_label=57;return;}if(!af_destination_writable(p->path)){menu=-1;status=19;message_label=45;message[0]=0;return;}const char*name=strrchr(clipboard,'/');name=name?name+1:clipboard;char output[AF_PATH];if(snprintf(output,sizeof output,"%s%s%s",p->path,p->path[strlen(p->path)-1]=='/'?"":"/",name)>=AF_PATH)goto path_error;af_info conflict;replace_job=0;
 paste_conflict=!af_stat(output,&conflict);{
  snprintf(paste_path,sizeof paste_path,"%s",output);
  paste_dialog=1;paste_choice=1;menu=-1;return;
 }
 }if(!p->count)return;char source[AF_PATH],out[AF_PATH];item*it=&p->items[p->selected];if(snprintf(source,sizeof source,"%s%s%s",p->path,p->path[strlen(p->path)-1]=='/'?"":"/",it->name)>=AF_PATH)return;
 if(which==6||which==9){if(which==9&&!af_destination_writable(p->path)){menu=-1;status=19;message[0]=0;message_label=45;return;}clipboard_cut=which==9;snprintf(clipboard,sizeof clipboard,"%s",source);menu=-1;status=13;return;}
 if(which==8){begin_rename(p,source);return;}
 if(which==0){snprintf(pending_source,sizeof pending_source,"%s",source);choosing_destination=1;active=1;menu=-1;status=13;message_label=-1;panes[1].offset=0;refresh(&panes[1]);return;}
 else if(which!=1){const char*ext[]={".zip",".7z",".tar.gz",".tar"};if(make_output(out,"Archive",ext[which-2]))goto path_error;}
 start_job(which,source,which==1?NULL:out);return;
path_error:menu=-1;status=19;snprintf(message,sizeof message,"Destination path too long");}
static void cancel_destination(void){choosing_destination=0;pending_source[0]=0;active=0;refresh(&panes[1]);}
static void confirm_destination(void){
 char output[AF_PATH];if(!af_destination_writable(panes[1].path)){status=19;message[0]=0;return;}
 if(make_output(output,"Extracted","")){status=19;snprintf(message,sizeof message,"Cannot create a new extraction folder here");return;}
 choosing_destination=0;active=0;start_job(0,pending_source,output);pending_source[0]=0;
}
static int utf8_initial(const char*s,u16*out){unsigned n=0;while(*s&&n<254){unsigned c=(unsigned char)*s++;if(c>=128){unsigned extra=c<224?1:c<240?2:3;c&=extra==1?31:extra==2?15:7;while(extra--){unsigned d=(unsigned char)*s;if((d&192)!=128)return -1;s++;c=(c<<6)|(d&63);}}if(c>0x10ffff||(c>=0xd800&&c<=0xdfff))return -1;if(c>0xffff){if(n>252)return -1;c-=0x10000;out[n++]=0xd800+(c>>10);out[n++]=0xdc00+(c&1023);}else out[n++]=(u16)c;}if(*s)return -1;out[n]=0;return 0;}
static int utf16_name(const u16*in,char*out,size_t capacity){size_t n=0;for(unsigned i=0;i<255&&in[i];i++){unsigned c=in[i];if(c>=0xd800&&c<=0xdbff){unsigned low=in[++i];if(low<0xdc00||low>0xdfff)return -1;c=0x10000+((c-0xd800)<<10)+(low-0xdc00);}else if(c>=0xdc00&&c<=0xdfff)return -1;
 unsigned size=c<128?1:c<2048?2:c<65536?3:4;if(n+size>=capacity)return -1;if(size==1)out[n++]=(char)c;else{out[n++]=(char)((size==2?192:size==3?224:240)|(c>>(6*(size-1))));for(unsigned j=size-1;j;j--)out[n++]=(char)(128|((c>>(6*(j-1)))&63));}}
 out[n]=0;if(!n||!strcmp(out,".")||!strcmp(out,"..")||strpbrk(out,"/\\:"))return -1;for(size_t i=0;i<n;i++)if((unsigned char)out[i]<32)return -1;return 0;}
static void begin_rename(panel*p,const char*source){menu=-1;if(!af_destination_writable(p->path)){status=19;snprintf(message,sizeof message,"Rename requires a writable folder");return;}
 const char*name=strrchr(source,'/');name=name?name+1:source;if(utf8_initial(name,osk_initial)){status=19;snprintf(message,sizeof message,"Filename exceeds keyboard limits");return;}
 if(sysMemContainerCreate(&osk_container,4*1024*1024)){status=19;snprintf(message,sizeof message,"Cannot allocate system keyboard");return;}
 memset(&osk_params,0,sizeof osk_params);memset(&osk_input,0,sizeof osk_input);memset(&osk_result,0,sizeof osk_result);memset(osk_text,0,sizeof osk_text);osk_result.res=OSK_CANCELED;
 osk_params.allowedPanels=OSK_PANEL_TYPE_ALPHABET|OSK_PANEL_TYPE_NUMERAL;osk_params.firstViewPanel=OSK_PANEL_TYPE_ALPHABET;osk_params.prohibitFlags=OSK_PROHIBIT_RETURN;osk_input.message=(u16*)(lang?u"الاسم الجديد":u"New name");osk_input.startText=osk_initial;osk_input.maxLength=255;
 oskSetInitialInputDevice(OSK_DEVICE_PAD);oskSetInitialKeyLayout(OSK_INITIAL_FULLKEY_PANEL);oskSetLayoutMode(OSK_LAYOUTMODE_HORIZONTAL_ALIGN_CENTER|OSK_LAYOUTMODE_VERTICAL_ALIGN_CENTER);
 if(oskLoadAsync(osk_container,&osk_params,&osk_input)){sysMemContainerDestroy(osk_container);status=19;snprintf(message,sizeof message,"Cannot open system keyboard");return;}
 snprintf(rename_source,sizeof rename_source,"%s",source);rename_pane=active;osk_active=1;osk_unloading=0;osk_finished=0;
}
static void finish_rename(void){sysMemContainerDestroy(osk_container);osk_active=0;osk_finished=0;if(quit||osk_result.res!=OSK_OK)return;char name[256],output[AF_PATH];
 if(utf16_name(osk_text,name,sizeof name)){status=19;message[0]=0;message_label=58;return;}
 const char*slash=strrchr(rename_source,'/');size_t parent=(size_t)(slash-rename_source);if(snprintf(output,sizeof output,"%.*s/%s",(int)parent,rename_source,name)>=AF_PATH){status=19;snprintf(message,sizeof message,"Rename path too long");return;}
 active=rename_pane;start_job(7,rename_source,output);
}
static void up(panel*p){p->offset=0;char*q=strrchr(p->path,'/');if(q&&q!=p->path){if(q[-1]==':')strcpy(p->path,"/");else{*q=0;size_t n=strlen(p->path);if(n&&p->path[n-1]==':'&&n+1<AF_PATH){p->path[n]='/';p->path[n+1]=0;}}}else strcpy(p->path,"/");refresh(p);}
static void open_selected(panel*p){if(!p->count||!p->items[p->selected].info.directory)return;char next[AF_PATH];if(snprintf(next,sizeof next,"%s%s%s",p->path,p->path[strlen(p->path)-1]=='/'?"":"/",p->items[p->selected].name)<AF_PATH){strcpy(p->path,next);p->offset=0;size_t n=strlen(p->path);if(n&&p->path[n-1]==':'&&n+1<AF_PATH){p->path[n]='/';p->path[n+1]=0;}refresh(p);}}
int main(int argc,const char**argv){(void)argc;(void)argv;boot_log_open();sys_mutex_attr_t mutex_attr;sysMutexAttrInitialize(mutex_attr);mutex_attr.attr_protocol=SYS_MUTEX_PROTOCOL_PRIO_INHERIT;if(sysMutexCreate(&job_mutex,&mutex_attr)){boot_mark("Job mutex creation failed\n");return 5;}boot_mark("Job mutex ready\n");setlocale(LC_ALL,"");printf("ArchiveFlow: Developed by SKZEZO; main entered\n");fflush(stdout);
 boot_mark("Starting Tiny3D\n");int init=tiny3d_Init(1024*1024);if(init){boot_mark("Tiny3D initialization failed\n");printf("ArchiveFlow: Tiny3D initialization failed: %d\n",init);return 4;}printf("ArchiveFlow: Tiny3D ready\n");fflush(stdout);ioPadInit(7);sysUtilRegisterCallback(0,on_system,NULL);
 boot_mark("Tiny3D ready; allocating atlas\n");texture=tiny3d_AllocTexture(1024*2048*4);if(!texture){boot_mark("Atlas allocation failed\n");return 1;}int fd=af_open(APPDIR "/ui-atlas.argb",0);if(fd<0){boot_mark("Atlas file open failed\n");return 2;}size_t remain=1024*2048*4;unsigned char*ptr=texture;
 while(remain){int64_t n=af_read(fd,ptr,remain>AF_BLOCK?AF_BLOCK:remain);if(n<=0){boot_mark("Atlas read failed\n");af_close(fd);return 3;}ptr+=n;remain-=(size_t)n;}af_close(fd);tex=tiny3d_TextureOffset(texture);
 strcpy(panes[0].path,"/");strcpy(panes[1].path,"/dev_hdd0/ArchiveFlow");
 boot_mark("Atlas loaded; drawing before storage scan\n");
 startup_pending=1;render();render();boot_mark("First frames submitted before storage scan\n");
 if(sysThreadCreate(&startup_thread,startup_storage,NULL,1200,0x100000,THREAD_JOINABLE,"ArchiveFlow startup")){
  startup_pending=0;status=19;message_label=-1;snprintf(message,sizeof message,"USB initialization could not start");boot_mark("Storage worker creation failed\n");
 }else boot_mark("Storage worker started\n");
 printf("ArchiveFlow: atlas loaded; entering render loop before storage scan\n");fflush(stdout);int first_frame=1;
 #ifdef AF_GUI_FILES_PROBE
 if(strcmp(file_type("FILE.PKG"),"PKG")||strcmp(file_type("track.bin"),"BIN")||strcmp(file_type("TRACK.CUE"),"CUE")||strcmp(file_type("game.iso"),"ISO")||strcmp(file_type("test.7Z"),"ARC"))return 50;
 panel*page_panel=&panes[0];strcpy(page_panel->path,"/dev_hdd0/af-files-probe/pages");page_panel->offset=0;refresh(page_panel);
 if(page_panel->count!=1024||!page_panel->overflow)return 56;uint64_t listed=(unsigned)page_panel->count;page_panel->offset=1024;refresh(page_panel);if(page_panel->count!=1024||!page_panel->overflow)return 57;listed+=page_panel->count;page_panel->offset=2048;refresh(page_panel);listed+=page_panel->count;if(listed!=2053||page_panel->overflow)return 58;page_panel->offset=0;printf("FILES_PROBE all-extension pagination 2053 items PASS\n");
 char name_check[256];if(utf8_initial("اسم.pkg",osk_initial)||utf16_name(osk_initial,name_check,sizeof name_check)||strcmp(name_check,"اسم.pkg"))return 51;
 if(utf16_name((const u16*)u"../invalid",name_check,sizeof name_check)==0)return 52;
 af_info missing;if(!af_stat("/ntfs7:/ArchiveFlow-nonexistent",&missing))return 53;
 printf("FILES_PROBE type classification, Unicode name roundtrip, invalid name and absent NTFS guard PASS\n");fflush(stdout);
 strcpy(panes[0].path,"/dev_hdd0/af-files-probe");strcpy(panes[1].path,"/dev_hdd0/af-files-probe/chosen");refresh(&panes[0]);refresh(&panes[1]);
 for(int i=0;i<panes[0].count;i++)if(!strcmp(panes[0].items[i].name,"sample.iso"))panes[0].selected=i;
 action(6);if(busy||strcmp(clipboard,"/dev_hdd0/af-files-probe/sample.iso"))return 54;active=1;action(7);if(!busy||job.which!=6)return 55;
 #endif
 #ifdef AF_GUI_DEST_PROBE
 strcpy(panes[0].path,"/dev_hdd0/af-dest-probe");strcpy(panes[1].path,"/dev_hdd0/af-dest-probe");refresh(&panes[0]);refresh(&panes[1]);
 for(int i=0;i<panes[0].count;i++)if(!strcmp(panes[0].items[i].name,"input.zip"))panes[0].selected=i;
 action(0);if(!choosing_destination||busy||strcmp(pending_source,"/dev_hdd0/af-dest-probe/input.zip"))return 9;
 cancel_destination();if(choosing_destination||busy||pending_source[0])return 10;
 action(0);strcpy(panes[1].path,"/");confirm_destination();if(status!=19||busy||!choosing_destination)return 11;
 if(af_destination_writable("/dev_flash")||af_destination_writable("/dev_hdd0/af-dest-probe/input.zip")||af_destination_writable("/ntfs0:/"))return 12;
 status=13;strcpy(panes[1].path,"/dev_hdd0/af-dest-probe");refresh(&panes[1]);
 for(int i=0;i<panes[1].count;i++)if(!strcmp(panes[1].items[i].name,"chosen"))panes[1].selected=i;
 open_selected(&panes[1]);if(strcmp(panes[1].path,"/dev_hdd0/af-dest-probe/chosen"))return 13;
 up(&panes[1]);if(strcmp(panes[1].path,"/dev_hdd0/af-dest-probe"))return 14;
 open_selected(&panes[1]);if(strcmp(panes[1].path,"/dev_hdd0/af-dest-probe/chosen"))return 15;
 /* Changing the source selection after opening the picker cannot change the job. */
 panes[0].selected=0;render();confirm_destination();
 if(!busy||choosing_destination||strcmp(job.source,"/dev_hdd0/af-dest-probe/input.zip")||strncmp(job.output,"/dev_hdd0/af-dest-probe/chosen/Extracted-",strlen("/dev_hdd0/af-dest-probe/chosen/Extracted-")))return 16;
 printf("DEST_PROBE picker/cancel/read-only/navigation/source snapshot PASS output=%s\n",job.output);fflush(stdout);
 #endif
 #ifdef AF_GUI_PROBE
 probe_memory memory;if(probe_memory_query(&memory))return 7;
 if(memory.available>64*1024*1024){u32 reserve=(memory.available-64*1024*1024)&~(1024*1024-1);if(sysMemoryAllocate(reserve,SYS_MEMORY_PAGE_SIZE_1M,&probe_reservation))return 8;}
 probe_memory_query(&memory);printf("GUI_PROBE available memory before worker=%u\n",memory.available);fflush(stdout);
 start_job(0,"/dev_hdd0/af-ui-probe/input.zip","/dev_hdd0/af-ui-probe/output");unsigned probe_frames=0;
#endif
 #ifdef AF_GUI_SPACE_PROBE
 u64 space_probe_started=(u64)sysGetSystemTime();int space_probe_checked=0;
#endif
 #ifdef AF_GUI_USB_PROBE
 int usb_probe_seen=0;uint64_t usb_probe_initial=0;u64 usb_probe_started=(u64)sysGetSystemTime();
#endif
 while(!quit||busy){sysUtilCheckCallback();unsigned b=buttons(),pressed=b&~last;last=b;
 if(osk_active){if(osk_finished)finish_rename();render();sysUsleep(10000);continue;}
 if(paste_dialog){
  int answer=af_confirm_input(pressed,&paste_choice);
  if(answer)paste_dialog=0;
  if(answer==1){replace_job=paste_conflict;start_job(clipboard_cut?8:6,clipboard,paste_path);}
  render();sysUsleep(10000);continue;
 }
 if((pressed&KEY_START)&&!exit_confirm){request_exit();pressed=0;}
 if(exit_confirm){exit_dialog_input(pressed);if(busy){if(quit&&!(job.which==9&&progress_state.phase==6))cancel_job();service_job();}render();if(quit&&!busy)break;sysUsleep(10000);continue;}
 if(quit&&!busy)break;
 if(startup_pending){
  if(!startup_done){render();sysUsleep(10000);continue;}
  __sync_synchronize();u64 thread_result=0;sysThreadJoin(startup_thread,&thread_result);startup_pending=0;
  boot_mark("Storage initialization completed\n");af_info st;if(af_stat(panes[1].path,&st))af_mkdir(panes[1].path);
  refresh(&panes[0]);refresh(&panes[1]);boot_mark("Storage panels ready\n");
 }
#ifdef AF_GUI_STARTUP_PROBE
 if(rendered_frames>=8){boot_mark("STARTUP_PROBE PASS: rendered before USB and reached normal UI\n");quit=1;continue;}
#endif
 service_usb();service_hdd_space();
 if(format_requested&&(pressed&KEY_CIRCLE)){format_requested=0;pressed=0;}
 if(format_requested&&!busy&&!af_space_pending()&&!af_usb_presence_pending()){format_requested=0;menu=-1;choosing_destination=0;start_job(10,"USB",NULL);}
 if(format_stage){if(format_stage==2){if(pressed&KEY_CIRCLE)format_stage=0;else if(pressed&0xf000)format_exfat^=1;else if(pressed&KEY_CROSS){format_stage=3;format_choice=1;}}
 else{int rc=af_confirm_input(pressed,&format_choice);if(rc){format_stage=0;if(rc==1)start_job(9,"USB",NULL);}}
 render();sysUsleep(10000);continue;}
 if((pressed&KEY_R2)&&!busy&&!format_requested&&menu<0&&!choosing_destination&&(status==13||status==18||status==19||status==26)){format_requested=1;pressed=0;}

#ifdef AF_GUI_USB_PROBE
 if(!usb_probe_seen&&usb_test_refreshes&&usb_signature){
  if(strcmp(panes[0].path,"/")||strcmp(panes[1].path,"/dev_hdd0/ArchiveFlow"))return 40;
  int found=-1;for(int i=0;i<panes[0].count;i++)if(!strcmp(panes[0].items[i].name,"dev_usb000"))found=i;
  if(found<0)return 41;panes[0].selected=found;open_selected(&panes[0]);
  int file=0;for(int i=0;i<panes[0].count;i++)if(!strcmp(panes[0].items[i].name,"auto-usb.txt"))file=1;
  if(!file)return 42;usb_probe_seen=1;usb_probe_initial=usb_signature;printf("USB_AUTO native insertion and file listing PASS\n");fflush(stdout);
 }
 if(usb_probe_seen&&usb_test_refreshes>=2&&usb_signature!=usb_probe_initial&&!strcmp(panes[0].path,"/")){
  if(strcmp(panes[1].path,"/dev_hdd0/ArchiveFlow"))return 43;
  printf("USB_AUTO native removal, root fallback and destination retention PASS\n");fflush(stdout);quit=1;break;
 }
 if((u64)sysGetSystemTime()-usb_probe_started>60000000)return 44;
#endif
#ifdef AF_GUI_SPACE_PROBE
 if(!space_probe_checked&&((hdd_free_valid&&!hdd_query_active)
#ifdef AF_GUI_SPACE_DELAY_PROBE
 ||(hdd_query_active&&(u64)sysGetSystemTime()-space_probe_started>3200000)
#endif
 )){
#ifndef AF_GUI_SPACE_DELAY_PROBE
  if(!hdd_free_bytes)return 30;
  printf("SPACE_DISPLAY bytes=%llu frames=%llu PASS\n",(unsigned long long)hdd_free_bytes,(unsigned long long)rendered_frames);
#else
  if(hdd_free_valid||!af_space_pending()||rendered_frames<2)return 31;
  printf("SPACE_DISPLAY delayed query remains responsive; unknown is not zero; frames=%llu PASS\n",(unsigned long long)rendered_frames);
#endif
  request_exit();if(exit_choice!=1)return 32;exit_dialog_input(KEY_CROSS);if(quit||exit_confirm)return 33;
  request_exit();exit_dialog_input(KEY_CIRCLE);if(quit||exit_confirm)return 34;
  request_exit();exit_dialog_input(KEY_LEFT);if(exit_choice!=0)return 35;render();exit_dialog_input(KEY_CROSS);if(!quit||exit_confirm)return 36;
  printf("EXIT_DIALOG default No / No / Circle / Yes PASS\n");fflush(stdout);space_probe_checked=1;
#ifdef AF_GUI_SPACE_DELAY_PROBE
  break;
#else
  quit=0;strcpy(panes[1].path,"/dev_hdd0/af-dest-probe/chosen");char output[AF_PATH];if(make_output(output,"Extracted",""))return 37;
  start_job(0,"/dev_hdd0/af-dest-probe/input.zip",output);
#endif
 }
 if((u64)sysGetSystemTime()-space_probe_started>15000000)return 38;
#endif
 if(busy){if(((pressed&KEY_CIRCLE)||quit)&&!(job.which==9&&progress_state.phase==6))cancel_job();service_job();
#ifdef AF_GUI_PROBE
  if(busy&&++probe_frames%120==0){printf("GUI_PROBE heartbeat polls=%u frames=%llu phase=%d bytes=%llu\n",probe_frames,(unsigned long long)rendered_frames,progress_state.phase,(unsigned long long)progress_state.bytes);fflush(stdout);}
#ifdef AF_GUI_CANCEL_PROBE
  if(busy&&probe_frames==30){printf("GUI_PROBE requesting cancellation\n");cancel_job();}
#endif
#endif
  u64 frame_time=(u64)sysGetSystemTime();if(!busy||frame_time-last_frame_us>=100000){last_frame_us=frame_time;render();}sysUsleep(10000);continue;}
 if(af_space_pending()){if(pressed&KEY_SELECT)lang^=1;if(pressed&KEY_CIRCLE)status=13;render();sysUsleep(10000);continue;}
 if(pressed&KEY_SELECT)lang^=1;
 if((pressed&KEY_SQUARE)&&!busy&&menu<0&&status==13&&!choosing_destination){hdd_query_next=0;panes[0].offset=panes[1].offset=0;af_storage_init();strcpy(panes[0].path,"/");strcpy(panes[1].path,"/dev_hdd0/ArchiveFlow");refresh(&panes[0]);refresh(&panes[1]);}
 if(status==18||status==19||status==26){if(pressed&KEY_CIRCLE)status=13;}
 else if(menu>=0){if(pressed&KEY_UP)menu=(menu+9)%10;if(pressed&KEY_DOWN)menu=(menu+1)%10;if(pressed&KEY_CIRCLE)menu=-1;if(pressed&KEY_CROSS)action(menu);}
 else{
 if(choosing_destination){
  if(pressed&KEY_L1){cancel_destination();}
  else if(pressed&KEY_SQUARE){strcpy(panes[1].path,"/");panes[1].offset=0;refresh(&panes[1]);}
  else if(pressed&KEY_TRIANGLE){confirm_destination();render();continue;}
 }else{if(pressed&KEY_L1)active=0;if(pressed&KEY_R1)active=1;}
 panel*p=&panes[active];
 if(pressed&KEY_UP){if(p->selected>0)p->selected--;else if(p->offset){p->offset=p->offset>=MAX_ITEMS?p->offset-MAX_ITEMS:0;refresh(p);if(p->count)p->selected=p->count-1;}}
 if(pressed&KEY_DOWN){if(p->selected+1<p->count)p->selected++;else if(p->overflow){p->offset+=MAX_ITEMS;refresh(p);}}
 if(pressed&KEY_CIRCLE){if(choosing_destination&&!strcmp(p->path,"/"))cancel_destination();else up(p);}if(pressed&KEY_CROSS)open_selected(p);
 if((pressed&KEY_TRIANGLE)&&!choosing_destination&&(p->count||clipboard[0]))menu=0;}
 render();if(first_frame){printf("ArchiveFlow: first frame submitted\n");fflush(stdout);first_frame=0;}sysUsleep(1000);}
 boot_mark("Exiting normally\n");if(boot_fd>=0){sysLv2FsClose(boot_fd);boot_fd=-1;}if(startup_pending)sysProcessExit(0);
 if(!af_space_pending()&&!af_usb_presence_pending())af_storage_shutdown();sysUtilUnregisterCallback(0);ioPadEnd();sysMutexDestroy(job_mutex);
#ifdef AF_GUI_PROBE
 if(probe_reservation)sysMemoryFree(probe_reservation);
#endif
 return 0;}
