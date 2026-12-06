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

---

## 功能模块二：创建加载第一个用户进程功能

**负责人：** 2414034-丁欣怡

````markdown
[PROMPT]

**任务**：修改 `kern/process/proc.c`，完成 Lab5 模块二：在 Lab4 线程创建基础上，创建第一个用户进程、装载 ELF、构造 U 模式返回现场，并等待、回收退出的子进程。

**操作要求**：必须修改实际文件，只补全模块二负责的函数及其私有辅助函数，保留 Lab4 标记和已有框架，不修改模块一、三、其他成员的 COW 实现、测试代码和评分脚本。与模块四共同约定 mm 的释放和父子关系维护。

**输出要求**：使用实际 RV64 Sv39 接口，保留函数签名和 Trap frame 布局；按正常、失败和边界路径实现，区分本地编译、依赖整合、运行验证的实际结果。

[RELY]

**资源与结构：** `proc_struct` 包含 `state/pid/runs/kstack/need_resched/parent/mm/context/tf/pgdir/flags/name/list_link/hash_link/exit_code/wait_state/cptr/yptr/optr`。`mm_struct` 包含 `mmap_list/pgdir/mm_count`；VMA 为 `[vm_start, vm_end)`，具有 `VM_READ/VM_WRITE/VM_EXEC/VM_STACK`。`trapframe` 包含 gpr、status、epc、tval、cause；context.ra/sp 分别用于进入 `forkret` 及定位现场。

**宏与常量：** `ELF_MAGIC`、`ELF_PT_LOAD`、`ELF_PF_R/W/X`、`USER_ACCESS`、`KERN_ACCESS`、`USTACKTOP`、`USTACKSIZE`、`KSTACKSIZE`、`PGSIZE`、`PTE_V/U/R/W/X`、`SSTATUS_SPP/SPIE/SIE`、`SATP_MODE_SV39`、`RISCV_PGSHIFT`、`PROC_NAME_LEN`、`CLONE_VM`、`WT_CHILD`、`PF_EXITING`、`E_INVAL_ELF/E_INVAL/E_NO_MEM/E_BAD_PROC/E_KILLED`。

**可用函数和符号：** `mm_create/mm_map/mm_destroy/mm_count_inc/mm_count_dec`、`setup_pgdir/put_pgdir`、`pgdir_alloc_page/get_pte/page_remove/unmap_range`、`alloc_pages/free_pages/page2kva/PADDR`、`kmalloc/kfree`、`user_mem_check/copy_to_user`、`set_proc_name/find_proc/unhash_proc/remove_links/put_kstack`、`local_intr_save/restore/schedule/wakeup_proc`、`nr_free_pages/kallocated`、`forkret/forkrets/kernel_thread_entry`、`KERNEL_EXECVE/KERNEL_EXECVE2`、`TEST/TESTSTART/TESTSIZE`、`boot_pgdir_pa/boot_pgdir_va`。`set_proc_name` 固定复制 `PROC_NAME_LEN` 字节，传入补零的固定长度缓冲区。模块三必须在创建子进程时调用 `set_links()`，而非仅向全局链表插入。

[GUARANTEE]

```c
static int init_main(void *arg);
static struct proc_struct *alloc_proc(void);
int kernel_thread(int (*fn)(void *), void *arg, uint32_t clone_flags);
static void copy_thread(struct proc_struct *proc, uintptr_t esp, struct trapframe *tf);
int do_wait(int pid, int *code_store);
static int user_main(void *arg);
static int kernel_execve(const char *name, unsigned char *binary, size_t size);
int do_execve(const char *name, size_t len, unsigned char *binary, size_t size);
static int load_icode(unsigned char *binary, size_t size);
```

允许添加限定作用域的 `static` 辅助函数，用于完整 User mm 销毁、页表切换、用户缓冲区检查及 ELF 验证；不更改其他模块对外接口。

[SPECIFICATION]

