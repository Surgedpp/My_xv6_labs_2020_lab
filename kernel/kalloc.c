// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "defs.h"



extern char end[]; // first address after kernel.
                   // defined by kernel.ld.

struct run {
  struct run *next;
};

struct {
  struct spinlock lock; //自旋锁
  struct run *freelist; //空闲物理页表作为链表项
} kmem[NCPU];

char* kmem_lock_names[] = {
  "kmem_cpu_0",
  "kmem_cpu_1",
  "kmem_cpu_2",
  "kmem_cpu_3",
  "kmem_cpu_4",
  "kmem_cpu_5",
  "kmem_cpu_6",
  "kmem_cpu_7"
};
void
freerange(void *pa_start, void *pa_end)
{
  char *p;
  // 确保起始地址是 4096 字节对齐的
  p = (char*)PGROUNDUP((uint64)pa_start);
  
  // 循环遍历，每次步进一个页面的大小 (PGSIZE)
  for(; p + PGSIZE <= (char*)pa_end; p += PGSIZE)
    kfree(p);
}
void
kinit(void)
{
  for(int i=0;i<NCPU;i++){
    initlock(&kmem[i].lock, kmem_lock_names[i]);
  }
  freerange(end, (void*)PHYSTOP);
}
// 增加新的空闲页表 kfree函数
void
kfree(void *pa)
{
  struct run *r;

  if(((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP)
    {
      printf("kfree\n");
      return;
    }

  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZE);

  r = (struct run*)pa;

  push_off();
  int cpu_id = cpuid(); // 获取当前cpu编号,关闭中断时调用cpuid才安全
  acquire(&kmem[cpu_id].lock);
  r->next = kmem[cpu_id].freelist;  //头插法加入新的空闲页表
  kmem[cpu_id].freelist = r;
  release(&kmem[cpu_id].lock);

  pop_off();
}

// 分配一个物理页表，减少一个空闲页表，kalloc函数，连续偷取64次，但需要持有两把锁，存在一定风险
/*
void *
kalloc(void)
{
  struct run *r;
  push_off();
  int cpu_id = cpuid(); // 获取当前cpu编号,关闭中断时调用cpuid才安全

  acquire(&kmem[cpu_id].lock);
  

  if(!r){ // 如果当前CPU没有空闲链表，则去其他CPU偷页表，注意为了避免死锁，需保证在任何时刻至多只持有一把锁
    int steal_left = 64; // 最多尝试64次
    for(int i=0;i<NCPU;i++){
      if(i == cpu_id) continue;

      acquire(&kmem[i].lock);
      if(!kmem[i].freelist){
        release(&kmem[i].lock);
        continue;
      }
      struct run *rr = kmem[i].freelist;
      while(rr && steal_left){
        kmem[i].freelist = rr->next;  //删除并返回空闲链表的第一个元素rr,使原本的第二个元素为新的链表头
        rr->next = kmem[cpu_id].freelist;
        kmem[cpu_id].freelist = rr; //头插法
        rr = kmem[i].freelist;  //重新指向被偷cpu的空闲链表头节点
        steal_left--;
      }
      release(&kmem[i].lock);
      if(steal_left==0) break; //偷到指定次数后退出循环
    }
  }

  r = kmem[cpu_id].freelist;
  
  if(r) // 如果当下CPU具有空闲链表
    kmem[cpu_id].freelist = r->next;  //删除并返回空闲链表的第一个元素

  release(&kmem[cpu_id].lock);  //释放自己的锁

  pop_off();
  
  if(r) // 如果成功分配到页表,填充垃圾数据
    memset((char*)r, 5, PGSIZE); // fill with junk
  return (void*)r;
}
*/
// 采用了“单次偷取”，逻辑最安全，保证同一时刻只持有一把锁
void *
kalloc(void)
{
  struct run *r;
  push_off();
  int cpu_id = cpuid();

  acquire(&kmem[cpu_id].lock);
  r = kmem[cpu_id].freelist;
  if(r) {
    kmem[cpu_id].freelist = r->next;
    release(&kmem[cpu_id].lock);
  } else {
    // 自身没有，释放自己的锁去偷
    release(&kmem[cpu_id].lock);
    
    for(int i = 0; i < NCPU; i++){
      if(i == cpu_id) continue;

      acquire(&kmem[i].lock);
      if(kmem[i].freelist){
        r = kmem[i].freelist; // 偷走一个
        kmem[i].freelist = r->next;
        release(&kmem[i].lock);
        break; // 偷到一个立刻退出循环
      }
      release(&kmem[i].lock);
    }
  }
  pop_off();

  if(r)
    memset((char*)r, 5, PGSIZE);
  return (void*)r;
}
