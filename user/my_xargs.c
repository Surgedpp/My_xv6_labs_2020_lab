#include "kernel/types.h"
#include "kernel/stat.h"    
#include "user/user.h"
#include "kernel/fs.h"
#define MAX_ARGS 128
#define BUF_SIZE 2048
//运行指定程序，接收参数
void run(char *program, char** args){
    if(fork()==0){//子进程运行程序
        exec(program, args);
        printf("xargs: exec %s failed\n", program);
        exit(1);
    }
    else{
        wait(0);
    }
    return;
}
int main(int argc, char** argv){
    //1.检查参数，xargs+要执行的程序名+参数
    if(argc < 2){
        printf("usage: xargs <command> [args...]\n");
        exit(1);
    }
    char *target_program = argv[1];//要执行的程序

    //2.初始化参数列表，先存入初始参数
    char* args[MAX_ARGS];
    int arg_count = 0;
    for(int i=2;i<argc;i++){  // 从argv[2]开始，因为argv[1]是要执行的程序名
        if(arg_count >= MAX_ARGS-1){
            printf("args too large\n");
            exit(1);
        }
        args[arg_count++] = argv[i]; 
    }
    
    int initial_arg_count = arg_count; // 记录初始参数的数量
    
    //3.读取标准输入，解析参数，添加到参数列表，执行程序
    char buf[BUF_SIZE]; //输入缓冲区
    char *input_ptr = buf;//指向当前输入的位置
    char *current_arg_start = buf;//当前参数的起始位置
    int c;
    while((c = read(0, input_ptr, 1)) == 1){ //每次读一个字节
        //遇到空格或者换行符,分割参数
        if(*input_ptr == ' ' || *input_ptr == '\n'){
            *input_ptr = '\0';//替换为结束符
            
            // 只有当参数非空时才添加
            if(input_ptr > current_arg_start){
                if(arg_count >= MAX_ARGS-1){
                    printf("too many args\n");
                    exit(1);
                }
                args[arg_count++] = current_arg_start;
            }
            
            //遇到换行符，表明参数输入结束，执行程序
            if(*input_ptr == '\n'){
                //exec要求参数列表以NULL结尾
                args[arg_count] = 0;
                run(target_program, args);
                arg_count = initial_arg_count;//重置参数计数，只保留初始参数
            }
            
            current_arg_start = input_ptr+1;//更新当前参数起始位置
        }
        
        input_ptr++; // 移动到下一个位置
        
        // 检查是否超出缓冲区大小
        if(input_ptr - buf >= BUF_SIZE - 1){
            printf("input too long\n");
            exit(1);
        }
    }
    
    //4.执行最后一组未被换行触发的参数
    if(input_ptr > current_arg_start){
        *input_ptr = '\0';
        if(arg_count >= MAX_ARGS-1){
            printf("too many args\n");
            exit(1);
        }
        args[arg_count++] = current_arg_start;//最后一个参数的起始位置
        args[arg_count] = 0;//最后一个参数的结束位置
        run(target_program, args);//执行程序
    }
   
    exit(0);
}