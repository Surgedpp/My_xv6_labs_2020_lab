//
// File-system system calls.
// Mostly argument checking, since we don't trust
// user code, and calls into file.c and fs.c.
//

// 确保mmap相关常量定义
#ifndef LAB_MMAP
#define LAB_MMAP
#endif

#ifndef PROT_NONE
#define PROT_NONE       0x0
#define PROT_READ       0x1
#define PROT_WRITE      0x2
#define PROT_EXEC       0x4

#define MAP_SHARED      0x01
#define MAP_PRIVATE     0x02
#endif

#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "param.h"
#include "stat.h"
#include "spinlock.h"
#include "proc.h"
#include "fs.h"
#include "sleeplock.h"
#include "file.h"
#include "fcntl.h"
#include "memlayout.h"
// Fetch the nth word-sized system call argument as a file descriptor
// and return both the descriptor and the corresponding struct file.
static int
argfd(int n, int *pfd, struct file **pf)
{
  int fd;
  struct file *f;

  if(argint(n, &fd) < 0)
    return -1;
  if(fd < 0 || fd >= NOFILE || (f=myproc()->ofile[fd]) == 0)
    return -1;
  if(pfd)
    *pfd = fd;
  if(pf)
    *pf = f;
  return 0;
}

// Allocate a file descriptor for the given file.
// Takes over file reference from caller on success.
static int
fdalloc(struct file *f)
{
  int fd;
  struct proc *p = myproc();

  for(fd = 0; fd < NOFILE; fd++){
    if(p->ofile[fd] == 0){
      p->ofile[fd] = f;
      return fd;
    }
  }
  return -1;
}

uint64
sys_dup(void)
{
  struct file *f;
  int fd;

  if(argfd(0, 0, &f) < 0)
    return -1;
  if((fd=fdalloc(f)) < 0)
    return -1;
  filedup(f);
  return fd;
}

uint64
sys_read(void)
{
  struct file *f;
  int n;
  uint64 p;

  if(argfd(0, 0, &f) < 0 || argint(2, &n) < 0 || argaddr(1, &p) < 0)
    return -1;
  return fileread(f, p, n);
}

uint64
sys_write(void)
{
  struct file *f;
  int n;
  uint64 p;

  if(argfd(0, 0, &f) < 0 || argint(2, &n) < 0 || argaddr(1, &p) < 0)
    return -1;

  return filewrite(f, p, n);
}

uint64
sys_close(void)
{
  int fd;
  struct file *f;

  if(argfd(0, &fd, &f) < 0)
    return -1;
  myproc()->ofile[fd] = 0;
  fileclose(f);
  return 0;
}

uint64
sys_fstat(void)
{
  struct file *f;
  uint64 st; // user pointer to struct stat

  if(argfd(0, 0, &f) < 0 || argaddr(1, &st) < 0)
    return -1;
  return filestat(f, st);
}

// Create the path new as a link to the same inode as old.
uint64
sys_link(void)
{
  char name[DIRSIZ], new[MAXPATH], old[MAXPATH];
  struct inode *dp, *ip;

  if(argstr(0, old, MAXPATH) < 0 || argstr(1, new, MAXPATH) < 0)
    return -1;

  begin_op();
  if((ip = namei(old)) == 0){
    end_op();
    return -1;
  }

  ilock(ip);
  if(ip->type == T_DIR){
    iunlockput(ip);
    end_op();
    return -1;
  }

  ip->nlink++;
  iupdate(ip);
  iunlock(ip);

  if((dp = nameiparent(new, name)) == 0)
    goto bad;
  ilock(dp);
  if(dp->dev != ip->dev || dirlink(dp, name, ip->inum) < 0){
    iunlockput(dp);
    goto bad;
  }
  iunlockput(dp);
  iput(ip);

  end_op();

  return 0;

bad:
  ilock(ip);
  ip->nlink--;
  iupdate(ip);
  iunlockput(ip);
  end_op();
  return -1;
}

// Is the directory dp empty except for "." and ".." ?
static int
isdirempty(struct inode *dp)
{
  int off;
  struct dirent de;

  for(off=2*sizeof(de); off<dp->size; off+=sizeof(de)){
    if(readi(dp, 0, (uint64)&de, off, sizeof(de)) != sizeof(de))
      panic("isdirempty: readi");
    if(de.inum != 0)
      return 0;
  }
  return 1;
}