## 1. alloc_proc

**Pre-Condition**：kmalloc 与启动页表已初始化。

**Post-Condition**：成功返回 `PROC_UNINIT`、pid=-1、pgdir=`boot_pgdir_pa` 的 PCB；其余字段为安全初值，链表节点初始化。

**Case 1**：成功分配时将新旧字段全部初始化，包括 `exit_code=0`、`wait_state=0`、`cptr/yptr/optr=NULL`。

**Case 2**：分配失败返回 NULL，不登记、不分配正式 PID。

**Requirements**：保留 Lab4 的初始化约定，允许后续模块三统一完成创建和登记。

## 2. kernel_thread

**Pre-Condition**：fn 是有效内核线程入口，当前进程满足 do_fork 创建条件。

**Post-Condition**：返回新线程 PID 或传播负错误码；新线程首次进入 S 模式的 `kernel_thread_entry`，执行 fn(arg)。

**Case 1**：fn 有效时按上述约定创建线程，传播 PID 或 do_fork 的错误码。

**Case 2**：fn 为 NULL 时返回 `-E_INVAL`，不创建线程。

**Requirements**：清零临时 Trap frame，设置 s0=fn、s1=arg、epc=kernel_thread_entry；SPP、SPIE 置位，SIE 清零；通过 `do_fork(clone_flags | CLONE_VM, 0, &tf)` 创建，不能直接执行 fn。

## 3. copy_thread

**Pre-Condition**：子进程具有独立内核栈，传入的 tf 有效；非零 esp 为有效恢复栈地址。

**Post-Condition**：将现场复制到子进程自己的内核栈顶部；子进程 a0=0；context.ra=forkret、context.sp=子进程 tf。

**Case 1**：esp 为 0，恢复后使用内核栈（tf 地址）。

**Case 2**：esp 非零，保留调用者提供的用户栈指针；保留输入的 EPC 和特权级。

**Requirements**：不能让子进程引用父进程或临时局部 Trap frame；首次恢复遵循 `forkret → forkrets → __trapret → sret`。

## 4. load_icode

**Pre-Condition**：current 的旧 mm 已解除，`current->tf` 有效；binary 是稳定可读的内核缓冲区，size 为其实际长度。

**Post-Condition**：成功构造新的用户 mm、页表、VMA、ELF 内容、BSS 和用户栈，安装新页表并构造可返回 U 模式的 Trap frame；失败释放本次取得的全部资源，不发布半完成 mm。

**Case 1**：解析合法 ELF。检查文件头、程序头表长度和偏移、可加载段的文件/内存长度、地址范围、算术溢出、入口位于可执行段。建立对应 VMA 和实际页面，按页复制 p_filesz 字节，所有页先清零，确保 BSS 和页内未覆盖部分为零。设置与 ELF 标志对应的用户读写执行权限；本课程静态 ELF 的向页对齐区间须不重叠，非法或不支持的布局以负错误码拒绝。栈建立合法 VM_STACK 区间，保留底部保护页并预分配其余页面。

**Case 2**：非法 ELF、越界或者冲突，返回 `-E_INVAL_ELF`；任何已建地址空间完整回滚。

**Case 3**：分配 mm、根页表、VMA、用户页或页表页失败，返回对应错误码，按资源所有权回收，不泄漏。

**Requirements**：通过内核直映地址复制数据，不依赖尚未激活的用户映射。`mm->pgdir` 是内核虚拟地址，`proc->pgdir` 是物理地址；使用 RV64 Sv39 satp 编码且刷新 TLB。新 tf 清零，epc=ELF e_entry，sp=USTACKTOP，SPP/SIE 清零、SPIE 置位，保留内核访问用户内存所需的状态约定。只有全部成功才增加 mm 引用计数并发布 current 的 mm/pgdir/现场。

## 5. do_execve

**Pre-Condition**：current、tf 有效；name/binary 和长度来自当前地址空间或可信内核缓冲区。

