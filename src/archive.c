#include "af.h"
#ifdef AF_HOST_ABI
#include "archive_api.h"
#else
#include <archive.h>
#include <archive_entry.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <limits.h>
#include <strings.h>

/* Volumes form one seekable 64-bit stream; only one handle stays open. */
#define AF_VOLUMES 999
typedef struct {int fd,split,volume,volumes,digits,offset;uint64_t position,length,ends[AF_VOLUMES];char source[AF_PATH];unsigned char*buffer;af_notify f;void*u;af_result*r;int phase;uint64_t total;char name[AF_PATH];} reader;
static int notify(af_notify,void*,af_result*,uint64_t,int,const char*);
static int fail(af_result*r,const char*s){snprintf(r->error,sizeof r->error,"%s",s?s:"Archive error");return -1;}
static int afail(af_result*r,struct archive*a){
 if(r->error[0])return -1;const char*s=archive_error_string(a);
 if(s&&(strstr(s,"memory")||strstr(s,"Memory")))
  return fail(r,"7z/decoder needs more memory than available. Repack on PC with a smaller dictionary (e.g. 16 MiB). Archive size alone is not the memory requirement.");
 return fail(r,s);
}
static void volume_name(reader*r,int i,char*p){snprintf(p,AF_PATH,"%s",r->source);if(r->split){
 unsigned n=(unsigned)i+1;
 for(int k=r->digits;k;--k){p[r->offset+k-1]='0'+n%10;n/=10;}
}}
static int rar_parts(const char*p,size_t n){
 if(n<10||strcasecmp(p+n-4,".rar"))return 0;
 size_t end=n-4,start=end;
 while(start&&isdigit((unsigned char)p[start-1]))start--;
 if(start<5||start==end||strncasecmp(p+start-5,".part",5))return 0;
 for(size_t k=start;k<end-1;k++)if(p[k]!='0')return 0;
 return p[end-1]=='1'?(int)(end-start):0;
}
static int volume_open(reader*r,int i){
 if(i==r->volume&&r->fd>=0)return 0;
 if(r->fd>=0)af_close(r->fd);r->fd=-1;r->volume=-1;
 char path[AF_PATH];volume_name(r,i,path);r->fd=af_open(path,0);
 if(r->fd<0)return fail(r->r,"Cannot open archive volume: missing part or disconnected device");r->volume=i;return 0;
}
static int reader_init(reader*r,const char*p){
 snprintf(r->source,sizeof r->source,"%s",p);r->fd=-1;r->volume=-1;
 size_t len=strlen(p);r->digits=rar_parts(p,len);
 if(r->digits){r->offset=(int)len-4-r->digits;r->split=2;}
 else if(len>=4&&!strcmp(p+len-4,".001")){r->split=1;r->digits=3;r->offset=(int)len-3;}
 r->volumes=1;
 if(r->split){r->volumes=0;for(int i=0;i<AF_VOLUMES;i++){
  if(notify(r->f,r->u,r->r,r->total,r->phase,p))return -1;
  if(r->split==2 && ((i==9&&r->digits==1)||(i==99&&r->digits==2))){
   if(strlen(r->source)+1>=AF_PATH)return fail(r->r,"Volume path too long");
   char *q=r->source+r->offset+r->digits;
   memmove(q+1,q,strlen(q)+1);r->digits++;
  }
  char part[AF_PATH];af_info st;volume_name(r,i,part);
  if(af_stat(part,&st)){if(!i)return fail(r->r,"Cannot find first archive volume (.001)");break;}
  if(st.directory||st.link||!st.size||st.size>(uint64_t)INT64_MAX-r->length)return fail(r->r,"Invalid archive volume size");
  r->length+=st.size;r->ends[r->volumes++]=r->length;
 }}
 if(!r->split){af_info info;if(!af_stat(p,&info)&&info.size<=INT64_MAX)r->length=info.size;}
 return volume_open(r,0);
}
static ssize_t read_cb(struct archive*a,void*v,const void**b){(void)a;reader*r=v;*b=r->buffer;
 if(notify(r->f,r->u,r->r,r->total,r->phase,r->name))return -1;
 size_t ask=AF_BLOCK;
 if(r->split){
  if(r->position==r->length)return 0;
  int i=0;while(i<r->volumes-1&&r->position>=r->ends[i])i++;
  if(i!=r->volume&&volume_open(r,i))return -1;
  uint64_t left=r->ends[i]-r->position;if(left<ask)ask=(size_t)left;
 }
 int64_t n=af_read(r->fd,r->buffer,ask);
 if(n<0||(r->split&&n==0&&r->position<r->length)){fail(r->r,"Archive read failed: incomplete volume or disconnected device");return -1;}
 if(n>0)r->position+=(uint64_t)n;return (ssize_t)n;
}
static int64_t seek_cb(struct archive*a,void*v,int64_t o,int w){(void)a;reader*r=v;
 if(notify(r->f,r->u,r->r,r->total,r->phase,r->name))return -1;
 if(!r->split){int64_t pos=af_seek(r->fd,o,w);if(pos<0)fail(r->r,"Archive 64-bit seek failed");else r->position=(uint64_t)pos;return pos;}
 uint64_t base=w==SEEK_SET?0:w==SEEK_CUR?r->position:w==SEEK_END?r->length:UINT64_MAX,target;
 if(base>INT64_MAX)return -1;
 if(o<0){uint64_t magnitude=(uint64_t)(-(o+1))+1;if(magnitude>base)return -1;target=base-magnitude;}
 else {if((uint64_t)o>INT64_MAX-base)return -1;target=base+(uint64_t)o;}
 if(target>r->length){fail(r->r,"archive volume missing or truncated: keep every numbered part in the same folder");return -1;}
 int i=0;while(i<r->volumes-1&&target>=r->ends[i])i++;
 if(volume_open(r,i))return -1;uint64_t start=i?r->ends[i-1]:0;
 if(af_seek(r->fd,(int64_t)(target-start),SEEK_SET)<0)return fail(r->r,"archive volume seek failed");
 r->position=target;return (int64_t)target;
}
/* Avoid reading entire stored payloads merely to skip them. */
static int64_t skip_cb(struct archive*a,void*v,int64_t n){
 reader*r=v;
 if(n<=0||r->split==2||r->position>=r->length)return 0;
 uint64_t left=r->length-r->position;
 if((uint64_t)n>left)n=(int64_t)left;
 return seek_cb(a,v,n,SEEK_CUR)<0?-1:n;
}
static uint64_t le_value(const unsigned char*b,int n){
 uint64_t v=0;while(n)v=(v<<8)|b[--n];return v;
}
static int read_at(int fd,uint64_t pos,unsigned char*b,size_t n){
 if(pos>INT64_MAX||af_seek(fd,(int64_t)pos,SEEK_SET)!=(int64_t)pos)return -1;
 while(n){int64_t k=af_read(fd,b,n);if(k<=0||(uint64_t)k>n)return -1;b+=k;n-=(size_t)k;}
 return 0;
}
/* Recovery requires a complete, single-disk end record and a local header at zero.
 * Keep the declared entry count independent of the decoder's EOF decision. */
