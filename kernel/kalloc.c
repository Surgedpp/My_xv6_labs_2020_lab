// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "defs.h"

void freerange(void *pa_start, void *pa_end);
void kfree_range(void *pa, int order);
void *kalloc_pages(int order);

extern char end[]; // first address after kernel.
                   // defined by kernel.ld.

#define MAX_ORDER 11  // 最大支持 2^10 个页面的连续内存（约 4MB）
#define PGSIZE_SHIFT 12  // log2(PGSIZE)

struct run {
  struct run *next;
};

struct {
  struct spinlock lock;
  struct run *freelist[MAX_ORDER]; // 每一级维护一个空闲链表
} mem;

// 获取 buddy 的地址
static void*
get_buddy(void *pa, int order)
{
                                    //异或掩码：1 << (PGSIZE_SHIFT + order)，表示当前 order 的块大小
  uint64 buddy_addr = (uint64)pa ^ (1UL << (PGSIZE_SHIFT + order));
  return (void*)buddy_addr;
}

// 检查地址是否在合法范围内
static int
is_valid_addr(uint64 pa)
{
  extern char end[];
  return (pa >= PGROUNDUP((uint64)end) && pa < PHYSTOP);
}

void
kinit()
{
  initlock(&mem.lock, "kmem");
  for(int i = 0; i < MAX_ORDER; i++)
    mem.freelist[i] = 0;
  freerange(end, (void*)PHYSTOP);
}
//将内核未使用的空闲物理内存（从 end 到 PHYSTOP）初始化并添加到伙伴系统的多级空闲链表中。
void
freerange(void *pa_start, void *pa_end)
{
  char *p;
  p = (char*)PGROUNDUP((uint64)pa_start);
  
  // 按最大的 order 分配，然后逐步拆分
  while(p + (1 << 10) * PGSIZE <= (char*)pa_end) {
    // 找到能对齐的最大 order
    int max_ord = 10;
    while(max_ord > 0 && ((uint64)p & ((1UL << (PGSIZE_SHIFT + max_ord)) - 1)) != 0)
      max_ord--;
    
    // 检查是否能放下 2^max_ord 个页面
    while(max_ord > 0 && p + (1 << max_ord) * PGSIZE > (char*)pa_end)
      max_ord--;
    //将大块内存一次性释放到对应 order 的空闲链表
    kfree_range(p, max_ord);
    p += (1 << max_ord) * PGSIZE;
  }
  
  // 处理剩余的页面
  while(p + PGSIZE <= (char*)pa_end) {
    kfree(p);
    p += PGSIZE;
  }
}

// 释放指定 order 的内存块
void
kfree_range(void *pa, int order)
{
  if(order < 0 || order >= MAX_ORDER)
    panic("kfree_range: invalid order");
  
  if(((uint64)pa % PGSIZE) != 0 || (uint64)pa < PGROUNDUP((uint64)end) || (uint64)pa >= PHYSTOP)
    panic("kfree_range");
  
  // 检查对齐
  if(((uint64)pa & ((1UL << (PGSIZE_SHIFT + order)) - 1)) != 0)
    panic("kfree_range: not aligned");
  
  struct run *r = (struct run*)pa;
  
  acquire(&mem.lock);
  
  // 向上合并
  while(order < MAX_ORDER - 1) {
    void *buddy_addr = get_buddy(pa, order);
    
    // 检查 buddy 是否在合法范围内
    if(!is_valid_addr((uint64)buddy_addr))
      break;
    
    // 在相同 order 的链表中查找 buddy
    struct run *buddy = mem.freelist[order];
    struct run *prev = 0;
    
    while(buddy) {
      if((void*)buddy == buddy_addr) {
        // 找到 buddy，从链表中移除
        if(prev)
          prev->next = buddy->next;
        else
          mem.freelist[order] = buddy->next;
        
        // 合并到更高阶
        pa = (void*)((uint64)pa & ~(1UL << (PGSIZE_SHIFT + order)));
        order++;
        break;
      }
      prev = buddy;
      buddy = buddy->next;
    }
    
    // 如果没有找到 buddy，停止合并
    if(!buddy)
      break;
  }
  
  // 添加到对应 order 的空闲链表
  r->next = mem.freelist[order];
  mem.freelist[order] = r;
  
  release(&mem.lock);
}

// Free the page of physical memory pointed at by v,
// which normally should have been returned by a
// call to kalloc().  (The exception is when
// initializing the allocator; see kinit above.)
void
kfree(void *pa)
{
  if(((uint64)pa % PGSIZE) != 0 || (uint64)pa < PGROUNDUP((uint64)end) || (uint64)pa >= PHYSTOP)
    panic("kfree");

  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZE);

  kfree_range(pa, 0);
}

// Allocate one 4096-byte page of physical memory.
// Returns a pointer that the kernel can use.
// Returns 0 if the memory cannot be allocated.
void *
kalloc(void)
{
  return kalloc_pages(0);
}

// Allocate 2^order pages of physical memory.
// Returns a pointer that the kernel can use.
// Returns 0 if the memory cannot be allocated.
void *
kalloc_pages(int order)
{
  if(order < 0 || order >= MAX_ORDER)
    return 0;
  
  acquire(&mem.lock);
  
  // 从当前 order 开始查找
  int curr = order;
  while(curr < MAX_ORDER && mem.freelist[curr] == 0)
    curr++;
  
  // 没有找到足够的内存
  if(curr >= MAX_ORDER) {
    release(&mem.lock);
    return 0;
  }
  
  // 从找到的 order 中取出一个块
  struct run *r = mem.freelist[curr];
  mem.freelist[curr] = r->next;
  
  release(&mem.lock);
  
  // 向下拆分到需要的 order
  while(curr > order) {
    curr--;
    struct run *buddy = (struct run*)((char*)r + (1 << curr) * PGSIZE);
    buddy->next = mem.freelist[curr];
    
    acquire(&mem.lock);
    mem.freelist[curr] = buddy;
    release(&mem.lock);
  }
  
  if(r)
    memset((char*)r, 5, PGSIZE); // fill with junk
  
  return (void*)r;
}
