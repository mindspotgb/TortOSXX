/* Set how long POWER must be held to switch the RG35XX H on.
 * AXP717/AXP2202 register 0x26, bits 1:0 (ONLEVEL): 0=128ms 1=512ms 2=1s 3=2s.
 * No argument: only print the register. "0".."3": change those two bits only. */
#include <stddef.h>
typedef unsigned char u8; typedef unsigned short u16;
static long sc(long n,long a,long b,long c,long d){register long x8 __asm__("x8")=n,x0 __asm__("x0")=a,x1 __asm__("x1")=b,x2 __asm__("x2")=c,x3 __asm__("x3")=d;
 __asm__ volatile("svc 0":"+r"(x0):"r"(x8),"r"(x1),"r"(x2),"r"(x3):"memory","cc");return x0;}
struct msg{u16 addr,flags,len;u8*buf;}; struct rdwr{struct msg*m;unsigned n;};
static int fd;
static int rd(u8 r,u8*v){struct msg m[2]={{0x34,0,1,&r},{0x34,1,1,v}};struct rdwr x={m,2};return sc(29,fd,0x0707,(long)&x,0)==2;}
static int wr(u8 r,u8 v){u8 b[2]={r,v};struct msg m={0x34,0,2,b};struct rdwr x={&m,1};return sc(29,fd,0x0707,(long)&x,0)==1;}
static void out(u8 v){char s[3];s[0]="0123456789abcdef"[v>>4];s[1]="0123456789abcdef"[v&15];s[2]='\n';sc(64,1,(long)s,3,0);}
__attribute__((used)) void go(long*sp){long argc=sp[0];char**argv=(char**)(sp+1);u8 v,w;
 fd=sc(56,-100,(long)"/dev/i2c-5",2,0); if(fd<0)sc(94,2,0,0,0);
 if(!rd(0x26,&v))sc(94,3,0,0,0); out(v);
 if(argc>1){char c=argv[1][0]; if(c<'0'||c>'3'||argv[1][1])sc(94,4,0,0,0);
  if((v&0xfc)!=0x14)sc(94,5,0,0,0);            /* not the setup this was checked on */
  w=(v&0xfc)|(c-'0'); if(w!=v){if(!wr(0x26,w))sc(94,6,0,0,0);} if(!rd(0x26,&v))sc(94,7,0,0,0); out(v); if(v!=w)sc(94,8,0,0,0);}
 sc(94,0,0,0,0);}
__asm__(".globl _start\n_start: mov x0,sp\n b go\n");
