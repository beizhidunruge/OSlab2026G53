# 操作系统实验报告

## 实验基本信息

| 项目 | 内容 |
|------|------|
| **实验名称** | lab5: 用户程序 |
| **小组成员** | 2412591-贺翰林、2412604-刘泽民、2414034-丁欣怡 |
| **完成日期** | YYYY-MM-DD |

### 小组分工

练习如何分工？

| 成员 | 负责的练习/模块 |
|------|----------------|
| 2412591-贺翰林 | 功能模块一：用户态系统调用功能；Challenge 2 |
| 2414034-丁欣怡 | 功能模块二：第一个用户进程；功能模块四：进程退出、让出与终止 |
| 2412604-刘泽民 | 功能模块三：复制用户进程；Challenge 1（COW） |

实验报告如何分工？

各自完成所负责的模块、练习和 Challenge 的章节；刘泽民补充模块三、COW 和测试记录；丁欣怡补充模块二、模块四；贺翰林负责基础信息、整体逻辑、模块一、Challenge 2以及最终整合与格式统一。

---

## 一、实验目的

本实验的主要目的是：

1. 了解第一个用户进程从内核线程过渡到用户态执行的完整创建与启动过程；
2. 了解系统调用框架的实现机制，掌握用户态 `ecall`、异常入口、系统调用分发和返回用户态的完整链路；
3. 了解 ucore 如何通过 `fork`、`exec`、`exit`、`wait` 等系统调用管理用户进程的生命周期；
4. 理解用户态与内核态切换时 `trapframe`、内核栈、用户栈和 `sret` 的配合关系；
5. 学习使用标准提示词结构驱动 AI 生成操作系统核心代码，并通过真实编译、QEMU 运行和官方测试验证结果。

---

## 二、实验环境

你们使用的 AI 工具

| 成员 | AI 编程工具 | 底层模型 | 备注 |
|------|------------|---------|------|
| 2412604-刘泽民 | Claude Code（VS Code 插件） | DeepSeek-V4.1-Flash | |
| 2414034-丁欣怡 | Codex | GPT-6.2 Sol | |
| 2412591-贺翰林 | DeepSeek Harness | DeepSeek-V4.1-Flash | |

---

## 三、实验整体逻辑分析

### 3.1 本章节的逻辑主线

本章围绕“用户程序如何运行在 ucore 之上”展开。lab4 结束时，系统里只有共享内核地址空间的内核线程；lab5 需要把执行流从内核态推进到用户态，并让用户程序能够通过系统调用请求内核服务。

整章可以概括为三条相互衔接的链路：

1. **用户态进入内核态的链路**：用户库把系统调用号和参数放入 `a0~a5`，执行 `ecall`；CPU 从 U 态陷入 S 态，`trapentry.S` 保存现场；`exception_handler` 识别 `CAUSE_USER_ECALL`，把 `epc` 前移并调用 `syscall()`；`syscall()` 查表分发到具体 `sys_*`，最终调用进程管理层的 `do_*`；返回值写回 `a0`，异常返回路径执行 `sret` 回到用户态。
2. **第一个用户进程的创建链路**：`proc_init` 创建 `idleproc` 和 `initproc`；`init_main` 再创建 `user_main` 内核线程；`user_main` 通过 `KERNEL_EXECVE`/`kernel_execve` 调用 `do_execve`，由 `load_icode` 解析 ELF、建立用户页表、装入代码段和数据段、创建用户栈并设置 `trapframe`；最后借 `__trapret` 和 `sret` 首次进入用户态。
3. **用户进程生命周期链路**：`fork` 复制父进程地址空间和上下文；`exec` 替换当前进程映像；`exit` 释放用户地址空间并把自己变成僵尸进程；`wait` 由父进程回收子进程的内核栈和 PCB；`yield` 和 `kill` 分别完成主动让出 CPU 和终止目标进程。

三条链路合在一起，形成了从“内核线程”到“用户进程”，再到“用户进程被复制、替换、等待和回收”的完整闭环。

启动链可以概括为：

```text
kern_init
  → pmm_init / vmm_init
  → proc_init
      → idleproc
      → kernel_thread(init_main) → initproc
          → kernel_thread(user_main) → user_main
              → kernel_execve
                  → do_execve
                      → load_icode
                          → __trapret → sret
                              → 用户程序第一条指令
                                  → ecall
                                      → exception_handler → syscall → sys_* → do_*
                                          → sret
```

### 3.2 功能的逐步实现

本章按以下顺序实现，顺序由依赖关系决定：

1. **先完成练习 0：迁移 lab2/3/4 代码并扩展 `RESTORE_ALL`**。
   `page_init`、`page_insert/page_remove`、lab3 的中断/异常处理、`schedule`、`switch_to`、`alloc_proc`、`do_fork` 等是 lab5 所有功能的基础；`RESTORE_ALL` 还必须从“只支持内核态返回”扩展为“根据 `SSTATUS_SPP` 区分返回内核态还是用户态”，否则第一次 `sret` 无法正确回到 U 态。

2. **接着实现功能模块一：系统调用框架**。
   用户程序要先能通过 `ecall` 进入内核并获得服务，后续的 `exec`、`fork`、`exit`、`wait` 才有入口。先把 `exception_handler` 的 `CAUSE_USER_ECALL` 分支、`syscall()` 分发表和 9 个 `sys_*` 包装函数打通，形成“用户态请求 → 内核语义”的通道。

3. **再实现功能模块二：第一个用户进程**。
   系统调用通道有了，但还没有用户进程可以发起调用。因此需要 `alloc_proc`/`kernel_thread`/`init_main`/`user_main`/`kernel_execve`/`do_execve`/`load_icode` 把内核线程转换成用户进程，并用 `do_wait` 让启动阶段的父进程能够收束。

4. **然后实现功能模块三：复制用户进程**。
   第一个用户进程运行起来后，`fork` 才能复制它的 `mm`、页表和 `trapframe`；`copy_mm`、`dup_mmap`、`copy_range` 共同保证子进程拥有独立的用户地址空间。

5. **最后实现功能模块四：退出、让出与终止**。
   `do_exit` 依赖 `exit_mmap`、`put_pgdir`、`mm_destroy` 和 `do_wait` 的配合；`do_yield`、`do_kill` 则把调度和进程状态收束到同一套生命周期中。至此 `fork/exec/exit/wait` 才能形成闭环。