static uint64_t zip_count(const char*src){
 af_info st;if(af_stat(src,&st)||st.size<22||st.size>INT64_MAX)return 0;
 int fd=af_open(src,0);if(fd<0)return 0;
 size_t n=st.size>65577?65577:(size_t)st.size;
 unsigned char*b=malloc(n),head[56];uint64_t count=0;
 if(!b||read_at(fd,0,head,4)||memcmp(head,"PK\003\004",4)||read_at(fd,st.size-n,b,n))goto done;
 for(int i=(int)n-22;i>=0;i--){
  unsigned char*q=b+i;
  if(memcmp(q,"PK\005\006",4)||i+22+le_value(q+20,2)!=n)continue;
  if(le_value(q+4,4)||le_value(q+8,2)!=le_value(q+10,2))break;
  if(i>=20&&!memcmp(q-20,"PK\006\007",4)){
   if(le_value(q-16,4)||le_value(q-4,4)!=1||read_at(fd,le_value(q-12,8),head,56)||
      memcmp(head,"PK\006\006",4)||le_value(head+16,8)||le_value(head+24,8)!=le_value(head+32,8))break;
   count=le_value(head+32,8);
  }else if(le_value(q+10,2)!=65535)count=le_value(q+10,2);
  break;
 }
done: free(b);af_close(fd);return count;
}
static struct archive* open_reader(const char*p,reader*r,af_result*out,af_notify f,void*u,int phase,uint64_t total,int sequential){
 memset(r,0,sizeof *r);r->f=f;r->u=u;r->r=out;r->phase=phase;r->total=total;snprintf(r->name,sizeof r->name,"%s",p);if(strlen(p)>=AF_PATH){fail(out,"Source path too long");return NULL;}if(reader_init(r,p)){if(r->fd>=0)af_close(r->fd);if(!out->error[0])fail(out,"Cannot open source archive");return NULL;}
 r->buffer=malloc(AF_BLOCK);struct archive*a=archive_read_new();
 if(!r->buffer||!a){free(r->buffer);af_close(r->fd);if(a)archive_read_free(a);fail(out,"Not enough memory");return NULL;}
 if(archive_read_support_filter_none(a)<ARCHIVE_OK||archive_read_support_filter_gzip(a)<ARCHIVE_OK||archive_read_support_filter_bzip2(a)<ARCHIVE_OK||archive_read_support_filter_xz(a)<ARCHIVE_OK||archive_read_support_filter_lzma(a)<ARCHIVE_OK||archive_read_support_filter_compress(a)<ARCHIVE_OK||(sequential?archive_read_support_format_zip_streamable(a):archive_read_support_format_all(a))<ARCHIVE_OK||(!sequential&&archive_read_set_seek_callback(a,seek_cb)<ARCHIVE_OK)||archive_read_open2(a,r,NULL,read_cb,sequential?NULL:skip_cb,NULL)<ARCHIVE_OK){afail(out,a);archive_read_free(a);free(r->buffer);af_close(r->fd);return NULL;}return a;
}
static void close_reader(struct archive*a,reader*r){archive_read_free(a);af_close(r->fd);free(r->buffer);}
int af_safe_name(const char*p){
 if(!p||!*p||*p=='/'||*p=='\\'||strlen(p)>=AF_PATH-64)return 0;
 const char*q=p;while(*q){const char*s=q;while(*q&&*q!='/'){if(*q=='\\'||*q==':'||(unsigned char)*q<32)return 0;q++;}
 size_t n=(size_t)(q-s);if(!n||(n==1&&s[0]=='.')||(n==2&&s[0]=='.'&&s[1]=='.'))return 0;
 if(*q)q++;}return 1;
}
static int entry_ok(struct archive_entry*e,af_result*r){unsigned t=archive_entry_filetype(e);
 if(!af_safe_name(archive_entry_pathname(e)))return fail(r,"Unsafe archive path refused");
 if(archive_entry_symlink(e)||archive_entry_hardlink(e)||(t!=AE_IFREG&&t!=AE_IFDIR))return fail(r,"Links and special files are not supported");
 if(archive_entry_size(e)<0)return fail(r,"Unknown/negative entry size refused");
 if(t==AE_IFDIR&&archive_entry_size(e)!=0)return fail(r,"Directory entry contains data");return 0;
}
static int notify(af_notify f,void*u,af_result*r,uint64_t total,int phase,const char*n){af_progress p={r->bytes,total,r->files,phase,n};if(f&&f(&p,u))return fail(r,"Cancelled");return 0;}
static int scan(const char*src,af_notify f,void*u,af_result*r){reader rd;struct archive*a=open_reader(src,&rd,r,f,u,0,0,0);if(!a)return -1;struct archive_entry*e;int status,rc=0;
 while((status=archive_read_next_header(a,&e))==ARCHIVE_OK){if(entry_ok(e,r)){rc=-1;break;}uint64_t n=(uint64_t)archive_entry_size(e);
 if(UINT64_MAX-r->bytes<n||++r->files==0){rc=fail(r,"Archive totals/entry limit exceeded");break;}
 snprintf(rd.name,sizeof rd.name,"%s",archive_entry_pathname(e));r->bytes+=n;if(n>r->largest)r->largest=n;if(notify(f,u,r,0,0,archive_entry_pathname(e))){rc=-1;break;}
 if(archive_read_data_skip(a)<ARCHIVE_OK){rc=afail(r,a);break;}}
 if(!rc&&status!=ARCHIVE_EOF)rc=afail(r,a);close_reader(a,&rd);return rc;}
