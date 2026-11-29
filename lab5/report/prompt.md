# Lab5 提示词记录

## 功能模块一：用户态系统调用功能

**负责人：** 2412591-贺翰林

````markdown
[PROMPT]

**任务**：修改 `kern/trap/trap.c` 和 `kern/syscall/syscall.c`，实现 lab5 功能模块一的用户态系统调用链路。整条链路为：用户程序通过 `ecall` 触发异常，`exception_handler` 识别出用户态系统调用并把 `epc` 前移，`syscall()` 从当前进程的 `trapframe` 中取出系统调用号和参数，按编号分发给对应的 `sys_*` 函数，`sys_*` 再把请求交给进程管理层的 `do_*` 函数，最后把返回值写回用户可见的 `a0` 寄存器。

**操作要求**：
- 必须修改项目实际文件，而不是只展示代码片段。
- 只补全 `kern/trap/trap.c` 中 `//lab5 function1 YOUR CODE update exception_handler` 和 `kern/syscall/syscall.c` 中 `//lab5 function1 YOUR CODE` 对应的内容。
- 保留 lab3 已经实现的 `insn_length`、`interrupt_handler`，以及 `exception_handler` 中非法指令、断点、其他异常的既有逻辑；本模块只新增用户态 `ecall` 分支。
- 保留 `syscalls[]` 分发表、`NUM_SYSCALLS` 宏和已有测试代码，不改变系统调用编号与参数位置。
- 不修改 `kern/trap/trapentry.S`、`kern/process/proc.c`、`kern/mm/vmm.c`、Makefile、用户库和 `tools/` 下的测试代码。
- `kern/mm/pmm.c` 只允许在末尾补充 `print_pgdir()` 的实现：当前基线只有声明没有定义，而 `sys_pgdir` 依赖它；不要改动 pmm.c 的其他逻辑。
- 不实现缺页异常/COW（由其他成员负责），不实现 `do_exit`、`do_fork`、`do_wait`、`do_execve`、`do_yield`、`do_kill` 的内核语义，只在 `sys_*` 中调用它们。
- 如果整机链接时某个 `do_*` 尚未由其他模块提供，应在结果中说明，不要在本模块中伪造空实现或测试桩。
- 实现标记改为 `//lab5 function1 2412591`，保留 `lab5` 关键字。
- 使用独立分支 `feat/lab5-syscall` 提交，并记录真实编译/测试结果。

**输出要求**：使用下面 `[RELY]`、`[GUARANTEE]`、`[SPECIFICATION]` 中的真实接口和规格完成实现。代码应逻辑清晰、结构简洁，避免重复逻辑和不必要的辅助函数；所有用户指针参数必须先做合法性检查；不要引入与系统调用转接无关的功能。

[RELY]

// 文件现状
- `kern/trap/trap.c` 已有 lab3 的 `insn_length()`、`interrupt_handler()`、`exception_handler()`；其中 `exception_handler()` 目前只处理 `CAUSE_ILLEGAL_INSTRUCTION`、`CAUSE_BREAKPOINT`，其余异常打印 Trap frame。
- `kern/syscall/syscall.c` 顶部已有 `syscalls[]` 函数指针数组和 `NUM_SYSCALLS` 宏，但数组引用的 `sys_*` 函数尚未定义，文件当前也不能单独编译通过。
- `trap()` 在调用 `trap_dispatch()` 前会把 `current->tf` 指向当前 `trapframe`，返回后再恢复原来的 `current->tf`。

// 数据结构与全局对象
```c
struct trapframe {
    struct pushregs gpr;   // gpr.a0: 系统调用号/返回值；gpr.a1~a5: 参数；gpr.sp: 用户栈指针
    uintptr_t status;
    uintptr_t epc;         // 触发异常的指令地址
    uintptr_t tval;
    uintptr_t cause;       // 异常/中断原因
};

struct proc_struct {
    int pid;                 // sys_getpid 使用
    struct mm_struct *mm;    // user_mem_check 使用，可为 NULL
    struct trapframe *tf;    // 当前 trapframe，syscall 从这里取号和参数
    // ... 其他字段与本模块无直接关系
};

extern struct proc_struct *current;
```

