/* Host regression backend: exercises real source reads and counts writes,
 * deliberately discarding output. Never link into a production build. */
#define af_space_query af_real_space_query
#define af_write af_real_write
#include "../src/fs_posix.c"
#undef af_write
#undef af_space_query
int af_space_query(const char *p,uint64_t *out,af_poll poll,void *u){(void)p;*out=UINT64_MAX;return poll&&poll(u)?-2:0;}
int64_t af_write(int fd,const void *buffer,size_t size){(void)fd;(void)buffer;return (int64_t)size;}