static int parents(char*p,af_result*r){char*q=p+1;for(;*q;q++)if(*q=='/'){*q=0;af_info st;
 if(af_stat(p,&st)){if(af_mkdir(p)){*q='/';return fail(r,"Cannot create directory");}}
 else if(!st.directory||st.link){*q='/';return fail(r,"Destination component is not a directory");}*q='/';}return 0;}
static int all_write(int fd,const void*b,size_t n){const unsigned char*p=b;while(n){int64_t k=af_write(fd,p,n);if(k<=0||(uint64_t)k>n)return -1;p+=k;n-=(size_t)k;}return 0;}
static int process(const char*src,const char*dst,af_notify f,void*u,af_result*r,uint64_t budget,int fat,uint64_t expected){uint64_t total=r->bytes;r->bytes=0;r->files=0;reader rd;struct archive*a=open_reader(src,&rd,r,f,u,dst?1:2,total,expected!=0);if(!a)return -1;unsigned char*b=malloc(AF_BLOCK);if(!b){close_reader(a,&rd);return fail(r,"Not enough memory");}
 struct archive_entry*e;int status=ARCHIVE_EOF,rc=0;
 while((status=archive_read_next_header(a,&e))==ARCHIVE_OK){if(entry_ok(e,r)){rc=-1;break;}int known=archive_entry_size_is_set(e);const char*name=archive_entry_pathname(e);snprintf(rd.name,sizeof rd.name,"%s",name);char path[AF_PATH];int fd=-1;
 if(r->files==UINT64_MAX){rc=fail(r,"Archive entry limit exceeded");break;}
 if((uint64_t)archive_entry_size(e)>r->largest)r->largest=(uint64_t)archive_entry_size(e);
 if(dst&&fat&&r->largest>AF_FAT32_MAX){rc=fail(r,"File exceeds FAT32 limit; choose internal HDD");break;}
 if(dst&&(r->bytes>budget||(uint64_t)archive_entry_size(e)>budget-r->bytes)){rc=fail(r,"Insufficient space for next entry");break;}
 if(dst){if(snprintf(path,sizeof path,"%s/%s",dst,name)>=(int)sizeof path){rc=fail(r,"Destination path too long");break;}if(parents(path,r)){rc=-1;break;}
 if(archive_entry_filetype(e)==AE_IFDIR){size_t len=strlen(path);if(len&&path[len-1]=='/')path[len-1]=0;af_info st;
 if(af_stat(path,&st)?af_mkdir(path):(!st.directory||st.link)){rc=fail(r,"Cannot create archive directory");break;}}
 else {fd=af_open(path,1);if(fd<0){rc=fail(r,"Cannot create file (existing files are never overwritten)");break;}}}
 /* Directories have no file payload. RAR5 deliberately rejects data reads
  * on them; create/validate the folder, skip the entry and keep decoding the
  * following files (including solid archives). Integrity testing uses this
  * same path and must also avoid treating a directory as compressed data. */
 if(archive_entry_filetype(e)==AE_IFDIR){if(archive_read_data_skip(a)<ARCHIVE_OK){rc=afail(r,a);break;}r->files++;if(notify(f,u,r,total,dst?1:2,name)){rc=-1;break;}continue;}
 uint64_t count=0;ssize_t n;
 while((n=archive_read_data(a,b,AF_BLOCK))>0){if((uint64_t)n>UINT64_MAX-count||(uint64_t)n>UINT64_MAX-r->bytes){rc=fail(r,"Size overflow");break;}
 count+=(uint64_t)n;r->bytes+=(uint64_t)n;
 if(r->bytes>budget||(fat&&count>AF_FAT32_MAX)){rc=fail(r,"Output exceeds free space or FAT32 limit");break;}
 if(known&&count>(uint64_t)archive_entry_size(e)){rc=fail(r,"Entry exceeds declared size");break;}
 if(fd>=0&&all_write(fd,b,(size_t)n)){rc=fail(r,"Write failed: device full or disconnected");break;}
 if(notify(f,u,r,total,dst?1:2,name)){rc=-1;break;}}
 if(!rc&&n<0)rc=afail(r,a);
 if(!rc&&known&&archive_entry_filetype(e)==AE_IFREG&&count!=(uint64_t)archive_entry_size(e))rc=fail(r,"Truncated entry");
 if(fd>=0){if(af_close(fd)&&!rc)rc=fail(r,"File close failed");if(rc)af_unlink(path);}
 if(rc)break;r->files++;if(notify(f,u,r,total,dst?1:2,name)){rc=-1;break;}}
 if(!rc&&status!=ARCHIVE_EOF)rc=afail(r,a);if(!rc&&expected&&r->files!=expected)rc=fail(r,"ZIP entry count mismatch; output incomplete");
 free(b);close_reader(a,&rd);return rc;}
