/* Panel light: "backlight 1" on, "backlight 0" off (sunxi disp2, as plat_backlight). */
static long sc(long n,long a,long b,long c,long d){register long x8 __asm__("x8")=n,x0 __asm__("x0")=a,x1 __asm__("x1")=b,x2 __asm__("x2")=c,x3 __asm__("x3")=d;
 __asm__ volatile("svc 0":"+r"(x0):"r"(x8),"r"(x1),"r"(x2),"r"(x3):"memory","cc");return x0;}
__attribute__((used)) void go(long*sp){char**v=(char**)(sp+1);unsigned long a[4]={0,0,0,0};
 if(sp[0]!=2||(v[1][0]!='0'&&v[1][0]!='1'))sc(94,2,0,0,0);
 long fd=sc(56,-100,(long)"/dev/disp",2,0); if(fd<0)sc(94,3,0,0,0);
 sc(94,sc(29,fd,v[1][0]=='1'?0x104:0x105,(long)a,0)<0?4:0,0,0,0);}
__asm__(".globl _start\n_start: mov x0,sp\n b go\n");