// 异常原因码
- `CAUSE_USER_ECALL` = `0x8`：用户态 `ecall`。
- `CAUSE_ILLEGAL_INSTRUCTION` = `0x2`。
- `CAUSE_BREAKPOINT` = `0x3`。
- 不要在本模块处理 `CAUSE_PAGE_FAULT`。

// 系统调用号与分发表
`libs/unistd.h` 中已定义：
```c
#define SYS_exit    1
#define SYS_fork    2
#define SYS_wait    3
#define SYS_exec    4
#define SYS_yield  10
#define SYS_kill   12
#define SYS_getpid 18
#define SYS_putc   30
#define SYS_pgdir  31
```
`syscall.c` 中已有：
```c
static int (*syscalls[])(uint64_t arg[]) = {
    [SYS_exit]   sys_exit,
    [SYS_fork]   sys_fork,
    [SYS_wait]   sys_wait,
    [SYS_exec]   sys_exec,
    [SYS_yield]  sys_yield,
    [SYS_kill]   sys_kill,
    [SYS_getpid] sys_getpid,
    [SYS_putc]   sys_putc,
    [SYS_pgdir]  sys_pgdir,
};

#define NUM_SYSCALLS ((sizeof(syscalls)) / (sizeof(syscalls[0])))
```
注意：数组按最大编号 31 定长，未注册的编号对应表项为 `NULL`。

// 可调用的内核函数与错误码
```c
int do_exit(int error_code);                 // 退出当前进程，正常情况下不返回
int do_fork(uint32_t clone_flags, uintptr_t stack, struct trapframe *tf);
int do_wait(int pid, int *code_store);
int do_execve(const char *name, size_t len, unsigned char *binary, size_t size);
int do_yield(void);                          // 置 need_resched，返回 0
int do_kill(int pid);                        // 终止指定进程

bool user_mem_check(struct mm_struct *mm, uintptr_t start, size_t len, bool write);
void print_pgdir(void);   // pmm.h 有声明，但当前基线缺少定义，需要补充实现
void cputchar(int c);

#define E_INVAL 3
```

// `user_mem_check` 的行为
- `write` 为真时检查目标区间可写，否则检查可读。
- 当 `mm` 为 `NULL` 时按内核地址空间检查；用户进程正常情况下 `mm` 非空。
- 返回 `true` 表示区间合法，`false` 表示非法或越界。
- 本模块只对 `sys_wait` 的 `store`、`sys_exec` 的 `name`/`binary` 做这项检查。

// 现有可以直接复用的辅助函数
- `insn_length(uintptr_t epc)`：返回 `epc` 处指令长度（2 或 4 字节），供非法指令/断点异常使用。
- `print_trapframe(struct trapframe *tf)`：打印完整 Trap frame。
- `trap_in_kernel(struct trapframe *tf)`：判断异常是否来自内核态。

[GUARANTEE]

必须在 `kern/trap/trap.c` 中修改/保留：
```c
void exception_handler(struct trapframe *tf);   // 保持外部链接，测试代码会 extern 引用
```

必须在 `kern/mm/pmm.c` 末尾补充（作为 `sys_pgdir` 的依赖）：
```c
void print_pgdir(void);
```

必须在 `kern/syscall/syscall.c` 中实现：
```c
void syscall(void);

static int sys_exit(uint64_t arg[]);
static int sys_fork(uint64_t arg[]);
static int sys_wait(uint64_t arg[]);
static int sys_exec(uint64_t arg[]);
static int sys_yield(uint64_t arg[]);
static int sys_kill(uint64_t arg[]);
static int sys_getpid(uint64_t arg[]);
static int sys_putc(uint64_t arg[]);
static int sys_pgdir(uint64_t arg[]);
```

