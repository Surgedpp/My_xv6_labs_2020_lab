#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"
#include "kernel/fs.h"

void find(char *path,char *target)
{
  char buf[512], *p;
  int fd;
  struct dirent de;
  struct stat st;
  //打开目录
  if((fd = open(path, 0)) < 0){//O_RDONLY = 0
    fprintf(2, "find: cannot open %s\n", path);
    return;
  }
  //获取目录状态信息
  if(fstat(fd, &st) < 0){
    fprintf(2, "find: cannot stat %s\n", path);
    close(fd);
    return;
  }

  switch(st.type){
  case T_FILE: //如果是文件
    if(strcmp(path+strlen(path)-strlen(target),target)==0){
        printf("%s\n",path);
    }
    break;

  case T_DIR: //如果是目录
    if(strlen(path) + 1 + DIRSIZ + 1 > sizeof buf){//检查是否超出缓冲区大小
      printf("find: path too long\n");
      close(fd);
      return;
    }
    strcpy(buf, path);
    p = buf+strlen(buf);//计算路径末尾位置，并移动指针到该位置
    *p++ = '/';
    //循环读取每一个目录项
    while(read(fd, &de, sizeof(de)) == sizeof(de)){
      //跳过空目录项
      if(de.inum == 0)
        continue;
      //将目录项名复制到路径末尾
      memmove(p, de.name, DIRSIZ);
      //在末尾添加字符串结束符
      p[DIRSIZ] = 0;
      
      if(stat(buf, &st) < 0){
        printf("find: cannot stat %s\n", buf);
        continue;
      }
      
      // 排除 . 和 .. 目录，使用更精确的比较
      if(strcmp(de.name, ".") != 0 && strcmp(de.name, "..") != 0) {
        find(buf, target);//递归查找子目录
      }
    }
    break;
  }
  close(fd);
}

int main(int argc,char*argv[]){
    if(argc < 3){
        fprintf(2, "Usage: %s directory filename\n", argv[0]);
        exit(1); // 返回错误码1，而不是0
    }
    char target[512];
    target[0] = '/'; // 添加路径分隔符,确保路径以根目录符号开头
    strcpy(target+1, argv[2]); // 复制目标文件名
    find(argv[1], target); // 从指定目录开始查找目标文件
    exit(0);
}