# Lab6 提示词记录

## 功能模块一：调度器框架准备、代码更新与理解

**负责人：** 2412591-贺翰林

````markdown
[PROMPT]

**任务**：修改 `kern/process/proc.c`、`kern/trap/trap.c` 和 `kern/schedule/sched.c`，完成 ucore lab6 功能模块一的调度器框架准备与更新。具体包括：

1. 在 `alloc_proc()` 中初始化新建进程的调度相关字段，使进程进入调度框架前具有确定的初始状态；
2. 在 `interrupt_handler()` 的 `IRQ_S_TIMER` 分支中，把时钟节拍交给 `sched_class_proc_tick(current)`，而不是由中断处理函数直接设置 `need_resched`；
3. 将 `schedule()` 从 lab5 的 `proc_list` 轮询（FIFO）实现，替换为通过 `sched_class` 调度类完成入队、选择下一进程、出队和切换的统一调度流程。

整体调用链应为：时钟中断或用户态 trap 触发 `need_resched`，随后由 `schedule()` 通过当前调度类选择下一个进程，再由 `proc_run()` 完成上下文切换。本模块负责让这条通用链路真正接通，但不在本模块中实现 RR 或 Stride 的具体调度策略。

**操作要求**：

- 必须在项目内修改真实文件，不能只输出代码片段。
- 只修改上述三个函数的对应位置：`proc.c` 的 `alloc_proc()`、`trap.c` 的 `interrupt_handler()` 的 `IRQ_S_TIMER` 分支、`sched.c` 的 `schedule()`。不重写其他函数。
- 保留 lab2～lab5 已完成的内容：`alloc_proc()` 原有的 `memset()` 和已有字段初始化、`interrupt_handler()` 的其他中断原因分支、时钟事件重设和 `ticks` 计数等，都不能删除或改写。
- 保留 `sched.c` 中已有的 `sched_class_enqueue()`、`sched_class_dequeue()`、`sched_class_pick_next()`、`sched_init()`、`wakeup_proc()`、`sched_class_proc_tick()` 的实现和调用关系；只替换 `schedule()` 中 lab5 的 FIFO 遍历逻辑。
- 不实现 RR/Stride 调度类，不修改 `default_sched.c`、`default_sched_stride.c`、`sched.h`、`proc.h`、`Makefile`、`tools/` 下的评分或测试代码，也不修改用户程序。
- 如果当前工作区尚未合入其他成员实现的 RR/Stride 调度类，整机链接阶段出现 `default_sched_class`、`stride_sched_class` 等未定义引用属于预期现象；不要为消除链接错误而添加空实现、伪调度类或测试桩。
- 不修改评分脚本和测试代码，不新增测试用例、日志、报告或其他与本题无关的文件，不新增进程控制块字段，不引入新的全局状态。
- 本提示词只完成基础模块一，不实现 Challenge 1/2 的算法、任务登记、计时统计或实验用例基础设施；这些内容由后续独立提示词处理。
- 保留文件中的其他注释和调试输出风格。相关 lab6 标记需要保留 `lab6` 关键字，并按提交要求把 `YOUR CODE` 替换为学号 `2412591`；如果实际标记文字与下列描述略有差异，以当前文件中的实际标记为准。
- 使用工程现有接口和代码风格，不改变公开函数签名，不引入未给出的宏、结构体或函数。
- 完成修改后，用简短文字说明：时钟中断如何进入调度类、`need_resched` 在何处被设置和消费、`schedule()` 中的入队和出队顺序，以及 `idleproc` 的兜底方式，供后续报告中的框架理解部分使用。

**输出要求**：直接进行文件操作，使用下面 `[RELY]`、`[GUARANTEE]`、`[SPECIFICATION]` 中的真实接口和规格完成实现。代码应保持最小修改，逻辑清晰，避免重复逻辑和不必要的辅助函数。

[RELY]

// 启动与调度调用链（当前工程已有）

`kern/init/init.c` 的启动顺序为：

```c
vmm_init();
sched_init();
proc_init();
clock_init();
intr_enable();
cpu_idle();
```

