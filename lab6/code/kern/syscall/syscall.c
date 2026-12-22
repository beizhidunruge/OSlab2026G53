#include <unistd.h>
#include <proc.h>
#include <syscall.h>
#include <trap.h>
#include <stdio.h>
#include <pmm.h>
#include <vmm.h>
#include <assert.h>
#include <error.h>
#include <clock.h>

// syscalls[] 在定义处引用了这些函数，先给出前置声明。
static int sys_exit(uint64_t arg[]);
static int sys_fork(uint64_t arg[]);
static int sys_wait(uint64_t arg[]);
static int sys_exec(uint64_t arg[]);
static int sys_yield(uint64_t arg[]);
static int sys_kill(uint64_t arg[]);
static int sys_getpid(uint64_t arg[]);
static int sys_putc(uint64_t arg[]);
static int sys_pgdir(uint64_t arg[]);

static int sys_gettime(uint64_t arg[]){
    return (int)ticks*10;
}
static int sys_lab6_set_priority(uint64_t arg[]){
    uint64_t priority = (uint64_t)arg[0];
    lab6_set_priority(priority);
    return 0;
}
static int sys_lab6_set_burst(uint64_t arg[]){
    int pid = (int)arg[0];
    uint32_t burst = (uint32_t)arg[1];
    return lab6_set_burst(pid, burst);
}
#include <sched_jobs.h>

static int sys_lab6_job_ready(uint64_t arg[])
{
    return sched_job_ready(arg[0], arg[1], arg[2], arg[3], arg[4]);
}

static int (*syscalls[])(uint64_t arg[]) = {
    [SYS_lab6_job_ready] = sys_lab6_job_ready,
    [SYS_exit]              sys_exit,
    [SYS_fork]              sys_fork,
    [SYS_wait]              sys_wait,
    [SYS_exec]              sys_exec,
    [SYS_yield]             sys_yield,
    [SYS_kill]              sys_kill,
    [SYS_getpid]            sys_getpid,
    [SYS_putc]              sys_putc,
    [SYS_pgdir]             sys_pgdir,
    [SYS_gettime]           sys_gettime,
    [SYS_lab6_set_priority]  sys_lab6_set_priority,
    [SYS_lab6_set_burst]    sys_lab6_set_burst,
};

#define NUM_SYSCALLS        ((sizeof(syscalls)) / (sizeof(syscalls[0])))

//lab5 function1 2412591
void syscall(void)
{
    struct trapframe *tf;
    uint64_t number;
    uint64_t arg[5];
    int ret;

    if (current == NULL || (tf = current->tf) == NULL)
    {
        return;
    }

    number = tf->gpr.a0;
    if (number >= NUM_SYSCALLS || syscalls[number] == NULL)
    {
        tf->gpr.a0 = (uintptr_t)-E_INVAL;
        return;
    }

    arg[0] = tf->gpr.a1;
    arg[1] = tf->gpr.a2;
    arg[2] = tf->gpr.a3;
    arg[3] = tf->gpr.a4;
    arg[4] = tf->gpr.a5;

    ret = syscalls[number](arg);
    // 统一把系统调用结果放回用户可见的 a0。
    tf->gpr.a0 = (uintptr_t)ret;
}

/* 退出当前进程：do_exit 正常情况下不返回。 */
static int sys_exit(uint64_t arg[])
{
    do_exit((int)arg[0]);
    return 0;
}

/* 复制当前用户进程；stack 必须保留父进程的用户栈指针。 */
static int sys_fork(uint64_t arg[])
{
    (void)arg;
    return do_fork(0, current->tf->gpr.sp, current->tf);
}

/* 等待子进程，退出码存储区必须位于用户可写地址空间。 */
static int sys_wait(uint64_t arg[])
{
    int pid = (int)arg[0];
    int *store = (int *)arg[1];

    if (store != NULL &&
        !user_mem_check(current->mm, (uintptr_t)store, sizeof(int), 1))
    {
        return -E_INVAL;
    }
    return do_wait(pid, store);
}

/* 替换当前进程映像；名字和二进制数据都要先做用户地址检查。 */
static int sys_exec(uint64_t arg[])
{
    const char *name = (const char *)arg[0];
    size_t len = (size_t)arg[1];
    unsigned char *binary = (unsigned char *)arg[2];
    size_t size = (size_t)arg[3];

    if (!user_mem_check(current->mm, (uintptr_t)name, len, 0))
    {
        return -E_INVAL;
    }
    if (!user_mem_check(current->mm, (uintptr_t)binary, size, 0))
    {
        return -E_INVAL;
    }
    return do_execve(name, len, binary, size);
}

/* 主动让出 CPU；实际调度由 trap 返回用户态前统一完成。 */
static int sys_yield(uint64_t arg[])
{
    (void)arg;
    return do_yield();
}

/* 终止进程 */
static int sys_kill(uint64_t arg[])
{
    return do_kill((int)arg[0]);
}

/* 获取当前进程号 */
static int sys_getpid(uint64_t arg[])
{
    (void)arg;
    return current->pid;
}

/* 向控制台输出字符 */
static int sys_putc(uint64_t arg[])
{
    cputchar((int)arg[0]);
    return 0;
}

/* 查看页表 */
static int sys_pgdir(uint64_t arg[])
{
    (void)arg;
    print_pgdir();
    return 0;
}