typedef struct {af_notify f;void*u;af_result*r;const char*name;} space_context;
static int space_poll(void*v){space_context*c=v;return notify(c->f,c->u,c->r,0,4,c->name);}
static int checked_space(const char*p,uint64_t*out,af_notify f,void*u,af_result*r,const char*name){space_context c={f,u,r,name};int rc=af_space_query(p,out,space_poll,&c);if(rc==-2)return fail(r,"Cancelled");if(rc)return fail(r,"Storage space query failed or timed out; retry when storage responds");return 0;}
int af_extract(const char*src,const char*dst,af_notify f,void*u,af_result*r){memset(r,0,sizeof *r);af_info st;
 if(!dst||dst[0]!='/'||strlen(dst)>=AF_PATH-64)return fail(r,"Use an absolute destination path");
 if(!af_stat(dst,&st))return fail(r,"Choose a NEW destination folder");
 /* Solid archives may have to decompress data just to skip it.
    Use one decoder pass and check the remaining budget before each file. */
 const char *ext=strrchr(src,'.');
 int stream=ext&&(!strcasecmp(ext,".rar")||!strcasecmp(ext,".7z")||!strcmp(ext,".001"));
 uint64_t expected=0;
 if(!stream&&scan(src,f,u,r)){
  if(!ext||strcasecmp(ext,".zip")||!strstr(r->error,"Damaged Zip archive")||!(expected=zip_count(src)))return -1;
  memset(r,0,sizeof *r);
 }
 if(af_is_fat32(dst)&&r->largest>AF_FAT32_MAX)return fail(r,"FAT32 cannot store a file larger than 4 GiB minus 1 byte; use internal HDD");
 uint64_t freebytes;if(checked_space(dst,&freebytes,f,u,r,"Checking destination space"))return -1;if(freebytes!=UINT64_MAX&&(freebytes<r->bytes||freebytes-r->bytes<16*1024*1024))return fail(r,"Insufficient free space (16 MiB reserve)");
 char path[AF_PATH];snprintf(path,sizeof path,"%s",dst);if(parents(path,r)||af_mkdir(dst))return fail(r,"Cannot create destination");
 return process(src,dst,f,u,r,freebytes==UINT64_MAX?UINT64_MAX:freebytes-16*1024*1024,af_is_fat32(dst),expected);}
