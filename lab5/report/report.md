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
| 2414034-丁欣怡 | Codex | GPT-6 Astra | |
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

<!-- 根据该实验的具体情况，提供完整的测试运行截图，应包含：
- 编译及运行成功的输出（make qemu），可能有多个
- 测试通过的结果（make grade），只有一个
-->

**测试截图：**

![测试结果截图](./images/test_result.png)

---

## 六、实验总结与收获

### 对操作系统的理解

1. 列出你们认为本实验中重要的知识点，以及与对应的 OS 原理中的知识点，并简要说明二者的含义、关系和差异
2. 列出你们认为 OS 原理中很重要、但在本实验中没有对应上的知识点

### AI 协作开发的经验

[写出你们在与 AI 协作过程中实际收获的经验或者感悟]

---