6. **Challenge 1（COW）和分支任务（gdb）放在必做链路稳定之后**。
   COW 会同时影响 `fork` 的页表复制、缺页异常和 `exit` 的引用计数，必须在必做测试全绿后单独分支推进；gdb 调试 `ecall/sret` 则需要一个能正常运行的 `hello`/`exit` 用户程序作为观测对象。

---

## 四、实验内容与实现

### 功能模块一：用户态系统调用功能

**负责人：** 2412591-贺翰林

#### 模块功能描述

**需要实现/修改的函数：**

```c
void exception_handler(struct trapframe *tf);          // kern/trap/trap.c

void syscall(void);                                    // kern/syscall/syscall.c
static int sys_exit(uint64_t arg[]);
static int sys_fork(uint64_t arg[]);
static int sys_wait(uint64_t arg[]);
static int sys_exec(uint64_t arg[]);
static int sys_yield(uint64_t arg[]);
static int sys_kill(uint64_t arg[]);
static int sys_getpid(uint64_t arg[]);
static int sys_putc(uint64_t arg[]);
static int sys_pgdir(uint64_t arg[]);

void print_pgdir(void);                                // kern/mm/pmm.c，供 sys_pgdir 使用
```

**功能说明：**

本模块是用户态与内核态之间的“转接层”。用户程序不能直接调用内核函数，只能把系统调用号和参数放入约定寄存器，然后执行 `ecall` 主动触发异常。内核侧的职责分为三步：

1. **异常入口**：`exception_handler` 只处理 `CAUSE_USER_ECALL` 这一种系统调用异常：先把 `epc` 前移 4 字节，再调用 `syscall()`。`epc` 必须在前调用前推进，否则系统调用过程中若发生调度、进程切换，返回用户态时可能重复执行同一条 `ecall`。
2. **系统调用分发**：`syscall()` 从 `current->tf` 中取出系统调用号 `a0` 和参数 `a1~a5`，检查编号是否越界、分发表项是否为空，然后调用对应的 `sys_*`，最后把返回值写回 `a0`。
3. **内核语义落地**：`sys_*` 只做参数检查、用户指针检查和薄封装，真正的进程管理动作交给 `do_exit`、`do_fork`、`do_wait`、`do_execve`、`do_yield`、`do_kill`。这样系统调用层不重复实现进程/内存管理逻辑。

本模块与其它模块的边界如下：

- `sys_exit` 依赖丁欣怡负责的 `do_exit`；
- `sys_fork` 依赖刘泽民负责的 `do_fork`；
- `sys_wait` 依赖丁欣怡负责的 `do_wait`；
- `sys_exec` 依赖丁欣怡负责的 `do_execve`；
- `sys_yield`、`sys_kill` 依赖丁欣怡负责的 `do_yield`、`do_kill`；
- 本模块不实现任何 `do_*` 的内核语义，也不处理缺页异常。

#### 核心实现思路

##### 1. `exception_handler`：识别用户态 `ecall` 并前移 `epc`

`exception_handler` 保留 lab3 对非法指令、断点和未知异常的处理，只在 `switch` 前部增加 `CAUSE_USER_ECALL` 分支：

- 先将 `tf->epc` 加 4；
- 再调用 `syscall()`；
- 不在这里直接调用 `do_*`，也不重复写 `a0`。

这样 `trap()` 在返回用户态前看到的 `epc` 已经指向 `ecall` 的下一条指令；系统调用过程中即使发生调度，保存下来的返回地址也是正确的。

##### 2. `syscall`：统一分发和返回值写回

`syscall()` 的流程是：

1. 取 `current->tf`，若当前进程或 `trapframe` 无效则直接返回；
2. 从 `tf->gpr.a0` 取系统调用号；
3. 检查 `number >= NUM_SYSCALLS` 或 `syscalls[number] == NULL`，非法时把 `-E_INVAL` 写入 `a0` 并返回；
4. 把 `a1~a5` 复制到 5 个参数的数组；
5. 调用 `syscalls[number](arg)`；
6. 把返回的 `int` 写回 `tf->gpr.a0`。

`syscall()` 本身不调用 `schedule()`，也不直接改变进程状态；`sys_exit` 和 `do_exit` 内部可能触发调度，`sys_yield` 只设置 `need_resched`，最终由 `trap()` 在返回用户态前统一处理。

##### 3. `sys_*`：参数检查与语义转发

| 系统调用 | 参数 | 实现行为 | 关键注意点 |
|---|---|---|---|
| `sys_exit` | `arg[0]` 退出码 | 调用 `do_exit((int)arg[0])` | 正常不返回；不自行释放资源 |
| `sys_fork` | 无 | `do_fork(0, current->tf->gpr.sp, current->tf)` | `stack` 必须传父进程用户栈指针，不能传 0，也不能传 `CLONE_VM` |
| `sys_wait` | `arg[0]` pid，`arg[1]` store | `store` 非空时检查 `sizeof(int)` 可写，再调用 `do_wait` | 不把 `-1` 改写成 0；错误码由 `do_wait` 决定 |
| `sys_exec` | name、len、binary、size | 分别检查名字和二进制区间可读，再调用 `do_execve` | 按 `do_execve(name, len, binary, size)` 的四参数 ABI |
| `sys_yield` | 无 | 调用 `do_yield()` | 不直接 `schedule()` |
| `sys_kill` | `arg[0]` pid | 调用 `do_kill((int)arg[0])` | 不重复做 PID 判断 |
| `sys_getpid` | 无 | 返回 `current->pid` | 不读寄存器里的旧值 |
| `sys_putc` | `arg[0]` 字符 | 调用 `cputchar((int)arg[0])`，返回 0 | 不直接操作控制台寄存器 |
| `sys_pgdir` | 无 | 调用 `print_pgdir()`，返回 0 | 只读页表，不修改页表 |

用户指针检查集中在本模块的两个入口：

- `sys_wait` 的 `store`：`user_mem_check(current->mm, store, sizeof(int), 1)`；
- `sys_exec` 的 `name`/`binary`：分别按 `len`/`size` 做只读检查。