uint64
sys_unlink(void)
{
  struct inode *ip, *dp;
  struct dirent de;
  char name[DIRSIZ], path[MAXPATH];
  uint off;

  if(argstr(0, path, MAXPATH) < 0)
    return -1;

  begin_op();
  if((dp = nameiparent(path, name)) == 0){
    end_op();
    return -1;
  }

  ilock(dp);

  // Cannot unlink "." or "..".
  if(namecmp(name, ".") == 0 || namecmp(name, "..") == 0)
    goto bad;

  if((ip = dirlookup(dp, name, &off)) == 0)
    goto bad;
  ilock(ip);

  if(ip->nlink < 1)
    panic("unlink: nlink < 1");
  if(ip->type == T_DIR && !isdirempty(ip)){
    iunlockput(ip);
    goto bad;
  }

  memset(&de, 0, sizeof(de));
  if(writei(dp, 0, (uint64)&de, off, sizeof(de)) != sizeof(de))
    panic("unlink: writei");
  if(ip->type == T_DIR){
    dp->nlink--;
    iupdate(dp);
  }
  iunlockput(dp);

  ip->nlink--;
  iupdate(ip);
  iunlockput(ip);

  end_op();

  return 0;

bad:
  iunlockput(dp);
  end_op();
  return -1;
}

static struct inode*
create(char *path, short type, short major, short minor)
{
  struct inode *ip, *dp;
  char name[DIRSIZ];

  if((dp = nameiparent(path, name)) == 0)
    return 0;

  ilock(dp);

  if((ip = dirlookup(dp, name, 0)) != 0){
    iunlockput(dp);
    ilock(ip);
    if(type == T_FILE && (ip->type == T_FILE || ip->type == T_DEVICE))
      return ip;
    iunlockput(ip);
    return 0;
  }

  if((ip = ialloc(dp->dev, type)) == 0)
    panic("create: ialloc");

  ilock(ip);
  ip->major = major;
  ip->minor = minor;
  ip->nlink = 1;
  iupdate(ip);

  if(type == T_DIR){  // Create . and .. entries.
    dp->nlink++;  // for ".."
    iupdate(dp);
    // No ip->nlink++ for ".": avoid cyclic ref count.
    if(dirlink(ip, ".", ip->inum) < 0 || dirlink(ip, "..", dp->inum) < 0)
      panic("create dots");
  }

  if(dirlink(dp, name, ip->inum) < 0)
    panic("create: dirlink");

  iunlockput(dp);

  return ip;
}

uint64
sys_open(void)
{
  char path[MAXPATH];
  int fd, omode;
  struct file *f;
  struct inode *ip;
  int n;

  if((n = argstr(0, path, MAXPATH)) < 0 || argint(1, &omode) < 0)
    return -1;

  begin_op();

  if(omode & O_CREATE){
    ip = create(path, T_FILE, 0, 0);
    if(ip == 0){
      end_op();
      return -1;
    }
  } else {
    if((ip = namei(path)) == 0){
      end_op();
      return -1;
    }
    ilock(ip);
    if(ip->type == T_DIR && omode != O_RDONLY){
      iunlockput(ip);
      end_op();
      return -1;
    }
  }

  if(ip->type == T_DEVICE && (ip->major < 0 || ip->major >= NDEV)){
    iunlockput(ip);
    end_op();
    return -1;
  }

  if((f = filealloc()) == 0 || (fd = fdalloc(f)) < 0){
    if(f)
      fileclose(f);
    iunlockput(ip);
    end_op();
    return -1;
  }

  if(ip->type == T_DEVICE){
    f->type = FD_DEVICE;
    f->major = ip->major;
  } else {
    f->type = FD_INODE;
    f->off = 0;
  }
  f->ip = ip;
  f->readable = !(omode & O_WRONLY);
  f->writable = (omode & O_WRONLY) || (omode & O_RDWR);

  if((omode & O_TRUNC) && ip->type == T_FILE){
    itrunc(ip);
  }

  iunlock(ip);
  end_op();

  return fd;
}

uint64
sys_mkdir(void)
{
  char path[MAXPATH];
  struct inode *ip;

  begin_op();
  if(argstr(0, path, MAXPATH) < 0 || (ip = create(path, T_DIR, 0, 0)) == 0){
    end_op();
    return -1;
  }
  iunlockput(ip);
  end_op();
  return 0;
}