**Post-Condition**：成功保留当前 PID、PCB、内核栈和父子关系，但替换用户映像及名称；失败按阶段返回负错误码或进入安全退出流程。

**Case 1**：验证名称和二进制的地址范围。名字截断到 PROC_NAME_LEN 并补零；若输入来自旧用户 mm，应在释放旧地址空间之前复制二进制到独立内核缓冲区（逐页检查有效 PTE 和实际读权限），按精确页数分配、释放暂存资源。随后切换安全页表、减少旧 mm 引用，最后一个引用消失时彻底销毁旧 mm，再调用 load_icode。

**Case 2**：参数或暂存分配失败，返回错误并保留旧映像。

**Case 3**：旧映像已解除后装载失败，清理新建资源和暂存资源，调用 do_exit(error)，不返回已被销毁的用户程序。

**Requirements**：不将 ELF 文件偏移当成运行虚拟地址，不读已释放的用户内存，不使用 x86 CR3 或 Sv32 的 lsatp。

## 6. kernel_execve

**Pre-Condition**：当前进程为 S 模式内核线程，拥有独立 kstack 且 mm=NULL；name/binary 指向已嵌入内核的稳定数据。

**Post-Condition**：成功时经 Trap 返回直接开始 U 模式用户入口，不返回旧的内核线程调用链；失败不跳转无效入口，由 exec 或内核线程返回路径完成退出处理。

**Case 1**：在内核栈顶部准备有效 tf，在关闭 SIE 的情况下调用 do_execve，成功后交给已有 forkrets 进入 __trapret/sret。

**Case 2**：参数准备失败并返回时，恢复原中断状态并传播错误；不可恢复的加载失败由 do_execve 的退出路径处理。

**Requirements**：不能只调用 do_execve 就宣称已切换 U 模式，不在内核主动执行用于 SBI 的 S-mode ecall 代替用户态系统调用。返回前保护 sscratch 和内核栈约定，成功路径不重新开启 SIE，交由 sret 恢复。

## 7. user_main

**Pre-Condition**：当前为 init_main 创建的内核线程，编译时用户程序已经链接进内核镜像。

**Post-Condition**：选择正确的嵌入式 ELF 并调用 kernel_execve；成功不返回旧执行流，若 kernel_execve 返回错误，将其返回给 kernel_thread_entry 的退出路径。

**Case 1**：定义 TEST 时，通过 KERNEL_EXECVE2(TEST, TESTSTART, TESTSIZE) 启动对应评分程序。

**Case 2**：未定义 TEST 时，通过 KERNEL_EXECVE(exit) 启动课程示例 exit。

**Requirements**：复用真实的镜像链接符号，不从宿主机或尚未实现的文件系统读取 ELF，不把评分程序写死。

## 8. do_wait

**Pre-Condition**：当前线程及进程管理结构有效，模块三子进程登记遵循 set_links；非 NULL 的 code_store 是调用者可写地址。

**Post-Condition**：成功回收一个匹配的僵尸子进程并返回 0，可选写入退出码；无匹配子进程返回 `-E_BAD_PROC`；非法退出码地址返回 `-E_INVAL` 且不回收子进程。

**Case 1**：pid>0 只查询属于当前线程的指定子进程；pid=0 遍历整条子进程链，优先选择已退出的子进程。

**Case 2**：存在匹配子进程但尚未退出，设当前为 PROC_SLEEPING、wait_state=WT_CHILD，调度后循环重查；若已设置 PF_EXITING，则进入 do_exit(-E_KILLED)。

**Case 3**：存在匹配的僵尸子进程，先写退出码，再在保护临界区内通过 unhash_proc/remove_links 解除登记，随后释放其内核栈与 PCB。不得回收非子进程或正在运行的子进程。

**Case 4**：pid<0、没有匹配子进程返回 -E_BAD_PROC；非空非法 code_store 返回 -E_INVAL，不破坏父子关系。

