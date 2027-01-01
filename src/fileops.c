#include "af.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct copy_context {af_notify notify;void*user;af_result*result;uint64_t total,largest;unsigned depth;int writing,replace;uint64_t required,recovered;unsigned char*buffer;const char*source;const char*destination;} copy_context;
static int error(copy_context*c,const char*s){snprintf(c->result->error,sizeof c->result->error,"%s",s);return -1;}
static int progress(copy_context*c,int phase,const char*name){af_progress p={phase==4?c->total:c->result->bytes,c->total,c->result->files,phase,name};return c->notify&&c->notify(&p,c->user)?error(c,"Copy cancelled"):0;}
static int space_poll(void*u){copy_context*c=u;return progress(c,4,"Checking destination space");}
/* Reject traversal and noncanonical aliases before checking containment. */
static int clean_path(const char*p){if(!p||*p!='/'||strlen(p)>=AF_PATH)return 0;for(const char*s=p+1;*s;){const char*e=strchr(s,'/');size_t n=e?(size_t)(e-s):strlen(s);if(!n|| (n==1&&s[0]=='.')||(n==2&&s[0]=='.'&&s[1]=='.'))return 0;if(!e)break;s=e+1;}return 1;}
static int walk(copy_context*,const char*,const char*);
typedef struct {copy_context*context;const char*destination;} visit_context;
static int visit(const char*p,const af_info*info,void*u){(void)info;visit_context*v=u;const char*name=strrchr(p,'/');name=name?name+1:p;char output[AF_PATH];if(snprintf(output,sizeof output,"%s/%s",v->destination,name)>=AF_PATH)return error(v->context,"Copy path too long");return walk(v->context,p,output);}
static int walk(copy_context*c,const char*source,const char*destination){
 af_info info;if(af_stat(source,&info)||info.link)return error(c,"Cannot copy links or unavailable files");if(progress(c,c->writing?1:0,source))return -1;
 af_info old;
 int exists=!af_stat(destination,&old);
 if(exists && (!c->replace || old.link || old.directory!=info.directory))
  return error(c,"Destination conflict: link, type mismatch or unconfirmed replacement");
 if(info.directory){if(c->depth>=32)return error(c,"Copy directory nesting exceeds 32 levels");if(c->writing&&!exists&&af_mkdir(destination))return error(c,"Cannot create output folder; existing items are preserved");c->depth++;visit_context v={c,destination};int rc=af_list(source,visit,&v);c->depth--;return rc?(c->result->error[0]?-1:error(c,"Cannot read source directory")):0;}
 if(!c->writing){if(UINT64_MAX-c->total<info.size)return error(c,"Copy size overflow");c->total+=info.size;
  /* Peak additional storage, including one staged replacement. */
  if(c->total>c->recovered && c->total-c->recovered>c->required)c->required=c->total-c->recovered;
  if(exists && UINT64_MAX-c->recovered>=old.size)c->recovered+=old.size;
  if(info.size>c->largest)c->largest=info.size;if(++c->result->files==0)return error(c,"File count overflow");return 0;}
 char tmp[AF_PATH],backup[AF_PATH];
 const char *target=destination;
 if(exists){
  int prefix=(int)(strrchr(destination,'/')-destination);
  af_info probe;
  for(unsigned k=0;;k++){
   if(k>=1024 || snprintf(tmp,sizeof tmp,"%.*s/.af%04u.tmp",prefix,destination,k)>=AF_PATH ||
      snprintf(backup,sizeof backup,"%.*s/.af%04u.bak",prefix,destination,k)>=AF_PATH)
    return error(c,"Cannot reserve staging names");
   if(af_stat(tmp,&probe)&&af_stat(backup,&probe))break;
  }
  target=tmp;
 }
 int input=af_open(source,0);if(input<0)return error(c,"Cannot open copy source");int output=af_open(target,1);if(output<0){af_close(input);return error(c,"Cannot create output; existing files are preserved");}
 int rc=0;uint64_t copied=0;while(copied<info.size){if(progress(c,1,source)){rc=-1;break;}size_t wanted=info.size-copied>AF_BLOCK?AF_BLOCK:(size_t)(info.size-copied);int64_t n=af_read(input,c->buffer,wanted);if(n<=0||(uint64_t)n>wanted){rc=error(c,"Source read failed or file changed");break;}
  size_t written=0;while(written<(size_t)n){if(progress(c,1,source)){rc=-1;break;}int64_t w=af_write(output,c->buffer+written,(size_t)n-written);if(w<=0||(uint64_t)w>(size_t)n-written){rc=error(c,"Destination write failed");break;}written+=(size_t)w;c->result->bytes+=(uint64_t)w;}
  if(rc)break;copied+=(uint64_t)n;
 }
 if(af_close(input)&&!rc)rc=error(c,"Source close failed");if(af_close(output)&&!rc)rc=error(c,"Destination close failed");if(!rc&&exists){
  af_info check;
  if(af_stat(tmp,&check)||check.size!=info.size||check.directory||check.link)
   rc=error(c,"Replacement size mismatch");
  else if(progress(c,1,source))rc=-1;
  else if(af_rename_path(destination,backup))rc=error(c,"Cannot stage original; file preserved");
  else if(af_rename_path(tmp,destination)){
   if(af_rename_path(backup,destination))return error(c,"Restore failed; recover .afNNNN.bak in destination folder");
   rc=error(c,"Replacement failed; original restored");
  }else if(af_unlink(backup))return error(c,"Replacement complete; old .afNNNN.bak remains");
 }
 if(rc)af_unlink(target);else{c->result->files++;rc=progress(c,1,source);}return rc;
}
static int copy_impl(const char*source,const char*destination,af_notify notify,void*user,af_result*result,int replace){
 memset(result,0,sizeof *result);copy_context c={.notify=notify,.user=user,.result=result,.source=source,.destination=destination,.replace=replace};
 if(!clean_path(source)||!clean_path(destination))return error(&c,"Copy paths must be absolute and contain no traversal");if(!strcmp(source,"/"))return error(&c,"Cannot copy the virtual root");size_t length=strlen(source);while(length>1&&source[length-1]=='/')length--;if(!strncasecmp(source,destination,length)&&(destination[length]=='/'||!destination[length]))return error(&c,"Cannot paste an item into itself or its descendants");
 if(!strncasecmp(destination,source,strlen(destination))&&source[strlen(destination)]=='/')return error(&c,"Cannot merge into a source ancestor");
 af_info existing;if(!replace&&!af_stat(destination,&existing))return error(&c,"Destination already exists; nothing overwritten");
 if(walk(&c,source,destination))return -1;result->largest=c.largest;
 if(af_is_fat32(destination)&&c.largest>AF_FAT32_MAX)return error(&c,"FAT32 cannot hold a file over 4 GiB; choose HDD or exFAT");
 result->bytes=0;result->files=0;uint64_t available;if(af_space_query(destination,&available,space_poll,&c))return error(&c,result->error[0]?"Copy cancelled":"Cannot read destination free space");if(available!=UINT64_MAX&&(available<c.required||available-c.required<16*1024*1024))return error(&c,"Insufficient destination free space");
 result->bytes=0;result->files=0;c.writing=1;c.buffer=malloc(AF_BLOCK);if(!c.buffer)return error(&c,"Not enough memory");int rc=walk(&c,source,destination);free(c.buffer);return rc;
}
int af_rename_item(const char*source,const char*destination,af_result*result){memset(result,0,sizeof *result);copy_context c={.result=result};af_info info;
 if(!clean_path(source)||!clean_path(destination))return error(&c,"Invalid rename path");const char*a=strrchr(source,'/'),*b=strrchr(destination,'/');if(!a||!b||a==source||a-source!=b-destination||strncmp(source,destination,(size_t)(a-source)))return error(&c,"Rename must stay in the same folder");if(!b[1]||strchr(b+1,'\\')||strchr(b+1,':'))return error(&c,"Invalid filename");
 if(af_stat(source,&info)||info.link)return error(&c,"Rename source is unavailable or a link");if(!strcmp(source,destination))return 0;if(!af_stat(destination,&info))return error(&c,"Name already exists; nothing overwritten");if(af_rename_path(source,destination))return error(&c,"Rename failed or destination is read-only");return 0;
}

