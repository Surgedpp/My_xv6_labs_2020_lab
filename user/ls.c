#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"
#include "kernel/fs.h"

char*
fmtname(char *path)
{
  static char buf[DIRSIZ+1];
  char *p;

  // Find first character after last slash.
  for(p=path+strlen(path); p >= path && *p != '/'; p--)
    ;
  p++;

  // Return blank-padded name.
  if(strlen(p) >= DIRSIZ)
    return p;
  memmove(buf, p, strlen(p));
  memset(buf+strlen(p), ' ', DIRSIZ-strlen(p));
  return buf;
}

void
ls(char *path)
{
  char buf[512], *p;
  int fd;
  struct dirent de;
  struct stat st;
  //打开目录
  if((fd = open(path, 0)) < 0){//O_RDONLY = 0
    fprintf(2, "ls: cannot open %s\n", path);
    return;
  }
  //获取目录状态信息
  if(fstat(fd, &st) < 0){
    fprintf(2, "ls: cannot stat %s\n", path);
    close(fd);
    return;
  }

  switch(st.type){
  case T_FILE: //如果是文件
    printf("%s %d %d %l\n", fmtname(path), st.type, st.ino, st.size);
    break;

  case T_DIR: //如果是目录
    if(strlen(path) + 1 + DIRSIZ + 1 > sizeof buf){
      printf("ls: path too long\n");
      break;
    }
    strcpy(buf, path);
    p = buf+strlen(buf);//计算路径末尾位置，并移动指针到该位置
    *p++ = '/';
    //循环读取每一个目录项
    while(read(fd, &de, sizeof(de)) == sizeof(de)){
      //跳过空目录项
      if(de.inum == 0)
        continue;
      ////将目录项名复制到路径末尾
      memmove(p, de.name, DIRSIZ);
      //在末尾添加字符串结束符
      p[DIRSIZ] = 0;
      if(stat(buf, &st) < 0){
        printf("ls: cannot stat %s\n", buf);
        continue;
      }
      //打印格式化的目录项信息，包括文件名、类型、inode号和大小
      printf("%s %d %d %d\n", fmtname(buf), st.type, st.ino, st.size);
    }
    break;
  }
  close(fd);
}

int
main(int argc, char *argv[])
{
  int i;

  if(argc < 2){
    ls(".");//默认列出当前目录内容
    exit(0);
  }
  for(i=1; i<argc; i++)
    ls(argv[i]);//列出每个指定路径的内容
  exit(0);
}