这样用户程序传入 `0xC0000000` 之类的非法地址时，`badarg` 测试会得到 `-E_INVAL`，而不是在内核里直接解引用导致页异常。

##### 4. `print_pgdir`：补齐基线缺失的页表打印接口

lab5 的 `pmm.h` 只声明了 `print_pgdir()`，但基线 `pmm.c` 中没有定义，`sys_pgdir` 直接链接会报 `undefined reference to print_pgdir`。因此我在 `kern/mm/pmm.c` 末尾补了一个直接遍历 Sv39 页表的实现：

- 对 `boot_pgdir_va` 按 `NPDEENTRY` 扫描，跳过无效项；
- 若 PDE 带 `PTE_R/PTE_W/PTE_X`，说明它是 1GB 大页叶子，直接按叶子打印，不能再当作页表指针用 `pde2page()` 解引用；
- 否则通过 `pde2page()`/`page2kva()` 找到下级页表，再按 `NPTEENTRY` 扫描 PTE；
- 复用已有的 `perm2str()` 和 `get_pgtable_items()`，只读页表，不改变任何映射。

这个函数是 `sys_pgdir` 的支撑代码，不参与系统调用分发；如果刘泽民在模块三中也补了同名函数，合并时需要去重。

#### 规格和提示词的写法

写提示词前先确认了三件事：

1. **改动范围**：本模块只改 `kern/trap/trap.c` 和 `kern/syscall/syscall.c`；`print_pgdir` 是基线缺失的依赖，单独允许补在 `kern/mm/pmm.c` 末尾。
2. **真实接口**：`struct trapframe` 的 `gpr.a0~a5`、`epc`、`cause`，`current->tf`，`CAUSE_USER_ECALL`，`SYS_*`，`syscalls[]` 和 `NUM_SYSCALLS`，`user_mem_check`，`do_*` 签名，`E_INVAL`，全部按工程实际定义抄录，避免 AI 凭记忆写成 x86 的 `tf_esp`/`tf_eip`/`int 0x80`。
3. **易错约束**：`epc` 必须先加 4；`syscall` 必须同时检查编号上界和 `NULL` 表项；`sys_fork` 的 `stack` 必须传 `current->tf->gpr.sp`；`sys_wait`/`sys_exec` 必须先做 `user_mem_check`；不允许在本模块伪造 `do_*` 空实现来绕过链接错误。

`[PROMPT]` 写清楚两个目标文件和整条调用链，`[RELY]` 给出真实结构体、宏和可用函数，`[GUARANTEE]` 列出 1 个异常入口、1 个分发函数和 9 个 `sys_*` 的签名，`[SPECIFICATION]` 按前置条件、后置条件、正常/非法分支和特殊约束逐项描述。最终提示词也同步记录了 `print_pgdir` 的例外说明。

#### 最终提示词

以下是经过迭代优化后，最终成功实现该功能的提示词：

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

#### 实现迭代过程

本模块的实现经历了 2 次迭代。

---

##### 第一次迭代

**生成结果：**

按提示词生成了 `exception_handler` 的 `CAUSE_USER_ECALL` 分支、`syscall()` 分发函数和 9 个 `sys_*` 包装函数。

**遇到的问题：**

- **问题 1：`syscalls[]` 在函数定义前引用 `sys_*`**。C 编译器在数组初始化时还看不到后面的 `static` 函数定义，`sys_exit` 等符号未声明。
  - 解决：在 `syscalls[]` 之前补 9 个 `static int sys_*(uint64_t arg[]);` 前置声明。
- **问题 2：`syscall.c` 使用了 `-E_INVAL`，但没有包含 `error.h`**。
  - 解决：补充 `#include <error.h>`。
- **问题 3：`sys_wait`/`sys_exec` 使用 `user_mem_check`，但编译器报隐式声明**。`syscall.c` 原来只包含了 `pmm.h`，没有包含声明该函数的 `vmm.h`。
  - 解决：补充 `#include <vmm.h>`，消除隐式声明，避免返回值被错误解释。
- **问题 4：链接时报 `undefined reference to print_pgdir`**。基线只有声明，没有定义。
  - 解决：在 `kern/mm/pmm.c` 末尾补 `print_pgdir()` 的 Sv39 遍历实现，并同步更新提示词，允许这一处必要的 pmm.c 改动。

**问题解决策略：**

- 把“前置声明”“缺少头文件”“基线缺少 `print_pgdir`”写回 `[RELY]`/`[GUARANTEE]` 和操作要求，避免后续重新生成时再次出现；
- 明确要求不要用伪造的 `do_*` 空实现解决链接错误，链接失败时必须区分“本模块未完成”和“其它模块未交付”。

---

##### 第二次迭代

**遇到的问题：**

- `print_pgdir()` 首次运行时在 QEMU 中触发异常。原因是启动页表的最后一项是 1GB 大页叶子（`VRWXAD` 全置位），代码却把它当作页表指针，调用 `pde2page()` 后访问了非页表物理页。
  - 解决：在遍历 PDE 时先判断 `PTE_R | PTE_W | PTE_X`，若是叶子则直接打印 1GB 映射，不再访问下级页表；非叶子才通过 `pde2page()`/`page2kva()` 继续扫描。

**最终结果：**

- `kern/trap/trap.c`、`kern/syscall/syscall.c`、`kern/mm/pmm.c` 均编译通过，无 warning；
- 临时副本中注入官方 `tools/test_lab5.c` 后，QEMU 输出 `[Test Syscall] PASS`；
- `[Test Process Create] PASS` 和 `[Test Process Control] PASS` 在临时 `do_*` 验证桩下通过，用于确认模块一没有破坏既有链路；
- 整机 `make` 目前只剩 `do_wait`、`do_execve`、`do_yield`、`do_kill` 四个未定义符号，属于丁欣怡负责的模块二/四尚未交付，符合当前分支进度。

**关键改进点总结：**

