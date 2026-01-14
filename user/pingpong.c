#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int main(int argc, char**argv){
    //创建两个管道：pp2c用于父进程向子进程发送数据，pc2p用于子进程向父进程发送数据
    int pp2c[2],pc2p[2];
    pipe(pp2c);
    pipe(pc2p);
    if(fork()!=0){//父进程
        write(pp2c[1],"ping",4);//向子进程发送数据
        close(pp2c[1]);//关闭写端,当管道的写端被所有进程都关闭后，读取管道时如果数据为空，就不会阻塞，而是会直接返回0（表示读到了文件结束符EOF）。
        char buf[4];
        read(pc2p[0],buf,sizeof(buf));//从子进程读取数据
        printf("%d: received %s\n",getpid(),buf);
        wait(0);//等待子进程结束
    }
    else{
        char buf[4];
        read(pp2c[0],buf,sizeof(buf));//从父进程读取数据
        printf("%d: received %s\n",getpid(),buf);
        write(pc2p[1],"pong",4);//子进程向父进程发送数据
        close(pc2p[1]);//关闭写端
        exit(0);//子进程结束
    }
    close(pp2c[0]);//关闭读端
    close(pc2p[0]);//关闭读端
    exit(0);
}