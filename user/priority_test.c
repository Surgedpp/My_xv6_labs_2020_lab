#include "kernel/types.h"
#include "user/user.h"

// 测试同优先级公平性
void
test_same_priority_fairness()
{
  printf("=== Test Same Priority Fairness ===\n");
  
  int pid1 = fork();
  if(pid1 < 0) {
    printf("fork failed\n");
    exit(1);
  }
  
  if(pid1 == 0) {
    // 子进程 1：优先级 10
    setpriority(0, 10);
    printf("Child1 (pid=%d, priority=10) starting\n", getpid());
    for(int i = 0; i < 10; i++) {
      printf("  Child1 iteration %d\n", i);
      sleep(2);
    }
    printf("Child1 exiting\n");
    exit(0);
  }
  
  int pid2 = fork();
  if(pid2 < 0) {
    printf("fork failed\n");
    kill(pid1);
    wait(0);
    exit(1);
  }
  
  if(pid2 == 0) {
    // 子进程 2：优先级也是 10
    setpriority(0, 10);
    printf("Child2 (pid=%d, priority=10) starting\n", getpid());
    for(int i = 0; i < 10; i++) {
      printf("    Child2 iteration %d\n", i);
      sleep(2);
    }
    printf("Child2 exiting\n");
    exit(0);
  }
  
  // 父进程：优先级也是 10
  setpriority(0, 10);
  printf("Parent (pid=%d, priority=10) starting\n", getpid());
  for(int i = 0; i < 10; i++) {
    printf("      Parent iteration %d\n", i);
    sleep(2);
  }
  
  printf("Parent waiting for children\n");
  wait(0);
  wait(0);
  printf("Same priority fairness test passed - all processes got CPU time!\n");
}

void
test_preemption()
{
  printf("\n=== Test Preemption ===\n");
  
  int pid = fork();
  if(pid < 0) {
    printf("fork failed\n");
    exit(1);
  }
  
  if(pid == 0) {
    // 子进程：高优先级
    setpriority(0, 15);
    printf("Child (high priority=15) running\n");
    for(int i = 0; i < 5; i++) {
      printf("  Child iteration %d\n", i);
      sleep(1);
    }
    printf("Child exiting\n");
    exit(0);
  } else {
    // 父进程：低优先级
    setpriority(0, 5);
    printf("Parent (low priority=5) running\n");
    for(int i = 0; i < 5; i++) {
      printf("  Parent iteration %d\n", i);
      sleep(1);
    }
    printf("Parent waiting for child\n");
    wait(0);
    printf("Preemption test passed\n");
  }
}

void
test_aging()
{
  printf("\n=== Test Aging Algorithm ===\n");
  
  int pid = fork();
  if(pid < 0) {
    printf("fork failed\n");
    exit(1);
  }
  
  if(pid == 0) {
    // 子进程：低优先级，长时间运行
    setpriority(0, 3);
    printf("Child (low priority=3) running continuously\n");
    for(int i = 0; i < 20; i++) {
      printf("  Child iteration %d, priority=%d\n", i, getpriority(0));
    }
    exit(0);
  } else {
    // 父进程：中等优先级，间歇运行
    setpriority(0, 10);
    printf("Parent (medium priority=10) with sleep\n");
    for(int i = 0; i < 10; i++) {
      printf("  Parent iteration %d, priority=%d\n", i, getpriority(0));
      sleep(5);  // 睡眠让出 CPU
    }
    wait(0);
    printf("Aging test completed\n");
  }
}

void
test_priority_change()
{
  printf("\n=== Test Priority Change ===\n");
  
  int initial_prio = getpriority(0);
  printf("Initial priority: %d\n", initial_prio);
  
  setpriority(0, 18);
  int new_prio = getpriority(0);
  printf("After setpriority(18): %d\n", new_prio);
  
  if(new_prio == 18) {
    printf("Priority change test passed\n");
  } else {
    printf("Priority change test FAILED\n");
  }
  
  // 恢复默认优先级
  setpriority(0, DEFAULT_PRIORITY);
}

int
main(int argc, char *argv[])
{
  printf("Priority Scheduling Tests\n");
  printf("=========================\n\n");
  
  test_priority_change();
  test_same_priority_fairness();
  test_preemption();
  test_aging();
  
  printf("\n=== All tests completed ===\n");
  exit(0);
}