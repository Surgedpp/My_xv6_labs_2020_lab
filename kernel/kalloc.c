// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "defs.h"


#define PA2PGREF_ID(p) (((p)-KERNBASE)/PGSIZE)  //通过物理地址获取物理页ID
#define PGREF_MAX_ENTRIES PA2PGREF_ID(PHYSTOP)  //物理页引用计数表的最大条目数

int pageref[PGREF_MAX_ENTRIES];  //物理页引用计数表,pageref[i]表示第i页的引用计数
struct spinlock pgreflock;          //物理页引用计数表锁,防止竞争引起内存泄漏
#define PA2PGREF(p) pageref[PA2PGREF_ID((uint64)(p))]  //通过物理地址获取物理页引用计数





void freerange(void *pa_start, void *pa_end);

extern char end[]; // first address after kernel.
                   // defined by kernel.ld.

struct run {
  struct run *next;
};

struct {
  struct spinlock lock;
  struct run *freelist;
} kmem;

void
kinit()
{
  initlock(&pgreflock, "pgreflock"); //初始化物理页引用计数表锁
  initlock(&kmem.lock, "kmem");
  freerange(end, (void*)PHYSTOP);
}

void
freerange(void *pa_start, void *pa_end)
{
  char *p;
  p = (char*)PGROUNDUP((uint64)pa_start);
  for(; p + PGSIZE <= (char*)pa_end; p += PGSIZE)
    kfree(p);
}

// Free the page of physical memory pointed at by v,
// which normally should have been returned by a
// call to kalloc().  (The exception is when
// initializing the allocator; see kinit above.)
void
kfree(void *pa)
{
  struct run *r;

  if(((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP)
    panic("kfree");

  //当物理页引用计数减为0时，再释放该物理页
  acquire(&pgreflock);
  if(--PA2PGREF(pa) <= 0){
  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZE);

  r = (struct run*)pa;

  acquire(&kmem.lock);
  r->next = kmem.freelist;
  kmem.freelist = r;
  release(&kmem.lock);
  }
  release(&pgreflock);
}

// Allocate one 4096-byte page of physical memory.
// Returns a pointer that the kernel can use.
// Returns 0 if the memory cannot be allocated.
void *
kalloc(void)
{
  struct run *r;

  acquire(&kmem.lock);
  r = kmem.freelist;
  if(r)
    kmem.freelist = r->next;
  release(&kmem.lock);

  if(r)
    memset((char*)r, 5, PGSIZE); // fill with junk
    PA2PGREF(r) = 1;               //新分配的物理页，引用计数置1
  return (void*)r;
}

//实现kama_kfrefpage函数，创建一个物理页的新映射，引用计数+1
void kama_krefpage(void* pa){
  acquire(&pgreflock);
  PA2PGREF(pa)++;
  release(&pgreflock);
}

//实现kama_kcopy_n_deref函数，复制物理页内容，如果引用计数>1,减1,分配新页并复制内容；如果引用计数<=1,则直接返回原物理页地址
void* kama_kcopy_n_deref(void* pa){
  acquire(&pgreflock);
  if(PA2PGREF(pa) <= 1){
    release(&pgreflock);
    return pa;      //直接返回原物理页地址
  }
  release(&pgreflock);
  //引用计数大于1，分配新页并复制内容，并将引用计数--1
  uint64 newpa = (uint64)kalloc();
  if(newpa == 0){
    return 0; //分配失败
  }
  
  memmove((void*)newpa, (void*)pa, PGSIZE); //复制内容
  acquire(&pgreflock);
  PA2PGREF(pa)--; //引用计数减1
  release(&pgreflock);
  return (void*)newpa;
}