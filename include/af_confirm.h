#ifndef AF_CONFIRM_H
#define AF_CONFIRM_H
/* Choice 1 is No. Return 1 for explicit Yes, -1 for No/back, 0 pending. */
static inline int af_confirm_input(unsigned pressed,int *choice){
 if(pressed&0xf000)*choice^=1;
 if(pressed&0x0020)return -1;
 if(pressed&0x0040)return *choice?-1:1;
 return 0;
}
#endif