1. 在 `[RELY]` 中明确 `current->tf`、`gpr.a0~a5`、`CAUSE_USER_ECALL`、`NUM_SYSCALLS` 等真实定义，避免 AI 套用 x86 的中断帧；
2. 在 `[SPECIFICATION]` 中把 `epc += 4` 的时序、非法编号返回 `-E_INVAL`、`sys_fork` 的 `stack` 参数、`sys_wait`/`sys_exec` 的用户指针检查写成硬性约束；
3. 明确“只做转接、不实现 `do_*`”，防止 AI 在 `syscall.c` 中生成伪造的进程管理逻辑；
4. 对 `print_pgdir` 的基线缺失做了单独说明，并在实现中处理 Sv39 的 1GB 叶子表项，避免 `print_pgdir` 自身触发缺页。

---

### 功能模块二：创建加载第一个用户进程功能

**负责人：** 2414034-丁欣怡

#### 模块功能描述

**需要实现/修改的函数：**

```c
static int init_main(void *arg);
static struct proc_struct *alloc_proc(void);
int kernel_thread(int (*fn)(void *), void *arg, uint32_t clone_flags);
int do_wait(int pid, int *code_store);
static int user_main(void *arg);
static int kernel_execve(const char *name, unsigned char *binary, size_t size);
int do_execve(const char *name, size_t len, unsigned char *binary, size_t size);
static int load_icode(unsigned char *binary, size_t size);
static void copy_thread(struct proc_struct *proc, uintptr_t esp, struct trapframe *tf);
```

**功能说明：**

本模块在 Lab4 线程创建的基础上，把内核启动流程推进到真正的用户程序。`alloc_proc` 初始化新 PCB（包含退出码、等待状态、父子与兄弟指针），`kernel_thread` 和 `copy_thread` 构造内核线程或子进程的独立现场，`init_main` 创建 `user_main` 并等待用户进程退出。`user_main` 从构建阶段嵌入内核的 ELF 中选择对应程序，`kernel_execve`、`do_execve` 和 `load_icode` 共同完成加载与首次返回 U 模式。最后 `do_wait` 与模块四的 `do_exit` 配合回收子进程。`copy_thread` 虽不在指导书八函数清单中，但当前源码将其标为模块二，因此一并适配、核对。

#### 核心实现思路

##### 1. 内核线程和用户进程的现场

Lab4 的 PCB 清零能够覆盖 Lab5 新增的 `exit_code`、`wait_state` 与 `cptr/yptr/optr` 字段，仍保留 `PROC_UNINIT`、PID=-1 和 `boot_pgdir_pa` 初始值。`kernel_thread` 让 s0 保存目标函数、s1 保存参数，epc 指向 `kernel_thread_entry`，设置 SPP=1、SPIE=1、SIE=0；首次返回时仍处于 S 模式。`copy_thread` 将现场复制至子进程独立内核栈，令 a0=0；创建内核线程取 trapframe 地址为恢复 SP，普通 fork 保留传入的用户 SP。PCB 内嵌 context 的 ra/sp 分别定位 forkret 和 Trap frame。

##### 2. ELF、页表和用户地址空间

`load_icode` 解析 ELF64/RISC-V 文件头和程序段，检查长度、偏移、地址溢出、入口权限、可加载段与栈范围冲突。先创建 mm 和独立根页表，保留共享的内核映射；每个 LOAD 段建立 VMA，然后分配实际页并设置用户权限。页面首先清零，再通过物理页的内核直映地址复制当前页与文件内容区间的交集，跨页、未对齐首尾以及 BSS 均按实际字节范围处理。用户栈在 USTACKTOP 下方建映射，底部保留一页保护区，其余页提前分配；当前基础实验尚不依赖按需缺页处理。

当所有资源可用之后才发布新 mm，`mm->pgdir` 是内核虚拟地址，而 `current->pgdir` 必须是物理地址，切换使用 Sv39 satp 和 TLB 刷新。新 Trap frame 的 epc 为 ELF 入口、sp 为 USTACKTOP、SPP/SIE 清零且 SPIE 置位。装载中途失败时，完整回收已分配用户页、独立页表与 mm/VMA，不修改当前现场。

##### 3. exec 与第一次进入用户态

`do_execve` 不创建新 PID，而是替换当前映像。先检查用户指针的范围、VMA 和实际 PTE；若二进制来自旧用户 mm，则在解除旧映射之前将其复制到按精确页数分配的内核暂存空间。进程名截断并补零，符合现有 `set_proc_name` 固定复制长度的调用约定。随后先切换启动页表，再解除旧 mm 引用，计数归零才销毁。旧映像解除以后加载失败时走退出路径，不能回到已销毁的旧程序。

`kernel_execve` 与 `do_execve` 分工不同：前者成功后以当前内核栈顶部的 Trap frame 调用已有 `forkrets`，由 `__trapret`、`RESTORE_ALL` 和 `sret` 真正进入 U 模式；不能只是从普通 C 函数返回。`user_main` 根据 `TEST/TESTSTART/TESTSIZE` 选择测试程序，未定义 TEST 时执行 exit。`init_main` 循环等待并回收所有用户进程及托管的子进程，检查进程关系和内存资源，最终保留 init 并进入内核监控程序。

##### 4. 等待与最终回收

`do_wait` 的 pid=0 表示任意子进程、正值表示指定子进程，负值或不存在匹配对象返回 `-E_BAD_PROC`。当子进程尚未退出，父进程在保护临界区设置 `PROC_SLEEPING/WT_CHILD` 后调度，醒来循环检查并处理 `PF_EXITING`。找到僵尸子进程时，先确认有权回收并验证退出码保存地址，然后写回退出码、解除哈希和父子链登记，最后释放子进程独立内核栈及 PCB。非法地址不破坏子进程状态，避免失败的 wait 导致退出码永久丢失。与通用 VMA 检查相比，额外实际 PTE 检查能够拒绝当前未映射或只读的页面；本次面向基础非 COW 实验，COW 的写入处理由扩展练习接口联调。

#### 规格和提示词的写法

规格按每个函数分别描述 Pre-Condition、Post-Condition、Case 和 Requirements，突出资源归属、ELF 数据边界、页表地址含义、初始特权级、等待与唤醒顺序。`[RELY]` 只引用实际 RV64 数据结构和工程已有接口，`[GUARANTEE]` 列出八个指定函数及源码额外要求的 copy_thread。对 exec 失败、未挂接 mm、重复 wait、错误用户指针、模块三进程树登记等情况明确约束，便于后续验证生成代码。

#### 最终提示词