- `sched_init()` 在进程表初始化之前完成调度类绑定和运行队列初始化。
- `sched.c` 中当前已经有以下框架辅助函数，`schedule()` 应复用它们：
  - `sched_class_enqueue(proc)`：`proc == idleproc` 时不入队；否则调用当前调度类的 `enqueue(rq, proc)`。
  - `sched_class_dequeue(proc)`：调用当前调度类的 `dequeue(rq, proc)`。
  - `sched_class_pick_next()`：调用当前调度类的 `pick_next(rq)`，返回一个可运行进程或 `NULL`；**不会自动把返回的进程从运行队列中移除**。
  - `sched_class_proc_tick(proc)`：`proc != idleproc` 时调用当前调度类的 `proc_tick(rq, proc)`；否则设置 `proc->need_resched = 1`。
- `wakeup_proc()` 已经接入调度类：当进程从非 `PROC_RUNNABLE` 变为 `PROC_RUNNABLE` 且 `proc != current` 时会调用 `sched_class_enqueue(proc)`。
- 用户态 trap 返回路径中，`trap()` 会在 `!in_kernel` 且 `current->need_resched` 为真时调用 `schedule()`。
- `cpu_idle()` 在 `current->need_resched` 为真时调用 `schedule()`。
- `do_yield()` 只设置 `current->need_resched = 1`，不在 `do_yield()` 内直接切换。
- 时钟中断路径为：`interrupt_handler()` 的 `IRQ_S_TIMER` 分支 → `clock_set_next_event()` → `ticks++` → 调用当前调度类的节拍处理接口。

// 数据结构

```c
struct sched_class
{
    const char *name;
    void (*init)(struct run_queue *rq);
    void (*enqueue)(struct run_queue *rq, struct proc_struct *proc);
    void (*dequeue)(struct run_queue *rq, struct proc_struct *proc);
    struct proc_struct *(*pick_next)(struct run_queue *rq);
    void (*proc_tick)(struct run_queue *rq, struct proc_struct *proc);
};

struct run_queue
{
    list_entry_t run_list;
    unsigned int proc_num;
    int max_time_slice;
    skew_heap_entry_t *lab6_run_pool;
};

enum proc_state
{
    PROC_UNINIT = 0,
    PROC_SLEEPING,
    PROC_RUNNABLE,
    PROC_ZOMBIE,
};

struct proc_struct
{
    enum proc_state state;
    int pid;
    int runs;
    uintptr_t kstack;
    volatile bool need_resched;
    // ... 其他进程管理字段 ...
    struct run_queue *rq;               // 运行队列指针
    list_entry_t run_link;              // 运行队列链表节点
    int time_slice;                     // 剩余时间片
    skew_heap_entry_t lab6_run_pool;    // Stride 斜堆节点
    uint32_t lab6_stride;               // Stride 值
    uint32_t lab6_priority;             // 优先级（数值越大优先级越高）
};

extern struct proc_struct *idleproc, *initproc, *current;
```

`proc.h` 和 `sched.h` 已经包含上述字段、结构体和函数声明，不需要在本模块中新增或删改字段。

// 当前需要修改的三处代码

`kern/process/proc.c` 的 `alloc_proc()` 当前只完成 lab4/lab5 的基础初始化：

```c
static struct proc_struct *
alloc_proc(void)
{
    struct proc_struct *proc = kmalloc(sizeof(struct proc_struct));
    if (proc != NULL) {
        memset(proc, 0, sizeof(*proc));
        proc->state = PROC_UNINIT;
        proc->pid = -1;
        proc->pgdir = boot_pgdir_pa;
        list_init(&proc->list_link);
        list_init(&proc->hash_link);
    }
    return proc;
}
```

`kern/trap/trap.c` 的 `interrupt_handler()` 中 `IRQ_S_TIMER` 分支当前为：

```c
case IRQ_S_TIMER:
    clock_set_next_event();
    ticks++;
    if (current != NULL) current->need_resched = 1;
    if (ticks % TICK_NUM == 0) {
        print_ticks();
    }
    break;
```

`kern/schedule/sched.c` 中的 `schedule()` 当前仍是 lab5 的 FIFO 实现：以 `current` 为起点遍历 `proc_list`，查找下一个 `PROC_RUNNABLE` 进程，找不到就使用 `idleproc`，最后增加 `runs` 并在进程不同时调用 `proc_run()`。这个实现绕开了调度框架，需要整体替换。