int af_test(const char*src,af_notify f,void*u,af_result*r){memset(r,0,sizeof *r);int rc=process(src,NULL,f,u,r,UINT64_MAX,0,0);
 if(rc&&strstr(r->error,"Damaged Zip archive")){
  uint64_t expected=zip_count(src);if(expected){memset(r,0,sizeof *r);return process(src,NULL,f,u,r,UINT64_MAX,0,expected);}
 }
 return rc;}

typedef struct {struct archive*a;af_notify f;void*u;af_result*r;const char*root;unsigned char*b;int writing;unsigned depth;} pack_ctx;
static int walk_info(pack_ctx*c,const char*p,const char*relative,const af_info*info);
static int walk(pack_ctx*c,const char*p,const char*relative){af_info st;if(af_stat(p,&st))return fail(c->r,"Cannot read source");return walk_info(c,p,relative,&st);}
static int visit(const char*p,const af_info*st,void*v){pack_ctx*c=v;size_t root=strlen(c->root);return walk_info(c,p,p+root+1,st);}
static int walk_info(pack_ctx*c,const char*p,const char*relative,const af_info*info){af_info st=*info;if(c->depth>64)return fail(c->r,"Directory nesting exceeds 64");
 if(st.link)return fail(c->r,"Cannot read source; symlinks are not supported");if(!af_safe_name(relative))return fail(c->r,"Unsafe source name");
 if(!c->writing){if(UINT64_MAX-c->r->bytes<st.size)return fail(c->r,"Size overflow");if(!st.directory)c->r->bytes+=st.size;if(++c->r->files==0)return fail(c->r,"Too many entries");}
 else{struct archive_entry*e=archive_entry_new();if(!e)return fail(c->r,"Not enough memory");archive_entry_set_pathname(e,relative);archive_entry_set_filetype(e,st.directory?AE_IFDIR:AE_IFREG);archive_entry_set_perm(e,st.directory?0755:0644);if(st.size>INT64_MAX){archive_entry_free(e);return fail(c->r,"File exceeds signed 64-bit size");}archive_entry_set_size(e,st.directory?0:(int64_t)st.size);
 int s=archive_write_header(c->a,e);archive_entry_free(e);if(s<ARCHIVE_OK)return afail(c->r,c->a);
 if(!st.directory){int fd=af_open(p,0);if(fd<0)return fail(c->r,"Cannot open input file");uint64_t left=st.size;
 while(left){size_t ask=left>AF_BLOCK?AF_BLOCK:(size_t)left;int64_t n=af_read(fd,c->b,ask);if(n<=0||(uint64_t)n>left){af_close(fd);return fail(c->r,"Source changed or read failed");}
 if(archive_write_data(c->a,c->b,(size_t)n)!=n){af_close(fd);return afail(c->r,c->a);}left-=(uint64_t)n;c->r->bytes+=(uint64_t)n;
 if(notify(c->f,c->u,c->r,0,3,relative)){af_close(fd);return -1;}}
 unsigned char one;if(af_read(fd,&one,1)!=0){af_close(fd);return fail(c->r,"Source grew while archiving");}if(af_close(fd))return fail(c->r,"Read close failed");}c->r->files++;}
 if(notify(c->f,c->u,c->r,0,c->writing?3:0,relative))return -1;
 if(st.directory){c->depth++;int rc=af_list(p,visit,c);c->depth--;return rc;}return 0;}