说明：
- `sys_*` 必须保持 `static`，签名与 `syscalls[]` 中的函数指针类型完全一致。
- 由于 `syscalls[]` 定义在文件前部，需要在数组之前补充这 9 个 `static` 函数的前置声明，否则数组初始化时函数未声明，编译无法通过。
- `syscall.c` 当前没有包含 `error.h`，使用 `E_INVAL` 前需要补充 `#include <error.h>`。
- 可以添加本模块内部的 `static` 辅助函数，但不得改变公开接口和分发表。

[SPECIFICATION]

## 1. exception_handler

**Pre-Condition**：
- `tf` 非空，指向当前异常对应的 Trap frame。
- lab3 的非法指令、断点处理逻辑已存在，不能删除或改写其语义。

**Post-Condition**：
- 用户态 `ecall` 被转交给 `syscall()` 处理，且 `tf->epc` 已前移，返回用户态后不会重复执行同一条 `ecall`。
- 非法指令、断点和未知异常的处理结果与 lab3 保持一致。
- 不修改 `interrupt_handler`，不处理缺页异常。

**Case 1：`tf->cause == CAUSE_USER_ECALL`**
- 先把 `tf->epc` 增加 4（`ecall` 指令固定 4 字节），再调用 `syscall()`。
- `syscall()` 的返回值由 `syscall()` 自己写回 `current->tf->gpr.a0`，`exception_handler` 不再重复写。
- 处理完后 `break`，由 `trap()` 的返回路径恢复用户上下文。

**Case 2：`tf->cause == CAUSE_ILLEGAL_INSTRUCTION`**
- 保持 lab3 行为：打印异常地址，使用 `insn_length()` 取得实际指令长度并推进 `tf->epc`。

**Case 3：`tf->cause == CAUSE_BREAKPOINT`**
- 保持 lab3 行为：打印断点地址，使用 `insn_length()` 推进 `tf->epc`。

**Case 4：其他异常**
- 保持 lab3 行为：调用 `print_trapframe(tf)` 输出诊断信息，不推进 `epc`，不修改其他字段。

**Requirements**：
- `exception_handler` 必须保持非 `static`，供测试代码 `extern void exception_handler(struct trapframe *tf);` 调用。
- `epc` 的前移必须在调用 `syscall()` 之前完成。
- 不要在这里直接调用 `do_*`，系统调用分发统一由 `syscall()` 负责。

## 2. syscall

**Pre-Condition**：
- 由 `exception_handler` 在用户态 `ecall` 分支调用。
- `current` 非空且 `current->tf` 指向当前 Trap frame。
- `current->tf->epc` 已经由 `exception_handler` 前移。
- `gpr.a0` 保存系统调用号，`gpr.a1` 到 `gpr.a5` 保存参数。

**Post-Condition**：
- 合法系统调用被分发到对应的 `sys_*` 函数，函数返回值写入 `current->tf->gpr.a0`，用户程序从 `a0` 读取返回值。
- 非法编号或未注册编号不会访问空函数指针，返回值统一为 `-E_INVAL`。
- `syscall()` 本身不调用 `schedule()`，也不直接改变进程状态；调度由 `trap()` 在返回用户态前统一处理。

**Case 1：编号在 `[0, NUM_SYSCALLS)` 内且表项非 `NULL`**
- 从 Trap frame 中取出 `a1` 到 `a5` 作为参数，调用 `syscalls[number]`。
- 将返回的 `int` 写入 `current->tf->gpr.a0`。

**Case 2：编号越界，或对应表项为 `NULL`**
- 不调用任何 `sys_*` 函数。
- 将 `-E_INVAL` 写入 `current->tf->gpr.a0`。

**Case 3：`current` 或 `current->tf` 无效**
- 该情况不应在正常 `trap` 路径出现；函数可以直接返回，不访问空指针。

