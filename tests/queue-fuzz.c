#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#define STORAGE_CLASS_INLINE static inline
#define HOST_ADDRESS(x) (unsigned long)(x)
typedef uint64_t buffer_address;
struct sys_queue { uint64_t host_address; uint32_t vied_address; unsigned size, token_size, wr_reg, rd_reg, _align; };
struct port_env { unsigned mmid, ssid, mem_addr; };
struct recv_port { buffer_address buffer; unsigned size, token_size, wr_reg, rd_reg, mmid, ssid, mem_addr; };
#define send_port recv_port
static unsigned regs[2]; static unsigned hostile;
static unsigned rnd(void){ switch(rand()%4){case 0:return rand()%40;case 1:return rand();case 2:return ~0u-rand()%99;default:return 0x80000000u+rand()%99;} }
static unsigned regmem_load_32(unsigned m,unsigned r,unsigned s){ if(hostile) return rnd(); return regs[r]; }
static void regmem_store_32(unsigned m,unsigned r,unsigned v,unsigned s){ regs[r]=v; }
static unsigned OP_std_modadd(int a,int b,int c){ return (a+b<0?a+b+c:a+b>=c?a+b-c:a+b); }
static void ia_css_cpu_mem_cache_invalidate(void*p,unsigned n){} static void ia_css_cpu_mem_cache_flush(void*p,unsigned n){}
static void buffer_load(buffer_address a,void*d,unsigned n,int m){ memcpy(d,(void*)a,n);} static void buffer_store(buffer_address a,const void*d,unsigned n,int m){ memcpy((void*)a,d,n);}
#include "recv.inc"
#include "send.inc"
int main(int c,char**v){ struct port_env e={0}; char *b=malloc(21*64); memset(b,0,21*64); struct sys_queue q={(uint64_t)b,0,21,64,0,1}; struct recv_port r,s; char t[64],o[64]; int i,ok=1; q.wr_reg=0;q.rd_reg=1; recv_port_open(&r,&q,&e); send_port_open(&s,&q,&e);
 for(i=0;i<5000;i++){ memset(t,i,64); if(rand()%2){ if(!send_port_transfer(&s,t)) ; } static unsigned char w,g; } 
 /* ordering test in normal mode */ regs[0]=regs[1]=0; unsigned char w=0,g=0; for(i=0;i<200000;i++){ if(rand()%2){ memset(t,w,64); if(send_port_transfer(&s,t)) w++; } else if(recv_port_transfer(&r,o)){ if((unsigned char)o[0]!=g||(unsigned char)o[63]!=g) ok=0; g++; } }
 printf("normal traffic in order: %s\n",ok?"yes":"NO"); fflush(stdout); hostile=1; for(i=0;i<3000000;i++){ send_port_transfer(&s,t); recv_port_transfer(&r,o);} printf("3000000 hostile rounds: no memory error\n"); return 0; }