**Requirements**：检查 VMA 和实际用户 PTE 写权限，跨页检查，防止写入无映射的栈区；每次睡眠醒来重新验证。检查/睡眠、唤醒及解除登记需要保持单 hart 上的原子性；保存、恢复原中断状态。本模块针对普通提前分配、非 COW 的地址空间；后续 COW Challenge 需与其负责人对齐写入共享只读页的处理接口，不能直接绕过页表权限。

## 9. init_main

**Pre-Condition**：initproc 是 PID1 内核线程，进程管理和 kmalloc 已初始化。

**Post-Condition**：创建第一个 user_main 线程，回收全部用户进程及被托管的孤儿进程，验证进程树、登记与内存资源；继续保留 initproc。

**Requirements**：检查创建返回值和父子关系；循环 do_wait(0,NULL) 直至无子进程；只在实际资源检查通过后输出 `init check memory pass.`。完成后进入既有内核监控路径供评分的 readline 断点停止；不令 init 退出。若动态分配器保留页导致严格空闲页检查失败，应如实定位，不通过省略检查获得评分。

## 10. 验证

编译模块对象与整机，整合后在课程 QEMU 4.1.1 中依次运行 hello、testbss、exit、badarg、waitkill 等，并使用原评分脚本。记录失败资源路径、BSS、首次 U-mode 返回和退出码；不得改动评分或用参考依赖副本的结果声称主分支已通过。
````

---

## 功能模块三：复制用户进程功能

**负责人：** 2412604-刘泽民

````markdown
[PROMPT]
**任务**：基于现有 Lab5 源码，实现复制用户进程功能。修改 `kern/process/proc.c` 中的 `do_fork` 和 `copy_mm`、`kern/mm/vmm.c` 中的 `dup_mmap`、`kern/mm/pmm.c` 中的 `copy_range`，使子进程拥有自己的进程控制块、内核栈、trapframe 和相应的用户地址空间映像，能够继承父进程的程序和数据，并独立运行、调度和退出。

**操作要求**：必须在项目中修改实际文件，在 `lab5 function3 YOUR CODE` 对应位置完成实现或更新，保留已有的正确逻辑和实验注释。除保证本模块正确性所需的必要修改外，不修改其他功能模块，不实现 COW 机制。

**输出要求**：直接进行文件操作，使用下面 [RELY]、[GUARANTEE]、[SPECIFICATION] 部分的信息，以工程中的真实代码为准。保持代码风格一致，逻辑清晰，充分复用已有接口，避免冗余判断、重复代码和不必要的封装，注释主要说明关键的系统约束。

[RELY]
**相关宏定义**
`CLONE_VM`、`MAX_PROCESS`、`MAX_PID`、`KSTACKSIZE`、`PGSIZE`、`USER_ACCESS`、`PTE_V`、`PTE_USER`、`PROC_RUNNABLE`、`E_NO_MEM`、`E_NO_FREE_PROC`。

**相关数据结构**
- `proc_struct`：`pid`、`state`、`parent`、`cptr`、`yptr`、`optr`、`kstack`、`mm`、`pgdir`、`context`、`tf`、`list_link`、`hash_link`。
- `mm_struct`：`mmap_list`、`mmap_cache`、`pgdir`、`map_count`、`mm_count`、`mm_lock`。
- `vma_struct`：`vm_mm`、`vm_start`、`vm_end`、`vm_flags`、`list_link`。
- `trapframe`、`context`、`Page`、`pde_t`、`pte_t`。

**相关全局变量**
`current`、`proc_list`、`hash_list`、`nr_process`、`boot_pgdir_va`、`boot_pgdir_pa`。