// 可用接口与全局对象

```c
void proc_run(struct proc_struct *proc);              // 切换 current 并完成上下文切换
void schedule(void);                                  // 调度入口
void sched_init(void);
void wakeup_proc(struct proc_struct *proc);
void sched_class_proc_tick(struct proc_struct *proc);

void *kmalloc(size_t n);
void *memset(void *s, char c, size_t n);
void list_init(list_entry_t *list);
void skew_heap_init(skew_heap_entry_t *a);            // 将 left/right/parent 置 NULL
void clock_set_next_event(void);

// sync.h 中提供的中断保存/恢复宏，参数 intr_flag 为 bool 局部变量：
// local_intr_save(intr_flag);
// local_intr_restore(intr_flag);
```

- 全局变量 `ticks` 表示内核时钟计数，`TICK_NUM` 为 100。
- `print_ticks()` 用于每 `TICK_NUM` 个 tick 打印统计信息；保留原有调用行为。
- `idleproc` 是空闲线程，不参与普通就绪队列；`sched_class_enqueue()` 已经对 `idleproc` 做了保护。
- 当前调度类由 `sched_init()` 绑定；模板当前使用 `default_sched_class`（RR 类）。切换到 `stride_sched_class` 以及编译期调度类选择属于后续公共接口工作，本模块不修改 `sched_init()` 的类选择。

[GUARANTEE]

必须修改或保留的接口：

```c
static struct proc_struct *alloc_proc(void);   // 更新调度字段初始化
void interrupt_handler(struct trapframe *tf); // 更新 IRQ_S_TIMER 分支
void schedule(void);                          // 改为基于 sched_class 框架的实现
```

说明：

- `alloc_proc()` 保持 `static` 和原签名；不得改成其他返回值类型。
- `interrupt_handler()` 和 `schedule()` 保持外部链接和原签名。
- `sched_class_enqueue()`、`sched_class_dequeue()`、`sched_class_pick_next()`、`sched_class_proc_tick()`、`sched_init()`、`wakeup_proc()` 不是本模块的修改对象，不要删除、重命名或改写它们的既有语义。
- 不需要新增公开接口；如果确实需要内部辅助函数，必须使用 `static`，且不得改变调度类的现有接口。
- `sched.c` 中 `schedule()` 的框架化实现应直接使用现有的 `sched_class_enqueue()`、`sched_class_dequeue()`、`sched_class_pick_next()`，不要直接访问 `proc_list` 来寻找下一进程。

[SPECIFICATION]

## 1. alloc_proc

**Pre-Condition**：

- 内核物理内存管理与 `kmalloc()` 可用。
- 调用者准备创建新的进程控制块；`struct proc_struct` 的调度相关字段已经存在于 `proc.h` 中。
- 本函数只负责分配并初始化 PCB，不得使进程进入任何运行队列。

**Post-Condition**：

- 分配失败时返回 `NULL`，不修改任何全局进程链表、哈希表或运行队列。
- 分配成功时，除保留原有 lab2～lab5 的字段初始化外，以下调度字段必须具有确定初值：
  - `proc->rq = NULL`；
  - `proc->run_link` 通过 `list_init()` 初始化为空链表节点；
  - `proc->time_slice = 0`；
  - `proc->lab6_run_pool` 通过 `skew_heap_init()` 初始化为空斜堆节点（`left`、`right`、`parent` 均为 `NULL`）；
  - `proc->lab6_stride = 0`；
  - `proc->lab6_priority = 1`，为尚未通过 `lab6_set_priority()` 显式设置优先级的进程提供正的默认权重；`lab6_set_priority()` 仍会把传入的 0 归一化为 1。后续 Stride 调度在计算步长时仍应处理零优先级、避免除零（具体策略由 Stride 调度类负责）。
- 返回的 PCB 尚未被加入任何运行队列，`proc_num`、`current` 和进程关系链等全局状态不因本函数而改变。

**Case 1**：`kmalloc()` 返回 `NULL` 时，直接返回 `NULL`，不得调用 `schedule()`、`wakeup_proc()` 或其他可能访问未初始化 PCB 的函数。