**Requirements**：
- 系统调用号按无符号数处理，不能只检查负数；必须同时检查上界和表项是否为空。
- `sys_exit` 正常情况下不返回，但 `syscall()` 仍应保持“把返回值写入 `a0`”的统一结构。
- 不得用用户传入的指针直接解引用；需要解引用用户内存的 `sys_wait`、`sys_exec` 必须先做 `user_mem_check`。
- 不得修改 `syscalls[]` 的条目顺序和系统调用编号。

## 3. sys_exit

**Pre-Condition**：
- `arg[0]` 是退出码，按 `int` 解释。
- 由用户态 `SYS_exit` 调用。

**Post-Condition**：
- 调用 `do_exit((int)arg[0])`，当前进程进入退出流程。
- 正常情况下不返回；为满足函数签名，可在 `do_exit` 返回后返回 `0`，但该返回路径不应被视为正常路径。

**Case 1：正常退出**
- 把 `arg[0]` 转为 `int` 后交给 `do_exit`，不自行释放进程资源、不自行调用 `schedule`。

**Requirements**：
- 不在 `sys_exit` 中重复实现 `do_exit` 的资源回收逻辑。

## 4. sys_fork

**Pre-Condition**：
- `current->tf` 非空，且保存的是父进程当前的用户态 Trap frame。
- 由用户态 `SYS_fork` 调用。

**Post-Condition**：
- 调用 `do_fork(0, current->tf->gpr.sp, current->tf)`。
- 成功时返回子进程 PID（大于 0）；失败时返回 `do_fork` 给出的负错误码。
- 子进程从 `fork()` 返回 0 的语义由 `do_fork`/`copy_thread` 负责，本函数不直接修改子进程的 `a0`。

**Case 1：创建成功**
- 返回 `do_fork` 的返回值（子进程 PID）。

**Case 2：资源不足或进程数达到上限**
- 原样返回 `do_fork` 的负错误码，不修改父进程状态。

**Requirements**：
- `stack` 参数必须传 `current->tf->gpr.sp`，不能用 0；否则 `copy_thread` 会把子进程的用户栈指针覆盖成内核栈指针。
- 用户态 `fork` 的 `clone_flags` 传 0；不要传 `CLONE_VM`，`CLONE_VM` 只用于 `kernel_thread` 创建内核线程。
- 不在 `sys_fork` 中直接复制页表或分配进程控制块。

## 5. sys_wait

**Pre-Condition**：
- `arg[0]` 是等待的进程号，按 `int` 解释；`0` 表示等待任意子进程，负值或不存在由 `do_wait` 处理。
- `arg[1]` 是用户态的退出码存储地址，可以为 `NULL`。

**Post-Condition**：
- `store` 非空时，调用前已完成 `sizeof(int)` 字节的可写性检查。
- 调用 `do_wait((int)arg[0], (int *)arg[1])`，并原样返回其结果。
- `store == NULL` 时不访问用户内存。

**Case 1：`store == NULL`**
- 不做用户指针检查，直接调用 `do_wait`。

**Case 2：`store != NULL` 且地址合法**
- 检查通过后调用 `do_wait`。

**Case 3：`store != NULL` 但地址非法**
- 不调用 `do_wait`，直接返回 `-E_INVAL`。

**Requirements**：
- 只能用 `user_mem_check` 检查存储区，不能直接写用户指针。
- 不要把 `pid == -1` 转换成等待任意子进程；`-1` 的处理语义由 `do_wait` 决定，包装层只负责透传。

## 6. sys_exec

**Pre-Condition**：
- `arg[0]` 是用户态程序名字符串地址。
- `arg[1]` 是名字长度（字节数，按 `size_t` 解释）。
- `arg[2]` 是用户态程序二进制起始地址。
- `arg[3]` 是二进制长度（字节数，按 `size_t` 解释）。
- `current->mm` 对应用户进程地址空间。