**可用函数**
- 进程管理：`alloc_proc`、`setup_kstack`、`put_kstack`、`copy_thread`、`get_pid`、`set_links`、`hash_proc`、`wakeup_proc`。
- 虚拟内存管理：`mm_create`、`mm_destroy`、`setup_pgdir`、`put_pgdir`、`exit_mmap`、`mm_count_inc/dec`、`lock_mm/unlock_mm`、`vma_create`、`insert_vma_struct`、`find_vma`。
- 物理内存管理：`get_pte`、`page_insert`、`page2kva`、`pte2page`、`alloc_page`、`free_page`、`unmap_range`、`exit_range`、`tlb_invalidate`。
- 其他接口：`local_intr_save/local_intr_restore`、`PADDR`、`memcpy`、`kfree` 及已有链表操作接口。

**关键资源关系**
- `mm->pgdir` 为页表根节点的内核虚拟地址，`proc->pgdir` 为对应的物理地址。
- `mm_count` 表示共享该 mm 的进程数量，`Page.ref` 表示物理页面的引用计数。
- `set_links` 同时维护进程链表、父子及兄弟进程关系和进程数量。
- `page_insert` 负责建立页表映射并维护页面引用计数和 TLB 状态。

[GUARANTEE]
必须实现或修改的主要接口：
```c
// kern/process/proc.c
int do_fork(uint32_t clone_flags, uintptr_t stack, struct trapframe *tf);
static int copy_mm(uint32_t clone_flags, struct proc_struct *proc);

// kern/mm/vmm.c
int dup_mmap(struct mm_struct *to, struct mm_struct *from);

// kern/mm/pmm.c
int copy_range(pde_t *to, pde_t *from, uintptr_t start, uintptr_t end, bool share);
```
允许添加必要的内部辅助函数（建议设为 static），不改变已有接口的签名及语义。

[SPECIFICATION]
## do_fork
**Pre-Condition**：`current` 指向当前进程，`tf` 指向有效的 trapframe，`stack` 为子进程恢复执行时使用的栈指针，内核线程创建时允许为 0。
**Post-Condition**：成功时返回子进程 PID，子进程具有完整的执行环境并进入可运行状态；失败时返回相应的负错误码，不遗留进程资源或不完整的进程关系。
**Case 1：创建成功**：子进程拥有独立的进程控制块、内核栈、trapframe 和调度上下文，地址空间符合 `clone_flags` 指定的语义。正确建立 PID、父子及兄弟进程关系、进程链表和哈希表，使父进程得到子进程 PID，子进程从 0 返回，并能够被调度器立即看到。
**Case 2：创建失败**：进程数量达到上限时返回 `-E_NO_FREE_PROC`；资源分配或地址空间复制失败时返回相应的负错误码，释放本次创建取得的全部资源，包括已经取得的 mm 引用。
**Requirements**：进程数量检查、PID 分配、进程关系及状态修改应统一在关中断临界区内完成，不在临界区外做重复的进程数量预检查。进程数量不得重复增加，执行环境准备完整后才能唤醒子进程，退出临界区时恢复原有的中断状态。

## copy_mm
**Pre-Condition**：`proc` 指向尚未取得用户地址空间的子进程，父进程的地址空间处于一致状态。
**Post-Condition**：成功时返回 0，子进程的 mm、页表及引用计数符合地址空间处理方式；失败时返回相应的负错误码，不破坏父进程的地址空间，不遗留本次取得的资源。
**Case 1：内核线程**：父进程没有用户地址空间时，子进程的 mm 为 NULL，使用启动页表，不复制用户页面。
**Case 2：共享地址空间**：父进程具有用户地址空间且设置 `CLONE_VM` 时，子进程与父进程共享同一个 mm 和页表，并增加 mm 的引用计数。
**Case 3：复制地址空间**：父进程具有用户地址空间且未设置 `CLONE_VM` 时，子进程拥有独立的 mm、页表和用户地址空间映像，正确设置 mm 引用计数及页表根节点的物理地址。
**Requirements**：复制父进程的地址空间时应进行适当的锁保护，并保留 `setup_pgdir` 与 `dup_mmap` 返回的底层错误码。复制失败时完整回收已建立的虚拟内存区域、用户页映射、页表页和 mm，不释放共享的内核映射。mm 的最终回收应在引用计数为 0 时进行。