**Case 2**：`kmalloc()` 成功时，保留原有 `memset()`、`state`、`pid`、`pgdir`、`list_link`、`hash_link` 等初始化，再补充上述调度字段的显式初始化。

**Requirements**：

- 不得删除或覆盖 lab2～lab5 已有的字段初始化。
- 不得提前把新进程加入运行队列，也不得初始化 `proc->rq` 为非空值。
- 链表节点和斜堆节点必须全部有确定内容，不能依赖未初始化内存。
- 本模块不改变 `lab6_set_priority()` 的既有行为；`time_slice` 的实际赋值由具体调度类的 `enqueue()` 处理。

## 2. interrupt_handler

**Pre-Condition**：

- `tf` 指向当前中断对应的有效 Trap frame。
- `cause` 已被去除最高中断标志位；当 `cause == IRQ_S_TIMER` 时进入时钟中断处理。
- 时钟中断可能发生在进程调度框架初始化之前或之后，因此 `current` 可能为 `NULL`。
- 当前 `interrupt_handler()` 的其他中断原因分支和异常处理逻辑已经由 lab3/lab5 实现。

**Post-Condition**：

- 对 `IRQ_S_TIMER`：
  - 调用 `clock_set_next_event()`，保证下一次时钟中断仍会到来；
  - 递增 `ticks`；
  - 当 `current != NULL` 时，调用一次 `sched_class_proc_tick(current)`，把节拍交给当前调度类；
  - 保留 `ticks % TICK_NUM == 0` 时调用 `print_ticks()` 的统计行为；
  - 不再在 `interrupt_handler()` 中直接把 `current->need_resched` 置为 1，除非是通过 `sched_class_proc_tick()` 的通用逻辑间接完成。
- 其他中断原因分支和未知中断的打印、诊断行为保持不变。

**Case 1**：`current == NULL`（调度器尚未拥有当前进程）时，仍然完成时钟事件重设、`ticks` 递增和周期打印，但跳过 `sched_class_proc_tick()`，不得解引用空指针。

**Case 2**：`current == idleproc` 时，仍然调用 `sched_class_proc_tick(current)`；该函数内部已经处理空闲进程，将其 `need_resched` 置为 1，不要在 `trap.c` 中另外写一套空闲进程判断。

**Case 3**：`current` 是普通可运行进程时，`sched_class_proc_tick()` 会调用当前调度类的 `proc_tick()`；时钟中断函数本身不实现 RR 或 Stride 的时间片策略，也不直接调用 `schedule()`。

**Case 4**：其他 `cause` 的处理逻辑与既有代码一致，不修改其输出和状态变化。

**Requirements**：

- 不能在中断处理函数中直接调用 `schedule()`、`proc_run()` 或具体调度类的私有函数。
- 不能删除 `clock_set_next_event()` 或 `ticks++`，也不能改变时钟事件的重新武装时机。
- 不能把 `IRQ_S_TIMER` 分支写成只适用于某一种调度算法的逻辑；必须通过 `sched_class_proc_tick()` 这一通用接口交接。
- 保持 `ticks` 的类型和原有增减方式，不引入额外的统计字段。

## 3. schedule

**Pre-Condition**：

- `current` 有效，`sched_init()` 已经完成，因此 `sched_class` 与 `rq` 已经初始化。
- 调用 `schedule()` 时进程可能处于 `PROC_RUNNABLE` 或 `PROC_SLEEPING` 等状态；`current->need_resched` 可能为真，也可能为假。
- 调用者对中断状态没有额外约束，本函数内部需要关闭中断并在返回前恢复。

**Post-Condition**：

- 函数开始时清除 `current->need_resched`，使本次调度请求被消费。
- 若调用前的当前进程状态为 `PROC_RUNNABLE`，则调用 `sched_class_enqueue(current)` 将它交还给调度类；空闲进程由该辅助函数自动忽略，不能被普通地加入运行队列。
- 通过 `sched_class_pick_next()` 选出下一个可运行进程 `next`：
  - `next != NULL` 时，通过 `sched_class_dequeue(next)` 将其从运行队列中移除；
  - `next == NULL` 时，使用 `idleproc` 作为兜底，且不得对 `idleproc` 调用 `sched_class_dequeue()`。