下方为本模块最终采用的实现与核验要求，与 `prompt.md` 相同。完整小组运行验收仍待整合。

````markdown
[PROMPT]

**任务**：修改 `kern/process/proc.c`，完成 Lab5 模块二：在 Lab4 线程创建基础上，创建第一个用户进程、装载 ELF、构造 U 模式返回现场，并等待、回收退出的子进程。

**操作要求**：必须修改实际文件，只补全模块二负责的函数及其私有辅助函数，保留 Lab4 标记和已有框架；不修改模块一、三、其他成员的 COW 实现、测试代码和评分脚本。与模块四共同约定 mm 的释放和父子关系维护。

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

#### 实现迭代过程

本模块完成首次实现和后续隔离联调两次迭代。

---

##### 第一次迭代

**生成结果：**

完成模块二指定的八个函数和 copy_thread 适配；增加私有 ELF 区间冲突判断、用户缓冲区实际页表检查，并与模块四共同实现完整 mm 销毁和切换辅助函数。

**遇到的问题：**

- 源码核对发现既有 `user_mem_check` 依据 VMA 判断范围，不能独立保证实际页表项存在。用户栈底保护页、旧 mm 指针和部分构建失败必须单独处理。
- 在当前主分支 `d8fbf3e` 的实际 QEMU 启动中，物理内存、页表及 VMA 自检通过，`init_main` 创建 user_main 后触发 `find_proc(pid) == current->cptr` 断言。原因是模块三 do_fork 仍采用 Lab4 的全局链表登记，未建立 Lab5 子进程链。

**问题解决策略：**

- 提示词明确同时检查 VMA/PTE、exec 参数须在旧 mm 释放前暂存、装载失败逆序清理。内核线程与用户态的 Trap frame 分开设置 SPP。
- 保留父子关系检查和模块归属，不在正式工程代写模块三。建立独立本地验证副本，为其临时提供普通 eager fork 与 `set_links` 等缺失依赖，原用户程序和评分测试保持不变。

**最终结果：** 模块对象与完整内核均编译、链接成功；原工程普通启动在模块三的进程树接口处阻塞，不能据此声称已完成整机验收。

---

##### 第二次迭代

**遇到的问题：**

- 隔离副本能运行 hello、yield、testbss、exit、badarg、spin、waitkill，均通过 init 的内存检查；forktree 和 forktest 完成用户程序和子进程回收，但最终 `nr_free_pages` 等值检查失败。
- `testbss` 涉及多张末级页表。既有 `exit_range` 的范围扫描不足以保证整个父级页表为空，因此完整 mm 销毁时应在所有 VMA 叶子映射解除后，再检查和释放完整的用户页表层级。

**问题解决策略：**

- 在验证副本中对 SLOB 物理页取得/释放添加计数，仅用于根因诊断。forktree 空闲页减少 1 页、SLOB 持有增加 1 页；forktest 空闲页减少 2 页、SLOB 持有增加 2 页。框架 `kallocated()` 当前也只是返回 0 的统计占位。这两次差额与分配器保留页一致；在正式代码保留严格检查，并补充前后页数诊断，不改其他成员的分配器或评分判据。
- 增加测试副本中的 ELF 失败回滚检查：第一个合法 LOAD 跨越页表边界并已映射后，第二个 LOAD 令 p_filesz 大于 p_memsz。检查返回 `-E_INVAL_ELF`、未发布新 mm、原 Trap frame 未改变、用户物理页和页表均回收；另检查截断 ELF、非法 exec 地址及空线程入口。

**最终结果：** 隔离副本的 hello 输出 `hello pass.`，官方注入的 Process Create、Syscall、Process Control 三项均通过，额外的 ELF 回滚检查通过。testbss 输出 `testbss may pass.`，故意越界写由隔离副本的用户异常退出逻辑处理。实际主分支仍需模块三与异常、时钟和内存分配器等接口整合后重新运行评分；没有取得真实整机满分，也没有声称所有失败分配路径均已注入测试。

**关键改进点总结（如有）：**

1. 统一 PCB、用户栈、内核栈、context 和 trapframe 的使用约定；避免把装载成功与实际进入 U 模式混淆。
2. 将 ELF 实际长度、跨页复制、BSS 清零、用户权限及失败回滚写入明确规格，并用跨页错误镜像验证。
3. `exec` 在解除旧地址空间之前暂存用户数据；`wait` 验证地址并遵守父子关系、退出码和唤醒约定。
4. 区分正式工程、依赖验证副本以及内存统计诊断的结论，不将隔离测试结果计算为小组正式评分。

---

### 功能模块四：其余系统调用功能

**负责人：** 2414034-丁欣怡

#### 模块功能描述

**需要实现/修改的函数：**

```c
int do_exit(int error_code);
int do_yield(void);
int do_kill(int pid);
```

**功能说明：**

本模块与系统调用入口、调度器和模块二 `do_wait` 协作，完成进程生命周期的结束、让出 CPU 与延迟终止。`do_exit` 负责解除地址空间、标记僵尸、保存退出码并维护进程关系；`do_yield` 设置重新调度请求；`do_kill` 设置目标退出标志，并唤醒处于可中断睡眠状态的目标。

#### 核心实现思路

##### 1. do_exit：两阶段资源回收与孤儿进程托管

退出时先将 current 从旧页表切换到 `boot_pgdir_pa`，解除 mm 引用；只有最后一个引用消失时回收用户页、独立各级页表、VMA 和 mm。共用私有 `destroy_user_mm` 先通过 `unmap_range` 解除所有用户叶子映射，再遍历完整的用户地址范围根表项及每一张独有下级表，确认无有效叶子后释放下级页表，保留从启动页表共享的内核映射。此辅助逻辑同时用于 exec 和加载失败清理，没有更改 `pmm.c` 的函数或模块三的代码。

随后在保存中断状态的临界区设置 `PROC_ZOMBIE`、记录退出码，唤醒处于 `WT_CHILD` 的父进程。对于当前进程的子进程，维护 `cptr/optr/yptr` 链并转交 initproc；如果被托管的已经是僵尸且 init 正等待，应唤醒 init。此时不能关闭当前仍在使用的内核栈和 PCB，也不从全局哈希及链表解除登记，这些资源由父进程 `do_wait` 最终回收。idleproc 和 initproc 不允许变成普通退出进程；执行 schedule 后退出者不应返回。