## dup_mmap
**Pre-Condition**：`from` 和 `to` 为相互独立的 mm，均具有有效页表，目标 mm 尚未建立用户虚拟内存区域，源 mm 受到适当的锁保护。
**Post-Condition**：成功时返回 0，按 vma 粒度复制源 mm 的合法虚拟内存区域，并完整复制各区域对应的实际页面映射；失败时返回相应的负错误码，已建立的资源保持可被上层完整回收的状态。
**Requirements**：保持 vma 的区间、顺序和权限一致，正确维护归属关系及 `map_count`，不得产生非法或重叠的地址空间。各区域采用普通页面复制语义，原样传递 `copy_range` 返回的底层错误码，不修改源 mm，不遗留脱离目标 vma 管理的页面映射。

## copy_range
**Pre-Condition**：`from` 和 `to` 为相互独立的有效页表，`[start, end)` 为按页对齐的合法用户地址区间，目标区间尚未建立映射。本模块普通 fork 路径中 `share` 为 false。
**Post-Condition**：成功时返回 0，目标区间与源区间具有一致的虚拟地址映射、页面内容和访问权限，有效映射对应不同的物理页面；失败时返回相应的负错误码。
**Case 1：源页面存在有效映射**：完整复制源页面的 `PGSIZE` 字节内容，建立目标虚拟地址到新物理页面的映射，保持原有访问权限。
**Case 2：源页面不存在有效映射**：保持目标地址未映射，不额外分配源页表或目标数据页。
**Case 3：资源分配失败**：物理页面分配失败时返回 `-E_NO_MEM`，页表映射失败时释放未成功建立映射的目标物理页并原样返回 `page_insert` 的错误码，保证已建立的映射和页表页能够被上层完整回收。
**Requirements**：正确区分物理页号与权限位，维护页面引用计数和 TLB 状态，不扩大原页面的访问权限，不破坏父进程的地址空间。保留 `share` 参数，不引入写时复制或可写页面共享机制。

## 模块验证
- 保留原有的内核线程创建和调度功能。
- 普通 fork 的父子进程返回值正确，用户地址空间内容一致且相互独立。
- `CLONE_VM` 路径正确共享地址空间并维护引用计数。
- 进程树、进程链表、哈希表和进程数量保持一致。
- 资源分配失败时无资源泄漏，页表回收不误释放其他有效映射及共享的内核映射。
````

---

## 功能模块四：其余系统调用功能

**负责人：** 2414034-丁欣怡

````markdown
[PROMPT]

**任务**：修改 `kern/process/proc.c`，实现 Lab5 模块四的进程退出、主动让出及指定进程终止功能，与模块二 do_wait 构成两阶段回收闭环。

**操作要求**：必须修改实际文件，仅实现 do_exit、do_yield、do_kill 及二、四共用的私有辅助函数。不代改模块三的创建/复制、模块一的系统调用分发、时钟/异常处理，亦不修改评分脚本。

**输出要求**：遵循工程现有状态机、引用计数与进程树约定，明确失败语义、临界区和退出后不可继续执行。

[RELY]

`current/idleproc/initproc`，`proc_struct` 的 `mm/pgdir/state/exit_code/parent/cptr/optr/yptr/wait_state/flags/need_resched`，`PROC_RUNNABLE/PROC_SLEEPING/PROC_ZOMBIE`，`PF_EXITING/WT_CHILD/WT_INTERRUPTED`，`E_INVAL/E_KILLED`。可用接口包括 `find_proc`、`mm_count_dec`、`unmap_range/page_remove/put_pgdir/mm_destroy`、`local_intr_save/restore`、`wakeup_proc`、`schedule`；`boot_pgdir_pa` 保证释放当前用户页表前可切换到安全内核地址空间。`trap()` 在返回用户态前检查 PF_EXITING 和 need_resched；`wakeup_proc` 将等待状态清零。