**Post-Condition**：
- 名字和二进制区间都通过 `user_mem_check` 的可读性检查后，调用 `do_execve`。
- 成功时当前进程映像被替换，`do_execve` 返回后由后续返回路径进入新程序；失败时返回负错误码。
- 任一区间非法时不调用 `do_execve`，返回 `-E_INVAL`。

**Case 1：名字和二进制区间均合法**
- 调用 `do_execve((const char *)arg[0], (size_t)arg[1], (unsigned char *)arg[2], (size_t)arg[3])`。
- 原样返回其结果。

**Case 2：名字区间非法**
- 返回 `-E_INVAL`，不调用 `do_execve`。

**Case 3：二进制区间非法**
- 返回 `-E_INVAL`，不调用 `do_execve`。

**Requirements**：
- 两个区间分别按 `arg[1]` 和 `arg[3]` 指定的长度检查，不能只检查起始地址。
- 名字长度和二进制长度可能为 0 或异常大，必须保证检查逻辑不会越界。
- 不在 `sys_exec` 中解析 ELF、建立页表或构造 Trap frame；这些由 `do_execve`/`load_icode` 完成。

## 7. sys_yield

**Pre-Condition**：
- 无用户指针参数。

**Post-Condition**：
- 调用 `do_yield()`，把当前进程标记为需要重新调度。
- 返回 `do_yield()` 的结果（正常为 `0`）。

**Requirements**：
- 不在 `sys_yield` 中直接调用 `schedule()`；调度由 `trap()` 在返回用户态前统一执行。

## 8. sys_kill

**Pre-Condition**：
- `arg[0]` 是目标进程号，按 `int` 解释。

**Post-Condition**：
- 调用 `do_kill((int)arg[0])`，并原样返回其结果。
- 目标不存在、PID 非法或重复终止等情况的错误码由 `do_kill` 给出。

**Requirements**：
- 包装层不重复做 PID 合法性判断，也不直接修改目标进程的 `flags`。

## 9. sys_getpid

**Pre-Condition**：
- `current` 非空，`current->pid` 有效。

**Post-Condition**：
- 返回 `current->pid`。

**Requirements**：
- 不返回 `current->tf` 中的寄存器值。

## 10. sys_putc

**Pre-Condition**：
- `arg[0]` 是要输出的字符，按 `int` 解释。

**Post-Condition**：
- 调用 `cputchar((int)arg[0])` 输出字符。
- 返回 `0`。

**Requirements**：
- 不直接操作控制台寄存器，统一复用 `cputchar`。

## 11. sys_pgdir

**Pre-Condition**：
- 无参数。

**Post-Condition**：
- 调用 `print_pgdir()` 输出当前页表信息。
- 返回 `0`。

**Requirements**：
- 不修改页表内容。
- 若基线缺少 `print_pgdir()` 的定义，只允许在 `kern/mm/pmm.c` 末尾补充该辅助函数：遍历 `boot_pgdir_va` 的 Sv39 页表，跳过无效项，分别打印有效的 PDE/PTE 区间；riscv64 没有 x86 的 VPT/VPD 自映射，不能照搬 x86 写法。

## 12. 验证要求

- `kern/trap/trap.c`、`kern/syscall/syscall.c` 必须能编译通过；整机链接依赖其他模块的 `do_*` 实现，若因其他模块缺失而链接失败，应如实报告，不能通过伪造空实现绕过。
- 官方注入测试 `test_lab5_syscall` 的预期行为：
  - `CAUSE_USER_ECALL` 且 `a0 = SYS_getpid` 时，`epc` 从 `0x1000` 变为 `0x1004`，`a0` 等于 `current->pid`。
  - `a0 = 0`（未注册编号）时，`a0` 变为 `-E_INVAL`。
- `pgdir` 用户程序应能正常输出页表并打印 `pgdir pass.`。
- `yield`、`badarg` 用户程序应能正常通过，分别验证 `sys_yield` 和 `sys_wait` 的参数检查。
- 最终以集成后的 `make grade` 结果为准；本模块不修改测试代码和评分脚本。
````