##### 2. do_yield：主动让出 CPU

将当前进程 `need_resched` 置为真，返回 0。它仅提供重调度请求；现有 `trap` 在用户态返回前调用 `schedule`，据此在合适边界进行切换。

##### 3. do_kill：请求目标进入退出流程

通过 `find_proc` 查找目标，拒绝无效、特殊和已退出 PID；重复请求返回 `-E_KILLED`。合法目标设置 `PF_EXITING`，若其状态为 `PROC_SLEEPING` 且等待可中断，则 `wakeup_proc` 使其重新就绪。退出由目标自身执行：在 Trap 返回检查标志，或者 `do_wait` 被中断后触发 `do_exit(-E_KILLED)`。这避免调用者在目标仍可能运行的情况下直接释放其资源。

#### 规格和提示词的写法

以进程状态机和资源所有权为中心组织规格。`[RELY]` 明确 PCB 状态、退出/等待标记和 mm 引用计数等真实接口；`[GUARANTEE]` 保留三个系统调用内核接口；`[SPECIFICATION]` 说明退出者不能继续执行、父子关系与回收顺序、唤醒条件、错误返回和临界区，与模块二的 do_wait 保持一致。

#### 最终提示词

下方为本模块最终采用的提示词，与 `prompt.md` 相同。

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

#### 实现迭代过程

本模块完成首次实现及隔离联调验证。未虚构额外的代码迭代或测试通过结果。

---

##### 第一次迭代

**生成结果：**

完成 do_exit、do_yield、do_kill，以私有页表切换和完整 mm 销毁辅助函数复用资源清理；完成僵尸态切换、退出码、父进程唤醒、孤儿托管、延迟终止和临界区保护。

**遇到的问题：**

- 基线时钟处理中尚未设置 `need_resched`，因此 spin 忙循环中的用户进程不一定会主动让出 CPU；旧 DEBUG_GRADE 时钟逻辑也存在提前结束测试的风险。部分非法用户访存异常目前仅打印现场。它们属于系统调用/调度/异常整合依赖，不能用 do_kill 直接销毁他人内核栈的方式绕过。
- 进程树登记约定及 SLOB 保留页差额与模块二的联调问题相同。

**问题解决策略：**

- 不修改其他成员文件。在独立测试副本中临时提供 `set_links`、普通 eager fork、定时重调度和用户故障退出，使目标进程能够真正进入退出处理。保留原测试程序与检查规则。将模块四与 do_wait 的双阶段回收和孤儿托管约束明确写入规格。
- 完整 mm 销毁先解除全部用户叶子映射，再扫描整个独立低地址页表层级，避免既有范围回收接口对多 VMA 布局造成提前释放或泄漏。

**最终结果：** 真实工程编译和链接成功。隔离副本中 `yield`、`exit`、`badarg`、`spin` 和 `waitkill` 的用户程序行为及 init 内存检查均通过，`waitkill` 出现 `kill parent ok.` 和 `kill child1 ok.`，能够验证被终止的等待者及其子进程的处理。官方 Process Control 注入测试通过；forktest 的 32 个子进程完成退出和等待，程序输出 `forktest pass.`，但最终严格空闲页检查仍因 SLOB 保留页失败（详见模块二）。完整未修改依赖的真实工程仍待整合，未得出正式评分结果。

**关键改进点总结（如有）：**

1. 先切换页表、解除 mm 引用，再回收资源；绝不释放当前执行栈或仍被共享的 mm。
2. 在临界区维护僵尸态、父子关系、唤醒及退出标志；保持 PID 登记直至 wait 最终回收。
3. kill 表示退出意图，真实资源回收由目标进程自身和父进程分别完成；对重复与特殊 PID 请求明确错误语义。

---

### Challenge 2：用户程序的预先加载

**负责人：** 2412591-贺翰林

#### 问题

说明该用户程序是何时被预先加载到内存中的？与我们常用操作系统的加载有何区别，原因是什么？

#### 回答

##### 1. 在 lab5 中，“预先加载”分为三个层次

以下以默认的 `exit` 用户程序为例；做评分测试时，`user_main` 也可能通过 `TEST` 宏和 `KERNEL_EXECVE2(TEST, TESTSTART, TESTSIZE)` 选择其他用户程序，但加载方式相同。

lab5 的用户程序并不是在运行时从磁盘读取的，而是通过“链接进内核”的方式提供的：

**（1）构建/链接阶段：二进制被嵌入内核镜像**

Makefile 的 kernel 目标在链接内核对象的同时，把 `USER_BINS` 里的用户程序 ELF 以二进制形式链接进 kernel：

```make
$(kernel): $(KOBJS) $(USER_BINS)
	$(LD) $(LDFLAGS) -T tools/kernel.ld -o $@ $(KOBJS) \
	      --format=binary $(USER_BINS) --format=default
```

链接器会为用户二进制生成 `_binary_obj___user_<name>_out_start` 和 `_binary_obj___user_<name>_out_size` 一类的符号，分别表示二进制在 kernel 镜像中的起始地址和长度。`KERNEL_EXECVE(x)` 宏正是通过这些符号取得用户程序的位置和大小。

**（2）内核启动阶段：随内核镜像一起进入物理内存**

QEMU/OpenSBI 把 `bin/ucore.img` 加载到 `0x80200000` 后，内核的代码段、数据段（包括嵌入的用户程序字节）就已经位于物理内存中。此时用户程序还只是“内核镜像里的一段数据”，并没有自己的用户页表、用户栈或 `proc_struct`。

**（3）首次 exec 阶段：从内核内存装入用户地址空间**

`proc_init` 创建 `initproc` 后，`init_main` 创建 `user_main` 内核线程。`user_main` 通过 `KERNEL_EXECVE(exit)`（或测试时的 `KERNEL_EXECVE2(TEST, ...)`）调用 `kernel_execve`：