- 选中或兜底的进程 `next` 的 `runs` 计数递增一次。
- 若 `next != current`，调用 `proc_run(next)` 完成实际的进程切换；若 `next == current`，不调用 `proc_run()`，当前进程继续执行。
- 函数返回前恢复调用前的中断状态。如果发生了上下文切换，恢复动作在当前进程下次被调度回来时继续完成，原有调用语义保持不变。

**Case 1**：当前进程状态为 `PROC_RUNNABLE`，且运行队列中还有更早入队的进程。先将当前进程加入队列尾部（由当前调度类决定具体队列位置），再从调度类选择下一个进程并出队，随后切换到它。

**Case 2**：当前进程是运行队列中唯一的可运行进程。先将它入队，`sched_class_pick_next()` 会再次选中它，`sched_class_dequeue()` 将它取出，`next == current`，最终不需要 `proc_run()`，只是消费了一次调度请求。

**Case 3**：当前进程状态不是 `PROC_RUNNABLE`（例如已经进入 `PROC_SLEEPING`），不把它加入运行队列；从现有就绪队列中选取下一个进程。若没有其他可运行进程，则切换到 `idleproc`。

**Case 4**：当前进程为 `idleproc`，且没有其他可运行进程。`sched_class_enqueue()` 不会把 `idleproc` 放入普通队列；`sched_class_pick_next()` 返回 `NULL`，最终仍然选择 `idleproc`，因为 `next == current` 不触发 `proc_run()`。

**Case 5**：`sched_class_pick_next()` 返回非空进程后，必须在 `pick_next()` 之后、`proc_run()` 之前调用 `sched_class_dequeue(next)`，保证被选中的进程不再留在就绪队列中；不能重复入队或遗漏出队。

**Requirements**：

- 必须使用 `local_intr_save()`/`local_intr_restore()` 保护调度临界区，避免入队、选进程和切换之间被时钟中断破坏队列状态。
- 必须使用现有的调度类辅助函数，不能重新遍历 `proc_list`，不能实现 lab5 的 FIFO 查找逻辑，也不能直接操作具体调度类的 `rq->lab6_run_pool` 或 `rq->run_list`。
- 不能在 `schedule()` 中设置 `time_slice`、`lab6_stride` 或优先级；这些属于具体调度类的 `enqueue()` 和 `pick_next()`。
- 不能在入队前修改当前进程的 `state`，不能用 `wakeup_proc()` 代替正常的就绪入队；`wakeup_proc()` 只负责把等待进程唤醒并加入队列。
- `idleproc` 只能作为无就绪进程时的兜底，不能成为普通运行队列元素；不要对 `idleproc` 调用 `sched_class_dequeue()`。
- 保持 `schedule()` 的函数签名和外部链接不变，不新增递归调用。

## 4. 验证与说明

- 修改完成后，至少确认 `kern/process/proc.c`、`kern/trap/trap.c`、`kern/schedule/sched.c` 能够通过编译检查；如果整机链接仅因其他成员尚未提供 `default_sched_class`/`stride_sched_class` 而失败，应如实说明，不要添加空实现、伪调度类或测试桩来绕过。
- 在成员二完成 RR、成员三完成 Stride，并完成后续的 `sched_init()` 调度类切换后，通过集成测试确认：
  - `make grade` 中 `[Test RR Scheduler] PASS` 和 `[Test Stride Scheduler] PASS`；
  - `priority` 程序的输出能反映时间片轮转/优先级调度行为；
  - `yield` 等用户程序能够触发调度并正常切换。
- 检查工作区变更范围，确认只修改了实现模块一所需的代码，未新增无关文件或修改评分脚本。
- 实现完成后，针对代码回答以下调度链路的说明，供报告中的“调度器框架函数分析”和流程图使用：
  1. 时钟中断如何从 `interrupt_handler()` 进入 `sched_class_proc_tick()`；
  2. 某个调度类的 `proc_tick()` 在什么情况下设置 `need_resched`；
  3. `need_resched` 在 `trap()` 返回用户态前、`cpu_idle()` 或其他调度点如何被消费；
  4. `schedule()` 中当前进程何时入队、下一进程何时出队、何时回退到 `idleproc`；
  5. `proc_run()` 和 `switch_to()` 如何完成实际的上下文切换。
````
