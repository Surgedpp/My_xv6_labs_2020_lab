// Buffer cache.
//
// The buffer cache is a linked list of buf structures holding
// cached copies of disk block contents.  Caching disk blocks
// in memory reduces the number of disk reads and also provides
// a synchronization point for disk blocks used by multiple processes.
//
// Interface:
// * To get a buffer for a particular disk block, call bread.
// * After changing buffer data, call bwrite to write it to disk.
// * When done with the buffer, call brelse.
// * Do not use the buffer after calling brelse.
// * Only one process at a time can use a buffer,
//     so do not keep them longer than necessary.


#include "types.h"
#include "param.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "riscv.h"
#include "defs.h"
#include "fs.h"
#include "buf.h"

#define NBUFMAP_BUCKET 13 // 哈希表中的桶号索引
#define BUFMAP_HASH(dev, blockno) ((((dev) << 27) | (blockno)) % NBUFMAP_BUCKET) //哈希索引

struct {
  //struct spinlock lock;
  struct buf buf[NBUF];
  struct buf bufmap[NBUFMAP_BUCKET]; // 哈希表：哈希表桶的头节点数组
  struct spinlock bufmap_locks[NBUFMAP_BUCKET]; // 每个桶对应的锁
  struct spinlock eviction_lock; //驱逐锁
  // Linked list of all buffers, through prev/next.
  // Sorted by how recently the buffer was used.
  // head.next is most recent, head.prev is least.
  //struct buf head;
} bcache;

void
binit(void)
{
  
  for(int i=0;i<NBUFMAP_BUCKET;i++){
    initlock(&bcache.bufmap_locks[i], "bcache_bufmap"); //初始化桶锁
    bcache.bufmap[i].next = 0;
  }

  initlock(&bcache.eviction_lock, "bcache_eviction"); //初始化驱逐锁

  for(int i=0;i<NBUF;i++){  
    struct buf* b = &bcache.buf[i]; //初始化缓冲区块
    initsleeplock(&b->lock,"buffer");
    b->lastuse = 0;
    b->refcnt = 0;
    //将所有缓冲区块添加到bufmap[0]中,头插法
    b->next = bcache.bufmap[0].next;
    bcache.bufmap[0].next = b;
  }
}