- `kernel_execve` 调用 `do_execve(name, len, binary, size)`；
- `do_execve` 回收当前进程的旧 `mm`，调用 `load_icode`；
- `load_icode` 解析 ELF 头，创建新的 `mm` 和页表，按 `p_filesz`/`p_memsz` 把代码段、数据段复制到新分配的用户页，清零 BSS，映射用户栈；
- `load_icode` 设置 `trapframe` 的入口地址、用户栈顶 `USTACKTOP` 和 `sstatus`（清除 `SSTATUS_SPP`，使用户态返回）；
- `kernel_execve` 再构造一个位于内核栈顶的 `trapframe`，跳转到 `__trapret`，最终通过 `sret` 进入用户态。

所以更准确地说：**用户程序的二进制在内核构建时就被链接进内核镜像，并在内核启动时随内核进入物理内存；但直到 `user_main` 执行 `kernel_execve` 时，它才被 `load_icode` 展开到当前进程的用户虚拟地址空间，并第一次以用户态指令的形式执行。**

##### 2. 与常用操作系统加载方式的区别

| 维度 | lab5 的 link-in-kernel 方式 | 常用操作系统（如 Linux） |
|---|---|---|
| 程序存放位置 | 编译/链接时嵌入内核镜像，位于内核数据区 | 存放在文件系统（磁盘、镜像、网络文件系统等） |
| 加载时机 | 内核启动时随镜像进入物理内存；首次 `exec` 时复制到用户地址空间 | `execve` 时按路径打开文件，读取 ELF 头和段 |
| 加载方式 | `load_icode` 一次性解析并复制所有段 | 通常结合页缓存、`mmap`、按需分页，缺页时才读入 |
| 可执行程序集合 | 构建时确定，通常只能运行镜像中链接的程序 | 运行时可安装、替换任意可执行文件 |
| 内存占用 | 用户程序字节常驻内核镜像，内核体积变大 | 文件页按需缓存，可回收、可共享 |
| 动态链接/ASLR | 不涉及 | 支持动态链接器、PIE/ASLR 等 |
| 失败路径 | 主要检查 ELF 格式和内存分配 | 还要处理路径查找、权限、文件系统 I/O 等错误 |

常用操作系统的 `execve` 并不要求程序“已经在内存里”：它先根据路径找到文件，读取 ELF 头，建立新的地址空间，把文件页映射为可执行/可写段；真正访问某页时才通过缺页异常从磁盘读入。这样同一份可执行文件可以被多个进程共享，内存不足时还能回收文件页。

lab5 的 `load_icode` 则是“急切装入”：它在 `do_execve` 中直接为每个段分配物理页，并从内核内存中的二进制缓冲区复制数据；没有文件系统、没有页缓存、没有按需分页。之后的 `fork` 也只是复制用户地址空间，而不是复制文件映射。

##### 3. 为什么 lab5 要这样设计

1. **lab5 还没有文件系统**。文件系统是 lab8 的内容；在 lab5 阶段，内核没有磁盘驱动、VFS、SFS，也没有 `open/read` 等文件接口，无法在运行时按路径读取 ELF 文件。把用户程序链接进内核是最小、最确定的方案。
2. **启动流程简单、可复现**。内核镜像本身就是 bootloader 唯一需要加载的对象；用户程序随内核一起进入内存，不需要额外配置磁盘镜像或文件系统，便于实验和自动评分。
3. **把重点放在用户态/内核态切换和进程生命周期**。lab5 的核心是 `ecall`/`sret`、`trapframe`、`fork/exec/exit/wait`，而不是文件系统 I/O。link-in-kernel 让 `user_main` 用符号直接拿到二进制，`kernel_execve` 只需构造上下文并进入 `__trapret`。
4. **后续实验可以自然演进出文件加载**。lab8 引入 SFS 后，`load_icode` 会改为通过 `load_icode_read` 从文件读取 ELF 段，`execve` 才真正接近常用操作系统的“从文件系统加载程序”的模型。lab5 的 link-in-kernel 可以看作这一过程的简化前身。

因此，lab5 的“预先加载”不是常规操作系统意义上的“程序已经在用户内存中”，而是：**构建时链接进内核、启动时随内核驻留物理内存、首次 exec 时才装入用户地址空间**。它与常用操作系统的差异来自 lab5 阶段缺少文件系统，以及实验目标聚焦于用户进程管理和系统调用链路。

---

## 五、测试与验证

### 5.1 测试环境与测试方式

所有测试均在 `/home/oslab/Lab/lab5/code` 下完成，编译命令为：

```bash
make clean
make -j$(nproc)
```

测试分为两部分：

1. **`make qemu`**：启动 ucore，运行默认的 `exit` 用户程序，检查内核初始化、第一个用户进程、`fork/exit/wait` 链路是否正常；
2. **`make grade`**：使用课程提供的 `tools/grade.sh` 自动注入 `tools/test_lab5.c`，在 `/tmp/lab5_grade` 的临时副本中依次运行 13 个用户程序，检查退出状态和串口输出。

`make grade` 会先清理并复制工程，不会修改工作区源码；评分结束后需要重新 `make` 才能继续调试。

### 5.2 `make qemu`：默认 `exit` 用户程序

**执行命令：**

```bash
cd /home/oslab/Lab/lab5/code
make qemu
```

**关键输出：**

```text
memory management: default_pmm_manager
physical memory map (DTB): [0x0000000080000000, 0x0000000088000000)
managed memory: [0x0000000080000000, 0x0000000088000000), npage=0x88000
...
check_alloc_page() succeeded!
check_pgdir() succeeded!
check_boot_pgdir() succeeded!
use SLOB allocator
kmalloc_init() succeeded!
check_vma_struct() succeeded!
check_vmm() succeeded.
++ setup timer interrupts
kernel_execve: pid = 2, name = "exit".
I am the parent. Forking the child...
I am parent, fork a child pid 3
I am the child.
I am the parent, waiting now..
waitpid 3 ok.
exit pass.
all user-mode processes have quit.
init check memory pass.
Welcome to the kernel debug monitor!!
Type 'help' for a list of commands.
K>
```

**结果分析：**

