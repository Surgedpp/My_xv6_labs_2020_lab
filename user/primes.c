//user/primes.c
#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"
void sieve(int pleft[2]){
    int p;
    //从左邻居读取第一个数字并打印，是-1则退出
    read(pleft[0],&p,sizeof(p));
    if(p==-1) exit(0);
    printf("prime %d\n",p);
    //创建新管道，右邻居
    int pright[2];
    pipe(pright);
    if(fork()==0){//子进程
        close(pright[1]);//关闭右管道“写”
        close(pleft[0]);//关闭左管道"读“
        sieve(pright);//递归调用
        exit(0);
    }
    else{//父进程
        close(pright[0]);//关闭右管道“读”
        int buf;
        while(read(pleft[0],&buf,sizeof(buf)) && buf!=-1){
            //接收左邻居传来的其他数字，当其不为第一个数字的倍数时，写给右邻居
            if(buf%p!=0){
                write(pright[1],&buf,sizeof(buf));
            }
        }
        buf = -1;
        write(pright[1],&buf,sizeof(buf));//提供终止条件
        close(pright[1]);
        wait(0);//等待子进程结束
        exit(0);
    }
}
int main(int argc, char **argv){
    int input_pipe[2];
    pipe(input_pipe);
    if(fork()==0){//子进程
        close(input_pipe[1]);//关闭左管道写
        sieve(input_pipe);//递归调用
        exit(0);
    }
    else{
        close(input_pipe[0]);
        int i;
        for(int i=2;i<=35;i++){
            write(input_pipe[1],&i,sizeof(i));//向管道中写入2-35
        }
        //写入-1,结束标志
        i = -1;
        write(input_pipe[1],&i,sizeof(i));
    }
    wait(0);//等待子进程结束
    exit(0);
}