uint64
sys_mknod(void)
{
  struct inode *ip;
  char path[MAXPATH];
  int major, minor;

  begin_op();
  if((argstr(0, path, MAXPATH)) < 0 ||
     argint(1, &major) < 0 ||
     argint(2, &minor) < 0 ||
     (ip = create(path, T_DEVICE, major, minor)) == 0){
    end_op();
    return -1;
  }
  iunlockput(ip);
  end_op();
  return 0;
}

uint64
sys_chdir(void)
{
  char path[MAXPATH];
  struct inode *ip;
  struct proc *p = myproc();
  
  begin_op();
  if(argstr(0, path, MAXPATH) < 0 || (ip = namei(path)) == 0){
    end_op();
    return -1;
  }
  ilock(ip);
  if(ip->type != T_DIR){
    iunlockput(ip);
    end_op();
    return -1;
  }
  iunlock(ip);
  iput(p->cwd);
  end_op();
  p->cwd = ip;
  return 0;
}

uint64
sys_exec(void)
{
  char path[MAXPATH], *argv[MAXARG];
  int i;
  uint64 uargv, uarg;

  if(argstr(0, path, MAXPATH) < 0 || argaddr(1, &uargv) < 0){
    return -1;
  }
  memset(argv, 0, sizeof(argv));
  for(i=0;; i++){
    if(i >= NELEM(argv)){
      goto bad;
    }
    if(fetchaddr(uargv+sizeof(uint64)*i, (uint64*)&uarg) < 0){
      goto bad;
    }
    if(uarg == 0){
      argv[i] = 0;
      break;
    }
    argv[i] = kalloc();
    if(argv[i] == 0)
      goto bad;
    if(fetchstr(uarg, argv[i], PGSIZE) < 0)
      goto bad;
  }

  int ret = exec(path, argv);

  for(i = 0; i < NELEM(argv) && argv[i] != 0; i++)
    kfree(argv[i]);

  return ret;

 bad:
  for(i = 0; i < NELEM(argv) && argv[i] != 0; i++)
    kfree(argv[i]);
  return -1;
}

uint64
sys_pipe(void)
{
  uint64 fdarray; // user pointer to array of two integers
  struct file *rf, *wf;
  int fd0, fd1;
  struct proc *p = myproc();

  if(argaddr(0, &fdarray) < 0)
    return -1;
  if(pipealloc(&rf, &wf) < 0)
    return -1;
  fd0 = -1;
  if((fd0 = fdalloc(rf)) < 0 || (fd1 = fdalloc(wf)) < 0){
    if(fd0 >= 0)
      p->ofile[fd0] = 0;
    fileclose(rf);
    fileclose(wf);
    return -1;
  }
  if(copyout(p->pagetable, fdarray, (char*)&fd0, sizeof(fd0)) < 0 ||
     copyout(p->pagetable, fdarray+sizeof(fd0), (char *)&fd1, sizeof(fd1)) < 0){
    p->ofile[fd0] = 0;
    p->ofile[fd1] = 0;
    fileclose(rf);
    fileclose(wf);
    return -1;
  }
  return 0;
}

// 参考linux的mmap函数，实现mmap系统函数的调用
uint64 sys_mmap(void){
  uint64 addr, sz,offset;
  int prot,flag,fd;
  struct file* f;

  //读取传入参数
  if(argaddr(0,&addr)<0 || argaddr(1,&sz)<0 || argint(2,&prot)<0 || argint(3,&flag)<0 || argfd(4,&fd,&f)<0 || argaddr(5,&offset)<0 || sz ==0)
    return -1;
  //以下情况直接返回-1
  if(((!f->readable) && (prot &(PROT_READ)))||(!f->writable && (prot & (PROT_WRITE) && !(flag & MAP_PRIVATE)))) //源文件不可写，vma映射为可写并且设置了将修改写回源文件
  {
    return -1;
  }
   sz = PGROUNDUP(sz);
   struct proc* p = myproc();
   struct kama_vma* v = 0;
   uint64 vaend = MMAPEND;  //候选空闲区域的结束地址，即最高地址

   //遍历查询未被使用的vma，并且计算当前已使用的va的最低地址
   for(int i=0;i<NVMA;i++){
    struct kama_vma* vv = &p->vmas[i];
    if(vv->valid == 0){ //找到了空闲的
        if(v == 0){
          v = &p->vmas[i];
          v->valid = 1;
        }
    }
    else if(vv->vastart < vaend){ //收缩结束地址，xv6 通常从高地址向低地址搜索 mmap 空间，所以 vaend 是“搜索起点”
      vaend = PGROUNDDOWN(vv->vastart);
    }
   }

   //循环结束，若没有找到空闲的vma
   if(v == 0){
    panic("mmap: no free vma");
   }

   //给找到的新vma设置属性
   v->vastart = vaend - sz;
   v->sz = sz;
   v->f = f;
   v->offset = offset;
   v->prot = prot;
   v->flags = flag;

   //增加源文件引用数
   filedup(v->f);

   return v->vastart;
}

