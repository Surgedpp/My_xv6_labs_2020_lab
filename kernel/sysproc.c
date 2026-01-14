#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "date.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"
#include "sysinfo.h"
uint64
sys_exit(void)
{
  int n;
  if(argint(0, &n) < 0)
    return -1;
  exit(n);
  return 0;  // not reached
}

uint64
sys_getpid(void)
{
  return myproc()->pid;
}

uint64
sys_fork(void)
{
  return fork();
}

uint64
sys_wait(void)
{
  uint64 p;
  if(argaddr(0, &p) < 0)
    return -1;
  return wait(p);
}

uint64
sys_sbrk(void)
{
  int addr;
  int n;

  if(argint(0, &n) < 0)
    return -1;
  addr = myproc()->sz;
  if(growproc(n) < 0)
    return -1;
  return addr;
}

uint64
sys_sleep(void)
{
  int n;
  uint ticks0;

  if(argint(0, &n) < 0)
    return -1;
  acquire(&tickslock);
  ticks0 = ticks;
  while(ticks - ticks0 < n){
    if(myproc()->killed){
      release(&tickslock);
      return -1;
    }
    sleep(&ticks, &tickslock);
  }
  release(&tickslock);
  return 0;
}

uint64
sys_kill(void)
{
  int pid;

  if(argint(0, &pid) < 0)
    return -1;
  return kill(pid);
}

// return how many clock tick interrupts have occurred
// since start.
uint64
sys_uptime(void)
{
  uint xticks;

  acquire(&tickslock);
  xticks = ticks;
  release(&tickslock);
  return xticks;
}
// trace
uint64
sys_trace(void)
{
  int mask;

  // 使用 argint 获取用户传入的第一个参数 (n=0)
  // 这个参数就是 trace 32 grep 中的那个 32 (掩码)
  if(argint(0, &mask) < 0)
    return -1;

  // 将获取到的 mask 存入当前进程的 proc 结构体中
  // 也就是你添加的那个 kama_syscall_trace 属性
  myproc()->kama_syscall_trace = mask;

  return 0;
}

uint64
sys_sysinfo(void)
{
   struct sysinfo info;
   kama_freebytes(&info.freemem);//获取空闲内存
   kama_procnum(&info.nproc);//获取进程数
   
   //获取用户虚拟地址
   uint64 dstaddr;
   argaddr(0, &dstaddr);//读取寄存器a0,即用户虚拟地址，用户虚拟地址里存在一个Info结构体

   // 调用 copyout，利用进程页表将 内核空间中 info结构体 拷贝到用户空间进程内存中
   /*              当前进程页表 用户虚拟地址   内核结构体地址   结构体大小 */
   if(copyout(myproc()->pagetable,dstaddr,(char*)&info,sizeof(info))<0) return -1;
   return 0;
}