[GUARANTEE]

```c
int do_exit(int error_code);
int do_yield(void);
int do_kill(int pid);
```

可添加模块私有的 mm 销毁/解绑辅助函数，与模块二 exec 和 load 失败回滚复用，不改公开接口。

[SPECIFICATION]

## 1. do_exit

**Pre-Condition**：current 有效；idleproc 和 initproc 不允许正常退出。

**Post-Condition**：当前进程状态为 PROC_ZOMBIE，退出码已保存，用户地址空间引用已释放，等待的父进程得到通知，子进程全部归 initproc；最后调度且退出者不会再返回执行。

**Case 1**：存在 mm 时先切换到内核页表并刷新 TLB，解除当前 mm 引用，引用归零时释放用户页面、其独有的 Sv39 各级页表和 VMA/mm 元数据；共享 mm 仍有引用时保留资源。

**Case 2**：内核线程无 mm，无需重复清理用户地址空间。无论何种线程，都在保护的临界区标记僵尸、保存退出码、清除自己的 wait_state，并唤醒睡眠且等待子进程的父线程。

**Case 3**：退出线程存在子进程，完整维护 cptr/optr/yptr 链和 parent，将所有子进程（含已有僵尸）转交 initproc；若 init 正等待且接收了僵尸则唤醒。全局链表、哈希表和计数在此阶段不移除、不变更，执行者的内核栈和 PCB 由父进程 do_wait 释放。

**Case 4**：idle 或 init 请求退出，拒绝进入僵尸态并通过框架 panic 诊断非法退出。

**Requirements**：不要释放正在使用的内核栈，不能将正在使用的 SATP 页表释放。现有 `exit_range` 只扫描传入的部分范围，存在父级表过早释放或遗留页表风险；针对整个 mm 销毁，从所有用户 VMA 解除叶子映射后，完整检查其独有的低地址范围页表层级并逐级释放，保持共享的内核根表项，局部失败映射也可回滚。引用计数必须为零才能销毁，不能在其他使用者仍引用 mm 时释放。最终 schedule 后若意外返回应当 panic。

## 2. do_yield

**Pre-Condition**：current 有效。

**Post-Condition**：current->need_resched 为 1，返回 0，不改进程状态、退出码和地址空间。

**Requirements**：实际切换由既有 trap 返回路径完成，不在 yield 中销毁或阻塞当前进程。

## 3. do_kill

**Pre-Condition**：进程管理结构已初始化，pid 是调用者指定的目标编号。

**Post-Condition**：合法目标设置 PF_EXITING，若其处于可中断睡眠则唤醒，返回 0；错误时不改变其他进程状态。

**Case 1**：目标存在、未退出且未设置 PF_EXITING，设置退出标志；若状态为 PROC_SLEEPING 且 wait_state 包含 WT_INTERRUPTED，则调用 wakeup_proc。

**Case 2**：无效/不存在、idle、init 或已经成为僵尸的 PID 返回 `-E_INVAL`；同一活进程重复收到终止请求返回 `-E_KILLED`。

**Requirements**：查找、状态判断和标志更新处于保护临界区，恢复原中断状态。不在调用者执行现场中销毁目标资源；目标在返回用户态或被中断的 wait 路径执行 do_exit(-E_KILLED)。时钟中断能否使忙循环获得重调度由模块一/调度整合保证。

## 4. 验证

目标为通过 test_lab5_process_control 中 yield、非法 kill、非法 wait 检查；与模块二和三整合后运行 exit、yield、spin、waitkill、forktest。验证退出码、重复回收、孤儿进程、共享 mm 引用与实际回收，不虚报运行结果。
````