/* Cross-volume moves copy and compare every byte before entering deletion.
 * Cancellation is honoured until the commit boundary. Once deleting starts,
 * finish cleanup; a deletion failure preserves the complete destination. */
typedef struct {copy_context *copy;const char *destination;int removing;} move_visit;
static int move_walk(copy_context*,const char*,const char*,int);
static int move_child(const char *source,const af_info *info,void *user) {
 (void)info;move_visit *v=user;char destination[AF_PATH];const char *name=strrchr(source,'/');
 if(snprintf(destination,sizeof destination,"%s/%s",v->destination,name+1)>=AF_PATH)return error(v->copy,"Move path too long");
 return move_walk(v->copy,source,destination,v->removing);
}
static int move_walk(copy_context *c,const char *source,const char *destination,int removing) {
 af_info a,b;if(af_stat(source,&a)||a.link||af_stat(destination,&b)||b.link||a.directory!=b.directory||(!a.directory&&a.size!=b.size))return error(c,"Move verification failed; source retained");
 if(!removing&&progress(c,2,source))return -1;
 if(a.directory){if(c->depth>=32)return error(c,"Move nesting exceeds 32 levels");c->depth++;move_visit v={c,destination,removing};int rc=af_list(source,move_child,&v);c->depth--;if(rc)return c->result->error[0]?-1:error(c,"Cannot read move source directory");if(removing&&af_rmdir(source))return error(c,"Destination verified; source folder cleanup failed");return 0;}
 if(removing){if(af_unlink(source))return error(c,"Destination verified; source file cleanup failed");return 0;}
 int input=af_open(source,0),output=af_open(destination,0);if(input<0||output<0){if(input>=0)af_close(input);if(output>=0)af_close(output);return error(c,"Cannot verify move; source retained");}
 int rc=0;uint64_t offset=0;while(offset<a.size){if(progress(c,2,source)){rc=-1;break;}size_t n=a.size-offset>AF_BLOCK?AF_BLOCK:(size_t)(a.size-offset);
  size_t done[2]={0,0};int fd[2]={input,output};for(int k=0;k<2&&!rc;k++)while(done[k]<n){int64_t got=af_read(fd[k],c->buffer+k*AF_BLOCK+done[k],n-done[k]);if(got<=0||(uint64_t)got>n-done[k]){rc=error(c,"Move verification read failed; source retained");break;}done[k]+=(size_t)got;}
  if(!rc&&memcmp(c->buffer,c->buffer+AF_BLOCK,n))rc=error(c,"Move data mismatch; source retained");if(rc)break;offset+=n;
 }
 if(af_close(input)&&!rc)rc=error(c,"Move source verification close failed");if(af_close(output)&&!rc)rc=error(c,"Move destination verification close failed");return rc;
}
int af_copy(const char*s,const char*d,af_notify f,void*u,af_result*r){return copy_impl(s,d,f,u,r,0);}
int af_move(const char*s,const char*d,af_notify f,void*u,af_result*r){return af_paste(s,d,f,u,r,1,0);}
int af_paste(const char *source,const char *destination,af_notify notify,void *user,af_result *result,int cut,int replace) {
 if(!cut)return copy_impl(source,destination,notify,user,result,replace);
 memset(result,0,sizeof *result);copy_context c={.notify=notify,.user=user,.result=result};
 if(!clean_path(source)||!clean_path(destination))return error(&c,"Invalid move path");
 const char *slash=strchr(source+1,'/');if(!slash||!slash[1]||source[strlen(source)-1]=='/')return error(&c,"Cannot move a storage root");
 size_t length=strlen(source);if(!strncasecmp(source,destination,length)&&(destination[length]=='/'||!destination[length]))return error(&c,"Cannot move into itself or its descendants");
 af_info info;if(af_stat(source,&info)||info.link)return error(&c,"Move source unavailable or a link");if(!replace&&!af_stat(destination,&info))return error(&c,"Move destination exists; nothing overwritten");
#ifdef AF_PS3
 char parent[AF_PATH];const char *last=strrchr(source,'/');snprintf(parent,sizeof parent,"%.*s/",(int)(last-source),source);if(!af_destination_writable(parent))return error(&c,"Move source is read-only; use Copy");
#endif
 if(progress(&c,0,source))return -1;
 /* Rename is atomic and avoids copying data when the backend permits it. */
 if(!replace&&!af_rename_path(source,destination))return 0;
 if(copy_impl(source,destination,notify,user,result,replace))return -1;c.total=result->bytes;c.buffer=malloc(2*AF_BLOCK);if(!c.buffer)return error(&c,"Cannot verify move; source retained");
 int rc=move_walk(&c,source,destination,0);free(c.buffer);if(rc)return rc;
 if(progress(&c,2,source))return -1;
 /* Notify of commit, but do not interrupt removal of an already verified copy. */
 if(notify){af_progress p={result->bytes,c.total,result->files,5,source};if(notify(&p,user))return error(&c,"Move cancelled; source retained");}
 c.notify=NULL;return move_walk(&c,source,destination,1);
}