// 通过虚拟地址寻到当前进程对应的vma
struct kama_vma* findvma(struct proc* p,uint64 va){
  for(int i=0;i<NVMA;i++){
    struct kama_vma* vv = &p->vmas[i];
    if(vv->valid == 1 && va >= (vv->vastart) && va < (vv->vastart + vv->sz)){
      return vv;
    }
  }
  return 0;
}

//仿照lab5 lazy 实现惰性分配，只有在访问的时候才进行磁盘操作，即给虚拟地址分配物理页并建立映射
int vmaalloc(uint64 va){
  struct proc* p = myproc();
  struct kama_vma* v = findvma(p, va);
  if(v == 0) return 0; // 找不到对应的 VMA，确实是非法地址

  // 1. 关键：将 va 对齐到页起始地址
  uint64 va_aligned = PGROUNDDOWN(va);

  // 分配物理地址
  void* pa = kalloc();
  if(pa == 0) return -1; // 不要轻易 panic，让 usertrap 处理内存不足
  memset(pa, 0, PGSIZE);

  // 2. 计算文件偏移
  // 这里计算当前页对应的文件起始位置
  uint64 file_offset = v->offset + (va_aligned - v->vastart);

  begin_op();
  ilock(v->f->ip);
  // readi 第三个参数设为 0 表示 pa 是内核虚拟地址（xv6 物理地址和内核虚拟地址是线性映射的）
  readi(v->f->ip, 0, (uint64)pa, file_offset, PGSIZE);
  iunlock(v->f->ip);
  end_op();

  // 3. 动态转换权限
  int pte_flags = PTE_U; // 必须有用户位
  if(v->prot & PROT_READ)  pte_flags |= PTE_R;
  if(v->prot & PROT_WRITE) pte_flags |= PTE_W;
  if(v->prot & PROT_EXEC)  pte_flags |= PTE_X;

  // 4. 使用对齐后的地址进行映射
  if(mappages(p->pagetable, va_aligned, PGSIZE, (uint64)pa, pte_flags) < 0){
    kfree(pa);
    return -1;
  }
  return 1;
}

//相应地实现sys_munmap(),释放vma映射的页
uint64 sys_munmap(void){
  uint64 addr,sz;
  
  if(argaddr(0,&addr)<0 || argaddr(1,&sz)<0 || sz == 0)
    return -1;
  struct proc* p =myproc();
  struct kama_vma* v = findvma(p,addr);
  if(v==0)
    return -1;
  if(addr > v->vastart && addr+sz < v->vastart+v->sz) //释放的区域不能在vma中“打洞”
    return -1;
  
  uint64 addr_alinged = addr;
  if(addr > v->vastart)             
    addr_alinged = PGROUNDUP(addr); //如果 addr 没对齐到页边界（例如在页中间），PGROUNDUP 会将地址向上取整到下一个页的开头
  int nunmap = sz - (addr_alinged - addr); //本来要释放sz个字节，由于重新取整，需要重新计算要释放的字节数
  if(nunmap < 0) nunmap = 0;

  vmaunmap(p->pagetable,addr_alinged,nunmap,v); //从addr_alinged开始释放nunmap个字节，对应uvmunmap()

  if(addr <= v->vastart && addr+sz > v->vastart){ //从VMA的头部起始段开始释放内存
    v->offset+= addr+sz-v->vastart; //偏移量加上本次从VMA头部切掉的字节数
    v->vastart = addr+sz; //更新vastart的起始位置，从释放完的那个点开始
  }
  v->sz -= sz;  //减少vma总长度

  if(v->sz <= 0){ //xv6 默认vma总长度小于等于0时，进行销毁，关闭，取消映射
    fileclose(v->f);
    v->valid = 0;
  }
  return 0;
}