typedef struct {int fd;af_notify f;void*u;af_result*r;const char*name;int active;} writer;
static ssize_t write_cb(struct archive*a,void*v,const void*b,size_t n){(void)a;writer*w=v;const unsigned char*p=b;size_t left=n;
 while(left){size_t chunk=left>AF_BLOCK?AF_BLOCK:left;
  if(w->r->error[0]||(w->active&&notify(w->f,w->u,w->r,0,3,w->name)))return -1;
  if(all_write(w->fd,p,chunk)){fail(w->r,"Write failed: device full or disconnected");return -1;}p+=chunk;left-=chunk;
 }return (ssize_t)n;}
int af_pack(const char*src,const char*dst,const char*fmt,af_notify f,void*u,af_result*r){memset(r,0,sizeof *r);char source[AF_PATH];if(!src||!dst||src[0]!='/'||dst[0]!='/'||strlen(src)>=sizeof source||strlen(dst)>=AF_PATH)return fail(r,"Use absolute source and output paths");
 snprintf(source,sizeof source,"%s",src);size_t len=strlen(source);while(len>1&&source[len-1]=='/')source[--len]=0;
 if(len==1||!strcmp(source,dst)||(!strncmp(source,dst,len)&&dst[len]=='/'))return fail(r,"Output must be outside the source folder");
 char root[AF_PATH];snprintf(root,sizeof root,"%s",source);char*slash=strrchr(root,'/');*slash=0;
 pack_ctx c={NULL,f,u,r,root,NULL,0,0};if(walk(&c,source,source+strlen(root)+1))return -1;
#ifdef AF_PS3
 /* libarchive's 7z writer stages compressed data via newlib POSIX I/O.
  * GameOS has no /tmp. Use a real internal-HDD directory; files are unlinked
  * by libarchive immediately after creation and their handles closed on exit.
  */
 if(!strcmp(fmt,"7z")){
  const char*tmp="/dev_hdd0/ArchiveFlowTemp";af_info st;
  if(af_stat(tmp,&st)){if(af_mkdir(tmp))return fail(r,"Cannot create 7z scratch directory on internal HDD");}
  else if(!st.directory||st.link)return fail(r,"7z scratch path must be a directory");
  uint64_t need=r->bytes,free_bytes;if(checked_space(tmp,&free_bytes,f,u,r,"Checking 7z scratch space"))return -1;
  if(!strncmp(dst,"/dev_hdd0/",10)){if(need>UINT64_MAX/2)return fail(r,"7z scratch size overflow");need*=2;}
  if(need>UINT64_MAX-16*1024*1024||free_bytes<need+16*1024*1024)return fail(r,"7z needs internal HDD scratch space; choose ZIP or free space");
  if(setenv("TMPDIR",tmp,1))return fail(r,"Cannot configure 7z scratch directory");
 }
#endif
 struct archive*a=archive_write_new();if(!a)return fail(r,"Not enough memory");int s=-1;
 if(!strcmp(fmt,"zip")){s=archive_write_set_format_zip(a);if(s==ARCHIVE_OK)s=archive_write_set_options(a,"zip:zip64,zip:compression=deflate");}
 else if(!strcmp(fmt,"7z")){s=archive_write_set_format_7zip(a);if(s==ARCHIVE_OK)s=archive_write_set_options(a,"7zip:compression=lzma2,7zip:compression-level=1");}
 else if(!strcmp(fmt,"tar")||!strcmp(fmt,"tgz")||!strcmp(fmt,"tbz2")||!strcmp(fmt,"txz")){s=archive_write_set_format_pax_restricted(a);if(s==ARCHIVE_OK&&!strcmp(fmt,"tgz"))s=archive_write_add_filter_gzip(a);if(s==ARCHIVE_OK&&!strcmp(fmt,"tbz2"))s=archive_write_add_filter_bzip2(a);if(s==ARCHIVE_OK&&!strcmp(fmt,"txz")){s=archive_write_add_filter_xz(a);if(s==ARCHIVE_OK)s=archive_write_set_options(a,"xz:compression-level=1");}}
 if(s<ARCHIVE_OK){fail(r,!strcmp(fmt,"rar")?"RAR creation is not supported":archive_error_string(a));archive_write_free(a);return -1;}
 if(af_is_fat32(dst)){archive_write_free(a);return fail(r,"Archive creation on FAT32 disabled; use internal HDD");}
 int fd=af_open(dst,1);if(fd<0){archive_write_free(a);return fail(r,"Cannot create output; existing files are not overwritten");}
 writer wr={fd,f,u,r,source+strlen(root)+1,0};
 if(archive_write_open(a,&wr,NULL,write_cb,NULL)<ARCHIVE_OK){afail(r,a);archive_write_free(a);af_close(fd);af_unlink(dst);return -1;}
 c.a=a;c.b=malloc(AF_BLOCK);c.writing=1;r->bytes=0;r->files=0;wr.active=1;int rc=c.b?walk(&c,source,source+strlen(root)+1):fail(r,"Not enough memory");
 if(archive_write_close(a)<ARCHIVE_OK&&!rc)rc=afail(r,a);archive_write_free(a);free(c.b);if(af_close(fd)&&!rc)rc=fail(r,"Output close failed");if(rc)af_unlink(dst);return rc;}
