#include "af.h"
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <locale.h>
static volatile sig_atomic_t cancelled;
static void stop(int s){(void)s;cancelled=1;}
static int progress(const af_progress*p,void*u){(void)u;(void)p;return cancelled;}
int main(int n,char**v){setlocale(LC_ALL, "");signal(SIGINT,stop);af_result r;int rc=-1;
 if(n==4&&!strcmp(v[1],"merge"))rc=af_paste(v[2],v[3],progress,NULL,&r,0,1);
 else if(n==4&&!strcmp(v[1],"merge-move"))rc=af_paste(v[2],v[3],progress,NULL,&r,1,1);
 else if(n==4&&!strcmp(v[1],"copy"))rc=af_copy(v[2],v[3],progress,NULL,&r);
 else if(n==4&&!strcmp(v[1],"move"))rc=af_move(v[2],v[3],progress,NULL,&r);
 else if(n==4&&!strcmp(v[1],"rename"))rc=af_rename_item(v[2],v[3],&r);
 else if(n==4&&!strcmp(v[1],"extract"))rc=af_extract(v[2],v[3],progress,NULL,&r);
 else if(n==3&&!strcmp(v[1],"test"))rc=af_test(v[2],progress,NULL,&r);
 else if(n==5&&!strcmp(v[1],"pack"))rc=af_pack(v[3],v[4],v[2],progress,NULL,&r);
 else {fprintf(stderr,"ArchiveFlow core: extract ARCHIVE NEW_FOLDER | test ARCHIVE | pack zip|7z|tar|tgz|tbz2|txz SOURCE OUTPUT\ncopy SOURCE NEW_DESTINATION | move SOURCE NEW_DESTINATION | rename SOURCE NEW_NAME_PATH\nUse absolute paths.\n");return 2;}
 if(rc)fprintf(stderr,"ERROR: %s\n",r.error);else printf("OK bytes=%llu entries=%llu\n",(unsigned long long)r.bytes,(unsigned long long)r.files);return rc?1:0;}