// Look through buffer cache for block on device dev.
// If not found, allocate a buffer.
// In either case, return locked buffer.
static struct buf*
bget(uint dev, uint blockno)
{
  struct buf *b;
  uint key = BUFMAP_HASH(dev, blockno);
  acquire(&bcache.bufmap_locks[key]);  //获取桶锁,知道找到合适的LRU_Buf才释放

  //给整个缓冲区上锁，当多个进程同时使用文件系统时容易发生严重的锁竞争
                          // 又由于区块缓存是多个进程、CPU共享的，所以不能简单地给每个CPU都分配块

  // Is the block already cached?
  for(b = bcache.bufmap[key].next; b; b = b->next){
    if(b->dev == dev && b->blockno == blockno){ //验证设备号与块号一致
      b->refcnt++;
      release(&bcache.bufmap_locks[key]);
      acquiresleep(&b->lock); //获取到当前缓冲区，加锁，确保只有一个进程可以使用该缓冲区
      return b;
    }
  }

  // Not cached.
  // Recycle the least recently used (LRU) unused buffer.
  
  release(&bcache.bufmap_locks[key]); // 不在缓冲区的话，首先释放当前桶锁
  acquire(&bcache.eviction_lock);     // 为了防止blockno的缓冲区被重复创建，加上驱逐锁
  acquire(&bcache.bufmap_locks[key]); //添加引用计数时必须加上桶锁

  //释放当前桶锁与加上驱逐锁的间隙，可能被其他进程创建了blockno的缓冲区块，重复检查一次
  for(b = bcache.bufmap[key].next; b; b = b->next){
    if(b->dev == dev && b->blockno == blockno){ //验证设备号与块号一致
      
      b->refcnt++;
      release(&bcache.bufmap_locks[key]);
      release(&bcache.eviction_lock);
      acquiresleep(&b->lock); //获取到当前缓冲区，加锁，确保只有一个进程可以使用该缓冲区
      return b;
    }
}
    // 仍然没有，释放当前桶锁，开始全局扫描
  release(&bcache.bufmap_locks[key]);
  
// 仍然不在缓冲区，此时只持有驱逐锁，不持有任何桶锁，检查所有桶中的LRU-buf
  struct buf* before_least = 0; //指向最不常用缓冲区LUR-buf的前一个缓冲区，前驱指针，便于后续更替
  int holding_bucket = -1;      //记录当前持有的哪个桶锁
  for(int i=0;i<NBUFMAP_BUCKET;i++){
    acquire(&bcache.bufmap_locks[i]); //获取当前遍历的桶锁，在找到下一个LUR-buf前都不释放，避免被别的进程改变已找到LUR-buf的状态
    int newfound = 0; //是否在当前桶中找到新LRU-buf

    for(b = &bcache.bufmap[i];b->next;b=b->next){ //遍历寻找LUR-buf
        if(b->next->refcnt == 0 && (!before_least || b->next->lastuse < before_least->next->lastuse)){
          before_least = b;
          newfound = 1;
        }
      }

        if(!newfound) release(&bcache.bufmap_locks[i]); //如果当前遍历的桶未找到合适的LUR-buf，则释放持有的桶锁
        else{ //如果当前节点找到了
            if(holding_bucket != -1)  //说明该LRU-buf并不是第一次找到的，是后续找到了更合适的
            {
              release(&bcache.bufmap_locks[holding_bucket]); //释放之前持有的锁
            }
            holding_bucket = i; //更新
        }
    }
    if(!before_least){  //如果没有找到任何一个LUR_buf，则报警
      panic("bget: no buffers");
    }

    b = before_least->next; //b = LRU_buf

    if(holding_bucket!=key){  //如果需要偷的桶不在当前key桶中，则需要将其从原归属桶中驱逐
        before_least->next = b->next;
        release(&bcache.bufmap_locks[holding_bucket]);
        //将LRU_Buf添加到key桶中
        acquire(&bcache.bufmap_locks[key]);
        b->next = bcache.bufmap[key].next; //依旧头插法
        bcache.bufmap[key].next = b;
    }

    //设置新buf的字段
    b->dev = dev;
    b->blockno = blockno;
    b->refcnt = 1;
    b->valid = 0;
    release(&bcache.bufmap_locks[key]);
    release(&bcache.eviction_lock);
    acquiresleep(&b->lock);
    return b;
  }


// Return a locked buf with the contents of the indicated block.
struct buf*
bread(uint dev, uint blockno)
{
  struct buf *b;

  b = bget(dev, blockno);
  if(!b->valid) {
    virtio_disk_rw(b, 0);
    b->valid = 1;
  }
  return b;
}

// Write b's contents to disk.  Must be locked.
void
bwrite(struct buf *b)
{
  if(!holdingsleep(&b->lock))
    panic("bwrite");
  virtio_disk_rw(b, 1);
}

// Release a locked buffer.
// Move to the head of the most-recently-used list.
void
brelse(struct buf *b)
{
  if(!holdingsleep(&b->lock))
    panic("brelse");

  releasesleep(&b->lock);
  uint key = BUFMAP_HASH(b->dev, b->blockno);
  acquire(&bcache.bufmap_locks[key]);
  b->refcnt--;
  if (b->refcnt == 0) {
    // no one is waiting for it.
    b->lastuse = ticks;
  }
  release(&bcache.bufmap_locks[key]);
}

void
bpin(struct buf *b) {
  uint key = BUFMAP_HASH(b->dev, b->blockno);
  acquire(&bcache.bufmap_locks[key]);
  b->refcnt++;
  release(&bcache.bufmap_locks[key]);
}

void
bunpin(struct buf *b) {
  uint key = BUFMAP_HASH(b->dev, b->blockno);
  acquire(&bcache.bufmap_locks[key]);
  b->refcnt--;
  release(&bcache.bufmap_locks[key]);
}


