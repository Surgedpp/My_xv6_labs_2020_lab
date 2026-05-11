#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "date.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"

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

// 设置进程优先级
uint64
sys_setpriority(void)
{
  int pid, prio;
  
  if(argint(0, &pid) < 0 || argint(1, &prio) < 0)
    return -1;
  
  // 参数验证
  if(prio < MIN_PRIORITY || prio > MAX_PRIORITY)
    return -1;
  
  struct proc *p;
  int found = 0;
  
  // 查找目标进程
  for(p = proc; p < &proc[NPROC]; p++) {
    acquire(&p->lock);
    if(p->pid == pid) {
      // 找到目标进程
      p->priority = prio;
      p->dynamic_priority = prio;  // 同步动态优先级
      release(&p->lock);
      found = 1;
      break;
    }
    release(&p->lock);
  }
  
  if(!found)
    return -1;
  
  return 0;
}

// 获取进程优先级
uint64
sys_getpriority(void)
{
  int pid;
  
  if(argint(0, &pid) < 0)
    return -1;
  
  struct proc *p;
  int found = 0;
  int result = -1;
  
  // 查找目标进程
  for(p = proc; p < &proc[NPROC]; p++) {
    acquire(&p->lock);
    if(p->pid == pid) {
      // 找到目标进程
      result = p->dynamic_priority;
      release(&p->lock);
      found = 1;
      break;
    }
    release(&p->lock);
  }
  
  if(!found)
    return -1;
  
  return result;
}