- `check_alloc_page()`、`check_pgdir()`、`check_boot_pgdir()` 通过，说明 lab2 的物理内存管理和页表建立/撤销逻辑在 lab5 中正常工作；
- `check_vma_struct()`、`check_vmm()` 通过，说明 lab3/lab4 迁移后的虚拟内存结构和页表检查正常；
- `kernel_execve: pid = 2, name = "exit".` 说明 `init_main → user_main → KERNEL_EXECVE(exit) → kernel_execve → do_execve → load_icode` 链路成功，第一个用户进程被装入并从用户态开始执行；
- 父进程 fork 出 PID 3 的子进程，子进程输出 `I am the child.` 后退出；父进程 `waitpid 3` 成功并打印 `waitpid 3 ok.`，说明 `fork`、`exit`、`wait` 以及进程树回收链路正常；
- `exit pass.` 是用户程序自身的断言全部通过的标志；
- `all user-mode processes have quit.`、`init check memory pass.` 说明所有用户进程退出后，`initproc` 对空闲页数量和引用计数的检查通过，没有明显的页泄漏或重复释放；
- 最后的 `K>` 是内核 `kmonitor` 的提示符，不是错误；在 QEMU `-nographic` 模式下按 `Ctrl-A` 再按 `x` 退出。

**运行截图：**

![make qemu 运行结果](./images/qemu.png)

### 5.3 `make grade`测试结果

**执行命令：**

```bash
cd /home/oslab/Lab/lab5/code
make grade 2>&1 | tee /tmp/lab5_grade.log
```

构建阶段会出现两条警告：`kern/mm/kmalloc.c` 中 `kva2page` 的 `int-conversion` 警告，以及 `user/testbss.c` 中故意越界写入导致的数组越界警告。前者是基线代码的既有类型问题，后者是 `testbss` 用来测试 BSS 边界和非法写异常的设计；两者都不影响 `make grade` 的判定结果。

**测试结果：**

| 用户程序 | 主要覆盖内容 | 结果 |
|---|---|---|
| `badsegment` | 非法段/异常处理、用户程序加载 | OK |
| `divzero` | 除零异常 | OK |
| `softint` | 软件中断/异常 | OK |
| `faultread` | 用户非法读 | OK |
| `faultreadkernel` | 用户访问内核地址 | OK |
| `hello` | 第一个用户进程、`sys_putc` | OK |
| `testbss` | `load_icode` 的 BSS 清零 | OK |
| `pgdir` | `sys_pgdir` 页表打印 | OK |
| `yield` | `do_yield` 与调度 | OK |
| `badarg` | `user_mem_check` 用户指针检查 | OK |
| `exit` | `fork/exit/wait` 生命周期 | OK |
| `spin` | `kill`、`wait` 与退出 | OK |
| `forktest` | `do_fork`/`copy_mm`/`copy_range` | OK |

最终输出：

```text
badsegment:              (1.0s)
  -check result:                             OK
  -check output:                             OK
...
forktest:                (1.1s)
  -check result:                             OK
  -check output:                             OK
Total Score: 130/130
```

**结果分析：**

- 13 个程序的 `check result` 和 `check output` 全部为 `OK`，`Total Score: 130/130`，说明 lab5 必做功能全部通过；
- 异常类测试（`badsegment`、`divzero`、`softint`、`faultread`、`faultreadkernel`）通过，说明 lab3 的中断/异常处理在用户态场景下仍然正确，且 `exception_handler`/`syscall` 没有破坏原有异常路径；
- `hello`、`testbss` 通过，说明 `do_execve`/`load_icode` 能正确解析 ELF、建立用户页表、复制代码段和数据段、清零 BSS 并进入用户态；
- `pgdir` 通过，说明 `sys_pgdir` 与 `print_pgdir` 的页表遍历可用；
- `yield`、`badarg` 通过，说明 `sys_yield`、`sys_wait` 的参数检查和用户指针检查生效；
- `exit`、`spin`、`forktest` 通过，说明 `do_fork`、`copy_mm`、`copy_range`、`do_exit`、`do_wait`、`do_kill` 的配合正确，进程树、僵尸回收和地址空间复制没有破坏内核状态。

**测试截图：**

![make grade 测试结果](./images/grade.png)

### 5.4 测试结论

- 内核启动、`pmm_init`、`vmm_init` 和 lab2/3/4 迁移代码均正常；
- 第一个用户程序能够被 `load_icode` 正确装入并通过 `sret` 进入用户态；
- 系统调用、`fork`、`exec`、`exit`、`wait`、`yield`、`kill` 组成的用户进程生命周期闭环正常；
- 官方 `make grade` 结果为 **130/130**，没有失败项；
- `make qemu` 默认 `exit` 程序的完整输出也通过了用户程序自身的断言。

---

## 六、实验总结与收获

### 对操作系统的理解

1. 列出你们认为本实验中重要的知识点，以及与对应的 OS 原理中的知识点，并简要说明二者的含义、关系和差异
2. 列出你们认为 OS 原理中很重要、但在本实验中没有对应上的知识点

- **进程映像与虚拟内存：** ELF 程序段描述加载位置、文件数据长度及内存长度，VMA 表示合法的地址区间和访问权限，PTE 负责实际翻译和保护。当前实验提前分配页面，真实系统还可能按需分页、使用动态链接器、从文件系统加载程序。
- **特权级与执行上下文：** 用户进程的首次运行依赖预构造的 Trap frame，由 sret 恢复用户入口、用户 SP 和 SPP/SPIE。正常的 syscall 返回与首次启动复用 Trap 返回机制；context 则描述调度函数调用边界上的较小寄存器集合。
- **生命周期与资源所有权：** exec 不创建新 PID；exit 解除 mm 引用后变为僵尸；wait 才回收 PCB 和内核栈。孤儿进程转交 init，kill 通过退出请求在安全时机结束目标。基础实验依靠单 hart 上关中断和就绪态切换，未实现完整信号、进程组、文件描述符回收或多核同步。
- 本模块未涉及从真实文件系统执行程序、完整用户参数栈与环境变量、复杂 ELF 装载、按需缺页、COW 与 SMP 并发；COW 由扩展练习负责。

### AI 协作开发的经验

- 使用 AI 前先明确真实数据结构、旧 mm 何时释放、VMA 与实际 PTE 的区别、两阶段回收和父子链的接口契约。发现基线接口缺失时仅在独立副本提供验证依赖。对空闲页差额用实际计数追踪而非猜测或删除断言；把失败、修正和已验证的范围记录到报告，避免使用临时验证结果替代正式全组评分。

---
