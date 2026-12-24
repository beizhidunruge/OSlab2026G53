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

---

## 功能模块二：Round Robin 调度算法

**负责人：** 2414034-丁欣怡

`````markdown
[PROMPT]

**任务**：在 ucore Lab 6 中实现单核时间片轮转调度器。就绪进程按入队顺序获得 CPU。进程用完时间片后，若仍可运行，由调度框架将它放回队尾。

**操作要求**：先核对 sched_class 的回调签名、schedule 的调用顺序和评分程序的初始化方式。仅在 default_sched.c 的 lab6 function2 标记处补全实现，将 YOUR CODE 替换为 2414034。保留头文件、通用调度流程、默认策略选择和评分程序。五个回调均为 static，使用指定成员初始化唯一的全局调度类。

**输出要求**：直接修改源文件，说明每个回调改变了哪些字段。分别报告编译、RR 单项、QEMU 轮转和完整评分结果。若某项依赖尚未合入，记录阻塞位置和已完成的测试范围。

[RELY]

```c
#define MAX_TIME_SLICE 5
extern struct proc_struct *idleproc;
extern struct sched_class default_sched_class;
```

- run_queue 的 run_list 是双向循环链表哨兵，proc_num 只统计已入队进程，max_time_slice 为本队列的时间片上限。
- 进程使用 run_link 加入就绪队列。list_link 属于全局进程表，不能用于 RR 入队。未入队进程满足 rq == NULL 且 run_link 自环。
- 可使用 list_init、list_empty、list_next、list_add_before、list_del_init、le2proc 和 assert。调用者负责临界区保护、判断进程状态及实际上下文切换。
- schedule 依次执行当前进程回队、pick_next、dequeue。时钟中断通过 proc_tick 通知策略，返回用户态前由框架检查 need_resched。

[GUARANTEE]

```c
static void RR_init(struct run_queue *rq);
static void RR_enqueue(struct run_queue *rq, struct proc_struct *proc);
static void RR_dequeue(struct run_queue *rq, struct proc_struct *proc);
static struct proc_struct *RR_pick_next(struct run_queue *rq);
static void RR_proc_tick(struct run_queue *rq, struct proc_struct *proc);
struct sched_class default_sched_class;
```

[SPECIFICATION]

### 1. 初始化与队列不变量

RR_init 建立空哨兵并清零 proc_num。保留调用者给出的正上限，若上限非正则使用 MAX_TIME_SLICE。评分器传入全零队列时也必须得到有效上限。

每次入队或出队完成后，proc_num 等于从哨兵可达的进程节点数。已入队进程的 rq 指向该队列，出队进程的 rq 为空且节点自环。所有队列操作均为 O(1)，不遍历全局进程表。

### 2. 五个回调的行为

- RR_enqueue 遇到 idleproc 直接返回。先断言所属队列为空且节点未挂链，再用 list_add_before 将节点插到哨兵之前，设置 rq 并将计数加一。只有 time_slice <= 0 或 time_slice > max_time_slice 才补满时间片。
- RR_pick_next 遇到空队列返回 NULL。否则取哨兵的后继，用 le2proc 和 run_link 得到 PCB。连续调用两次应返回同一候选，队列和时间片保持不变。
- RR_dequeue 在修改链表前检查所属队列、节点状态和非零计数。用 list_del_init 摘链，清空 rq，计数减一，保留时间片余量。
- RR_proc_tick 对正余量减一，耗尽时置 need_resched。余量为零时不得继续递减，余量仍为正时不得清除已有调度请求。回调内不得入队或直接调用 schedule。
- 将 RR_init 和以上四个回调绑定到 default_sched_class，名称严格为 "RR_scheduler"。

### 3. 验收用例

| 初始条件与操作 | 可观察结果 |
| --- | --- |
| 初始化全零队列，再调用 pick_next | 上限为 5，计数为 0，返回 NULL |
| 按 A、B、C 入队，连续查看两次，再摘出 A | 两次均选 A，摘出后队首为 B，计数为 2 |
| A 剩余 2 tick 时阻塞，唤醒后重新入队 | 顺序为 B、C、A，A 仍剩 2 tick |
| A 余量为 1，连续调用两次 proc_tick | 两次结束时余量均为 0，need_resched 已置位 |
| 重复入队同一节点 | 在修改链表之前触发断言，单独验证此负例 |

在独立测试配置下分别使用 1、5、10 tick，固定三个同优先级进程的工作量。记录前六次调入的时刻、PID 和子任务之间的直接切换次数。恢复默认配置后复跑 make grade。
`````

## 功能模块三：Stride Scheduling 调度算法

**负责人：** 2412604-刘泽民

`````markdown
[PROMPT]

**任务**：完成 ucore 的 Stride Scheduling 调度算法模块，使其接入统一调度框架并替换缺省调度算法。具体涉及两个文件：

1. 修改 `kern/schedule/default_sched_stride.c`，在标有 `//lab6 function3 YOUR CODE` 的位置实现基于优先队列（斜堆）的 Stride 调度模块，并定义调度类 `stride_sched_class`，向通用调度框架提供运行队列初始化、可运行进程入队与出队、选择下一进程以及时钟节拍处理五项操作。
2. 修改 `kern/schedule/sched.c` 中的 `sched_init()` 函数，将当前调度类从 `&default_sched_class` 切换为 `&stride_sched_class`。

**操作要求**：你必须在项目中修改实际文件，而不是仅展示代码。保留两个文件中的现有代码，特别是保留 `kern/schedule/default_sched_stride.c` 原有的 `#include` 语句和 `//lab6 function3 YOUR CODE` 注释标记并在其下方补全完整实现；对 `kern/schedule/sched.c` 仅修改 `sched_init()` 中绑定 `sched_class` 的一行，不要修改 `sched.c` 的其他函数或项目中其他文件。

**输出要求**：直接进行文件操作，严格依据下面 `[RELY]`、`[GUARANTEE]`、`[SPECIFICATION]` 中提供的信息并以工程真实代码为准，不要引入无关功能。

[RELY]
// 宏定义（kern/schedule/sched.h、kern/process/proc.h、libs/defs.h）
#define MAX_TIME_SLICE 5
#define NULL ((void *)0)
#define le2proc(le, member) \
    to_struct((le), struct proc_struct, member)

// 调度类与运行队列结构（kern/schedule/sched.h、kern/schedule/default_sched.h）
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
    // Stride 调度算法中的优先队列头元素指针，队列为空时指向 NULL
    skew_heap_entry_t *lab6_run_pool;
};

extern struct sched_class stride_sched_class;

// 进程控制块中与调度相关的字段（kern/process/proc.h）
struct proc_struct
{
    // ...
    volatile bool need_resched;      // 重新调度标记
    struct run_queue *rq;            // 所属运行队列指针
    list_entry_t run_link;           // 运行队列链表节点
    int time_slice;                  // 剩余时间片
    skew_heap_entry_t lab6_run_pool; // 该进程在优先队列中对应的斜堆节点
    uint32_t lab6_stride;            // 该进程当前的 stride 值（无符号 32 位整数）
    uint32_t lab6_priority;          // 该进程的优先级（数值越大获得 CPU 时间越多）
};

// 优先队列（斜堆）接口（libs/skew_heap.h）
typedef struct skew_heap_entry skew_heap_entry_t;
typedef int (*compare_f)(void *a, void *b);

static inline void skew_heap_init(skew_heap_entry_t *a);
static inline skew_heap_entry_t *skew_heap_insert(
    skew_heap_entry_t *a, skew_heap_entry_t *b, compare_f comp);
static inline skew_heap_entry_t *skew_heap_remove(
    skew_heap_entry_t *a, skew_heap_entry_t *b, compare_f comp);
// 关键语义：libs/skew_heap.h 的 skew_heap_merge 内部严格使用 `comp(a, b) == -1`
// 来判定节点 a 排在节点 b 之前（而非 `< 0`）。

// 其他可用接口（libs/list.h、kern/debug/assert.h、libs/defs.h）
static inline void list_init(list_entry_t *elm);
#define assert(x) ...
typedef int int32_t;
typedef unsigned int uint32_t;

[GUARANTEE]
在 `kern/schedule/default_sched_stride.c` 中必须实现的主要接口：

```c
static int proc_stride_comp_f(void *a, void *b);
static void stride_init(struct run_queue *rq);
static void stride_enqueue(struct run_queue *rq, struct proc_struct *proc);
static void stride_dequeue(struct run_queue *rq, struct proc_struct *proc);
static struct proc_struct *stride_pick_next(struct run_queue *rq);
static void stride_proc_tick(struct run_queue *rq, struct proc_struct *proc);

struct sched_class stride_sched_class;
```

在 `kern/schedule/sched.c` 中必须完成的修改：

- `sched_init()`：将 `sched_class` 指向 `&stride_sched_class`。

你可以根据需要在 `kern/schedule/default_sched_stride.c` 中添加：

- 内部使用的宏定义（如 `BIG_STRIDE`）
- 辅助函数（必须设为 `static`）
- 模块内部的静态变量

[SPECIFICATION]

## 全局常数 BIG_STRIDE 约束

**Requirements**:

- 在 `kern/schedule/default_sched_stride.c` 中定义大常数 `BIG_STRIDE` 用于计算进程步长 `pass = BIG_STRIDE / lab6_priority`。
- 由于 `lab6_stride` 为无符号 32 位整数，且任意时刻运行队列中最大与最小 stride 之差满足 `STRIDE_MAX - STRIDE_MIN <= PASS_MAX <= BIG_STRIDE`，为保证二者差值转换为带符号 32 位整数（`int32_t`）后符号与理论大小关系一致，`BIG_STRIDE` 取值不得超过 32 位有符号整数最大值 `0x7FFFFFFF`；应定义为 `0x7FFFFFFF` 以兼顾溢出比较正确性与整数除法精度。

## proc_stride_comp_f

**Pre-Condition**:

- `a` 与 `b` 均为有效的指向 `struct proc_struct` 内部 `lab6_run_pool` 成员的指针。
- 任意两个参与比较的进程满足其理论 stride 之差不超过 `BIG_STRIDE`。

**Post-Condition**:

- 不修改任何进程或运行队列状态；通过 `le2proc` 取得 `a`、`b` 对应的进程控制块，在正确处理无符号 32 位整数溢出的前提下比较二者的 `lab6_stride`，返回严格属于 `{-1, 0, 1}` 的比较结果。

  **Case 1**:

  - 将两个进程的 `lab6_stride` 之差以带符号 32 位整数（`int32_t`）解释后大于 `0` 时，表示 `a` 对应进程的理论 stride 大于 `b` 对应进程，函数必须返回 `1`。

  **Case 2**:

  - 差值等于 `0` 时，表示两个进程的 stride 相等，函数必须返回 `0`。

  **Case 3**:

  - 差值小于 `0` 时，表示 `a` 对应进程的理论 stride 小于 `b` 对应进程，函数必须严格返回 `-1`。

**Requirements**:

- 严禁直接返回差值本身，必须严格规范化为 `1`、`0`、`-1`，以满足 `skew_heap_merge` 中 `comp(a, b) == -1` 的比较约定。

## stride_init

**Pre-Condition**:

- `rq` 为非空运行队列指针，其 `max_time_slice` 已由调度框架配置。

**Post-Condition**:

- 运行队列被初始化为空状态：`rq->run_list` 完成链表初始化，`rq->lab6_run_pool` 置为 `NULL`，`rq->proc_num` 置为 `0`。

## stride_enqueue

**Pre-Condition**:

- `rq` 与 `proc` 均非空，且 `proc` 当前不在该运行队列的斜堆中。

**Post-Condition**:

- `proc->lab6_run_pool` 按 `proc_stride_comp_f` 顺序插入到以 `rq->lab6_run_pool` 为头元素的斜堆中，且 `rq->lab6_run_pool` 更新为插入后的新堆头。

- `proc->rq` 指向 `rq`，`rq->proc_num` 增加 `1`，`lab6_run_pool`、`rq` 与 `proc_num` 状态保持一致。

- `proc->time_slice` 按运行队列的 `rq->max_time_slice` 完成调整（剩余时间片无效或超过上限时重置为 `rq->max_time_slice`，否则保持原值）。

  **Case 1**:

  - 当 `proc->time_slice <= 0` 或 `proc->time_slice > rq->max_time_slice` 时，将 `proc->time_slice` 重置为 `rq->max_time_slice`。

  **Case 2**:

  - 当 `0 < proc->time_slice <= rq->max_time_slice` 时，保留 `proc->time_slice` 原值不变。

**Requirements**:

- 不得重置或修改 `proc->lab6_stride`，必须保留进程已累积的 stride 值（新建进程的初始 stride 已由进程初始化阶段设置）。
- 采用斜堆组织运行队列时，不得对 `proc->run_link` 执行链表操作或 `list_empty` 断言。

## stride_dequeue

**Pre-Condition**:

- `rq` 与 `proc` 均非空，`proc` 属于当前运行队列（`proc->rq == rq`）且 `rq->proc_num > 0`。

**Post-Condition**:

- 通过断言校验 `proc->rq == rq` 与 `rq->proc_num > 0`。
- 将 `proc->lab6_run_pool` 从以 `rq->lab6_run_pool` 为头元素的斜堆中移除，并更新 `rq->lab6_run_pool` 为移除后的新堆头（若队列变为为空，则 `rq->lab6_run_pool` 为 `NULL`）。
- `rq->proc_num` 减少 `1`，`proc->rq` 置为 `NULL`，确保队列状态同步。

**Requirements**:

- 不得对 `proc->run_link` 执行链表删除或链表断言。

## stride_pick_next

**Pre-Condition**:

- `rq` 为非空运行队列指针。

**Post-Condition**:

- 优先队列非空时返回当前 `lab6_stride` 最小的可运行进程，并按该进程优先级累加其 `lab6_stride`；优先队列为空时返回 `NULL`。

  **Case 1**:

  - 当运行队列为空（`rq->lab6_run_pool == NULL`）时，不做任何状态修改，直接返回 `NULL`。

  **Case 2**:

  - 当运行队列非空且选中的优先队列头元素对应进程 `p` 的 `p->lab6_priority == 0` 时，为避免除以零错误，步长 `pass` 取 `BIG_STRIDE`，令 `p->lab6_stride += BIG_STRIDE`，然后返回 `p`。

  **Case 3**:

  - 当运行队列非空且选中进程 `p` 的 `p->lab6_priority > 0` 时，计算步长 `pass = BIG_STRIDE / p->lab6_priority`，令 `p->lab6_stride += pass`，然后返回 `p`。

**Requirements**:

- `stride_pick_next` 仅负责选择下一进程并更新其 `lab6_stride`，不得将该进程从 `rq->lab6_run_pool` 中移除，也不得修改 `rq->proc_num`（出队操作由通用调度框架 `schedule()` 统一调用 `dequeue` 完成）。

## stride_proc_tick

**Pre-Condition**:

- `rq` 与 `proc` 均非空，`proc` 为当前正在运行的进程，每次时钟中断通过调度框架触发本接口。

**Post-Condition**:

- 正确消耗当前进程的剩余时间片，并在时间片耗尽时设置重新调度标记。

  **Case 1**:

  - 当 `proc->time_slice > 0` 时，将 `proc->time_slice` 减 `1`；若递减后 `proc->time_slice == 0`，则将 `proc->need_resched` 置为 `1`；若递减后仍大于 `0`，则保持 `proc->need_resched` 原状不变。

  **Case 2**:

  - 当进入时 `proc->time_slice <= 0`（已耗尽或无效）时，直接将 `proc->need_resched` 置为 `1`。

**Requirements**:

- 正在运行的进程已被通用调度框架从运行队列出队，因此本函数不得修改运行队列，也不得对 `proc->rq` 做断言检查。

## stride_sched_class

**Pre-Condition**:

- 上述六个静态函数已在 `kern/schedule/default_sched_stride.c` 中定义完成。

**Post-Condition**:

- 定义全局结构体变量 `struct sched_class stride_sched_class`（非 `static`，与 `default_sched.h` 的 `extern` 声明匹配），将调度类名称设为 `"stride_scheduler"`，并将 `init`、`enqueue`、`dequeue`、`pick_next`、`proc_tick` 五个函数指针分别绑定至 `stride_init`、`stride_enqueue`、`stride_dequeue`、`stride_pick_next`、`stride_proc_tick`。
`````

---

## Challenge 1：FIFO 与 HRRN 调度算法

**负责人：** 2412591-贺翰林

````markdown
[PROMPT]

**任务**：在 ucore lab6 的调度器框架上实现 Challenge 1 的 FIFO（先来先服务）和 HRRN（最高响应比优先）两个非抢占式调度算法，并补齐可重复测试所需的预计服务时间接口、调度类切换方式和用户态测试程序。

**操作要求**：

- 必须在项目中新增或修改实际文件，不能只展示代码片段。
- 保持 `struct sched_class` 的五个接口和 `sched.c` 的通用 `schedule()` 流程不变，不修改 RR/Stride 的调度策略。FIFO/HRRN 通过空实现 `proc_tick` 实现非抢占，不能照搬 RR 的时间片逻辑。
- 新增 `kern/schedule/sched_common.[ch]`、`kern/schedule/sched_fifo.c`、`kern/schedule/sched_hrrn.c`，并在 `default_sched.h` 中声明 `fifo_sched_class`、`hrrn_sched_class`。
- 为 HRRN 在 `proc_struct` 中增加 `uint32_t burst_time` 和 `size_t enqueue_time` 字段，并在 `alloc_proc()` 中初始化；新增 `SYS_lab6_set_burst`（系统调用号 253）及用户态封装 `lab6_setburst()`，使父进程可以按 pid 设置子进程的预计 CPU burst。
- 在 Makefile 中增加 `SCHED` 构建变量，支持 `fifo`、`hrrn`、`rr`、`stride`，默认保持 `stride`；`sched_init()` 根据该变量选择调度类，未知值应报错。更改 `SCHED` 后需清理旧对象，避免复用旧配置。
- 新增最小测试程序 `user/sched_test.c`，用已知 burst 和到达延迟构造 T1、T2 两个场景，记录每个作业的 burst、开始时间、结束时间和完成顺序。不修改评分脚本、注入脚本或已有用户测试程序，不新增日志文件。
- 完成后分别以 `SCHED=fifo`、`SCHED=hrrn` 构建并运行测试；默认 `stride` 下原有 `make grade` 必须仍然通过（60/60）。

**输出要求**：使用下面 `[RELY]`、`[GUARANTEE]`、`[SPECIFICATION]` 中的真实接口和规格完成实现。代码应尽量复用 `struct sched_class` 和公共链表操作，不引入新的全局调度队列；测试输出应能被直接解析，用于计算等待时间、周转时间和完成顺序。

[RELY]

// 当前调度框架（已有）

```c
struct sched_class {
    const char *name;
    void (*init)(struct run_queue *rq);
    void (*enqueue)(struct run_queue *rq, struct proc_struct *proc);
    void (*dequeue)(struct run_queue *rq, struct proc_struct *proc);
    struct proc_struct *(*pick_next)(struct run_queue *rq);
    void (*proc_tick)(struct run_queue *rq, struct proc_struct *proc);
};

struct run_queue {
    list_entry_t run_list;
    unsigned int proc_num;
    int max_time_slice;
    skew_heap_entry_t *lab6_run_pool;
};
```

- `sched.c` 中已有 `sched_class_enqueue()`、`sched_class_dequeue()`、`sched_class_pick_next()` 和 `sched_class_proc_tick()`；`schedule()` 在选中 `next` 后会调用 `sched_class_dequeue(next)`，所以 `pick_next()` 只能选择、不能摘链。
- `sched.c` 中全局 `sched_class` 由 `sched_init()` 绑定；模板当前默认绑定 `stride_sched_class`。Makefile 需要通过编译宏把所选调度类传给 `sched_init()`。
- `struct proc_struct` 已有 `state`、`pid`、`runs`、`rq`、`run_link`、`time_slice`、`need_resched`、`lab6_run_pool`、`lab6_stride`、`lab6_priority` 等字段；本任务在末尾追加 `burst_time` 和 `enqueue_time`，并由 `alloc_proc()` 初始化为 0。
- `ticks` 是内核时钟计数，定义在 `kern/driver/clock.h`；用户态 `gettime_msec()` 返回 `ticks * 10` 毫秒。1 tick = 10 ms。
- `lab6_set_priority()` 是已有的“设置当前进程优先级”接口；本任务新增的 `lab6_set_burst()` 需要按 `pid` 找到目标进程并设置其预计 burst，二者用途不同。

// 现有可复用接口

```c
void proc_run(struct proc_struct *proc);
void schedule(void);
void wakeup_proc(struct proc_struct *proc);
void sched_class_proc_tick(struct proc_struct *proc);
struct proc_struct *find_proc(int pid);
void local_intr_save(bool intr_flag);
void local_intr_restore(bool intr_flag);
void list_init(list_entry_t *list);
void list_add_before(list_entry_t *listelm, list_entry_t *elm);
void list_del_init(list_entry_t *listelm);
bool list_empty(list_entry_t *listelm);
struct proc_struct *idleproc;
```

- `idleproc` 不参与普通就绪队列，`sched_class_enqueue()` 已经过滤它；公共链表入队函数仍应对 `idleproc` 做保护。
- 新进程由 `alloc_proc()` 初始化；`do_fork()` 之后会通过 `wakeup_proc()` 入队。父进程在子进程首次运行前可以修改子进程的 `burst_time`。

[GUARANTEE]

本任务需要新增或修改的主要接口、字段和文件：

```c
// kern/schedule/sched_common.c
void sched_list_init(struct run_queue *rq);
void sched_list_enqueue(struct run_queue *rq, struct proc_struct *proc);
void sched_list_dequeue(struct run_queue *rq, struct proc_struct *proc);

// kern/schedule/sched_fifo.c
struct sched_class fifo_sched_class;

// kern/schedule/sched_hrrn.c
struct sched_class hrrn_sched_class;

// kern/process/proc.h
uint32_t burst_time;
size_t enqueue_time;
int lab6_set_burst(int pid, uint32_t burst);
```

还需要：

- 在 `kern/process/proc.c` 的 `alloc_proc()` 中初始化 `burst_time` 和 `enqueue_time`，并实现 `lab6_set_burst()`；
- 在 `libs/unistd.h` 中定义 `SYS_lab6_set_burst`（253），在 `kern/syscall/syscall.c` 中分发，并补齐 `user/libs/syscall.[ch]`、`user/libs/ulib.[ch]` 的封装；
- 在 `Makefile` 中增加 `SCHED` 变量并传给编译器，默认 `stride`；
- 在 `default_sched.h` 中声明 `fifo_sched_class`、`hrrn_sched_class`，在 `sched_init()` 中按 `SCHED` 选择；
- 新增 `user/sched_test.c`，实现 T1、T2 测试；
- 不修改 RR/Stride 调度类、评分脚本和已有测试程序。

[SPECIFICATION]

## 1. 公共链表操作

**Pre-Condition**：`rq` 非空；入队/出队的 `proc` 有效。FIFO、HRRN 使用 `rq->run_list` 作为就绪队列，不使用 `lab6_run_pool`。

**Post-Condition**：

- `sched_list_init()` 将 `run_list` 初始化为空链表并将 `proc_num` 清零。
- `sched_list_enqueue()` 忽略 `idleproc`；对非空闲进程，要求它当前不在队列中、`proc->rq == NULL`，将其追加到 `run_list` 队尾，设置 `proc->rq = rq`，记录 `proc->enqueue_time = ticks`，并递增 `proc_num`。
- `sched_list_dequeue()` 要求进程确实在 `rq` 的队列中，将其从链表摘除并重新初始化节点，清除 `proc->rq`，递减 `proc_num`。
- 所有操作先保证 `proc->run_link`、`proc->rq`、`rq->proc_num` 三者一致，再允许调用者继续选择或切换。

## 2. FIFO 调度类

**Pre-Condition**：`rq` 已由 `sched_init()` 初始化；挂入的进程状态为 `PROC_RUNNABLE`，`pick_next()` 被调用时队列中可能为空。

**Post-Condition**：

- `fifo_sched_class.name = "FIFO_scheduler"`，五个回调均非空。
- `init()` 调用 `sched_list_init(rq)`。
- `enqueue()` 调用 `sched_list_enqueue(rq, proc)`，入队顺序即到达顺序。
- `dequeue()` 调用 `sched_list_dequeue(rq, proc)`。
- `pick_next()` 在队列为空时返回 `NULL`；否则返回队首进程，**不摘链**，由通用 `schedule()` 负责出队。
- `proc_tick()` 为空操作，不设置 `need_resched`；FIFO 是非抢占式，只有进程退出、阻塞或主动让出时才切换。
- `init()` 和回调不得使用 `time_slice` 来做时间片抢占。

**Requirements**：队列操作均使用现有调度框架的中断保护或由调用者保证互斥；不得直接遍历 `proc_list`。

## 3. HRRN 调度类

**Pre-Condition**：`rq` 和就绪队列中的每个进程都已完成入队初始化；每个候选进程的 `enqueue_time` 和 `burst_time` 可用。`burst_time` 为预计 CPU 时间，单位为 tick；0 表示未设置。

**Post-Condition**：

- `hrrn_sched_class.name = "HRRN_scheduler"`，五个回调均非空。
- `init()`、`enqueue()`、`dequeue()` 的队列行为与 FIFO 相同；每次入队更新 `enqueue_time`。
- `pick_next()` 在队列为空时返回 `NULL`；否则计算每个就绪进程的响应比
  $$R=\frac{W+S}{S}=\frac{(ticks-\text{enqueue\_time})+S}{S}$$
  并选择响应比最大的进程，其中 $S$ 为该进程的预计服务时间，`burst_time == 0` 时按 $S=1$ 处理以避免除零。比较时使用 64 位整数的交叉乘法，避免浮点数和溢出；不要直接修改队列中节点的位置，由 `schedule()` 负责 `dequeue`。
- 若两个进程响应比相同，保留队列中先入队的进程（即按入队顺序打破平局）。
- `proc_tick()` 为空操作，不设置 `need_resched`；HRRN 也是非抢占式。等待时间由 `enqueue_time` 随入队更新，不能使用进程的创建时间替代本次就绪等待时间。

**Requirements**：`pick_next()` 不摘链、不修改 `burst_time`；不得依赖 `lab6_run_pool`；`proc_tick()` 不得实现 RR 那样递减时间片并触发抢占。

## 4. `lab6_set_burst` 与进程字段

**Pre-Condition**：进程表已初始化；`pid` 是调用者指定的目标进程号。

**Post-Condition**：

- `pid <= 0`、目标不存在、目标是 `idleproc` 或目标已经是 `PROC_ZOMBIE` 时返回 `-E_INVAL`，不修改任何字段。
- 目标合法时写入 `proc->burst_time = burst` 并返回 0；允许父进程在子进程首次运行前设置其预计 burst。
- `alloc_proc()` 对新建 PCB 显式初始化 `burst_time = 0` 和 `enqueue_time = 0`；RR 和 Stride 不依赖这两个字段。
- 新增 `SYS_lab6_set_burst`（253）的用户封装 `lab6_setburst(int pid, uint32_t burst)`，保持原有 `lab6_setpriority()` 不变。

## 5. 编译期调度类选择

**Pre-Condition**：Makefile 提供 `SCHED` 变量；默认值为 `stride`。

**Post-Condition**：

- `SCHED=fifo`、`SCHED=hrrn`、`SCHED=rr`、`SCHED=stride` 分别将 `sched_init()` 绑定到 `fifo_sched_class`、`hrrn_sched_class`、`default_sched_class`、`stride_sched_class`。
- 未知的 `SCHED` 值必须明确报错，不能静默使用错误算法。
- 默认 `stride` 下 lab6 原有 RR/Stride 和 `make grade` 行为不变。
- 更换 `SCHED` 后应清理旧目标文件，或用能够追踪编译配置的方式强制重编译 `sched.c`；报告中说明测试命令。

## 6. T1/T2 测试程序

**Pre-Condition**：系统至少已实现 FIFO、HRRN 和 RR 调度类；用户程序可以通过 `lab6_setburst()` 设置子进程的预计 burst；用户态可通过 `gettime_msec()` 获取毫秒时间。

**Post-Condition**：

- 测试程序 `user/sched_test.c` 至少包含两个场景：
  - **T1**：4 个作业同时到达，burst 分别为 30、10、5、20 ticks；
  - **T2**：作业 J0（40 ticks）在 0 tick 到达，J1、J2、J3（各 5 ticks）分别在 10、20、30 ticks 到达；到达时间用控制进程的忙等待和 fork 时机实现。
- 每个作业输出一行 `[T<case>] job <id> burst <ticks> start <ms> finish <ms>`；控制进程输出 case start 和 all jobs done。
- 测试程序在启动时校准用户态工作量与毫秒的换算，使作业的实际 CPU 工作量与预计 burst 成比例；父进程设置自身较大的 burst，避免其 wait 循环干扰调度对比。
- T1 可比较 FIFO、RR、HRRN；T2 的到达控制依赖忙等待，只在非抢占式 FIFO/HRRN 下作正式对比，RR 的 T2 结果不作为结论。
- 验证时分别运行 `SCHED=fifo`、`SCHED=hrrn`，并从输出计算等待时间、周转时间、完成顺序；默认 `stride` 下复核 `make grade` 为 60/60。

## 7. 验证要求

- `make clean` 后分别构建 `SCHED=fifo`、`SCHED=hrrn`、默认 `stride`，均能编译链接。
- 运行 FIFO/HRRN 的 T1/T2，确认 FIFO 按到达顺序、HRRN 按响应比选择；同一用例中任务 burst 和到达时间保持一致。
- 默认 Stride 下运行 `make grade`，确认原有 `[Test RR Scheduler] PASS`、`[Test Stride Scheduler] PASS` 和 `Total Score: 60/60` 不被破坏。
- 不修改评分脚本、注入脚本或已有测试程序；测试日志不提交到仓库。
````

> 集成说明：以上为成员一负责的 FIFO/HRRN 实现提示词。合入成员二的 SJF/SRTF 后，本部分在不修改 FIFO/HRRN 调度类实现的前提下，复用 `user/sched_test.c` 通过 `SCHED=sjf` 追加了 T1/T2 的 SJF 对照，并在报告中补充了测试步骤。

## Challenge 1：SJF、SRTF 与任务同步实验

**负责人：** 2414034-丁欣怡

`````markdown
[PROMPT]

**任务**：实现非抢占式短作业优先 SJF 和抢占式最短剩余时间优先 SRTF。设计可重复的 T3、T4 实验，分别检验同时到达时的选择顺序，以及短作业错峰到达时的抢占行为。

**操作要求**：在 sched_sjf.c 和 sched_srtf.c 中分别定义调度类。复用现有 SCHED 选择机制、公共链表和 burst_time 字段。将登记、唤醒与统计集中在 sched_jobs.c，用户程序 schedtest 读取 sched_case_34 提供的只读任务数组。保留默认 Stride、原有策略、253 号 set_burst、255 号 set_priority 和全部评分程序。

**输出要求**：直接完成可编译的内核与用户态代码。说明登记、就绪、首次运行、抢占和退出各阶段的状态变化。给出每种组合的实测数据、计算方法及异常测试结果，明确区分预测值与实际 CPU 时间。

[RELY]

```c
void sched_list_init(struct run_queue *rq);
void sched_list_enqueue(struct run_queue *rq, struct proc_struct *proc);
void sched_list_dequeue(struct run_queue *rq, struct proc_struct *proc);
void wakeup_proc(struct proc_struct *proc);
void schedule(void);
extern volatile size_t ticks;
```

- 公共链表负责队尾插入、摘链、rq 归属及 proc_num 计数。框架选中候选后统一摘链。
- PCB 已有 burst_time、enqueue_time、lab6_priority 和 need_resched。新增 job_id、remaining_time、arrival_time、first_run_time、waiting_time 与 cpu_ticks，时间戳使用 size_t。第 0 tick 有效，未设置时间戳使用 (size_t)-1。
- 系统调用从 a1 至 a5 传递五个标量。单核临界区使用 local_intr_save 和 local_intr_restore，等待状态包含 WT_INTERRUPTED。用户程序可调用 fork、waitpid、kill 和 exit。

[GUARANTEE]

```c
int lab6_job_ready(uint32_t id, uint32_t count, uint32_t delay,
                   uint32_t burst, uint32_t priority);
int sys_lab6_job_ready(uint32_t id, uint32_t count, uint32_t delay,
                       uint32_t burst, uint32_t priority);
int sched_job_ready(uint32_t id, uint32_t count, uint32_t delay,
                    uint32_t burst, uint32_t priority);
void sched_jobs_tick(size_t now);
void sched_job_switch(struct proc_struct *prev, struct proc_struct *next);
void sched_job_exit(struct proc_struct *p, int status);
const struct sched_job *sched_case_34(unsigned id, size_t *count);
struct sched_class sjf_sched_class, srtf_sched_class;
```

两个调度类各自提供 pick_next 和 proc_tick，复用公共链表回调。为 sched_class 追加可选 should_preempt，SRTF 绑定 shorter。用户程序 schedtest 负责创建、回收和失败清理。

[SPECIFICATION]

### 1. 策略选择与抢占

SCHED=sjf 绑定 sjf_sched_class，SCHED=srtf 绑定 srtf_sched_class。两者复用公共链表的前三个回调，分别实现 pick_next 和空操作 proc_tick。按队首到队尾扫描一次，只有比较值严格更小时才更新候选。空队列返回 NULL，平局保留先入队者。

| 条件 | SJF | SRTF |
| --- | --- | --- |
| 选择依据 | burst_time | remaining_time |
| 新任务就绪 | 等待下次正常调度 | 严格更短时请求抢占 |
| 预计时长缺失 | 按 1 tick 比较 | 按 1 tick 比较 |

为 sched_class 增加可选回调 `bool (*should_preempt)(const struct proc_struct *running, const struct proc_struct *ready)`。SRTF 只在唤醒成功入队后比较，框架负责置 need_resched。回调不能摘链或直接切换进程。

时钟每次先结算当前任务，再唤醒到期任务。remaining_time 每次最多减一，最低为零。已登记任务剩余值为零时仍按零比较，直到进程自行退出。验证当前任务原剩余 6 tick、本次扣减后剩余 5 tick 的情形：新任务预计分别为 4、5、6 tick 时，只有 4 应触发抢占。

### 2. 登记与延迟唤醒

1. 使用系统调用号 254，按 id、count、delay、burst、priority 的顺序传参。work_units 留在用户态。CASE=0 禁用登记。每次仅接受同一父进程的一组任务，满足 1 <= id <= count <= 32，burst 和 priority 为正。拒绝重复编号、重复登记、组内数量不一致及其他父进程的混入。
2. 关中断后登记任务，写入初始时长和优先级，清除准备期统计，设置可中断睡眠。最后一名登记者也必须阻塞。全员到齐后的下一 tick 记为 t0。
3. 在 now - t0 达到 delay 时按编号调用 wakeup_proc，同一任务只释放一次。首次就绪才记录 arrival_time。登记成功的子进程从系统调用返回 0 后开始计算，失败返回负值。
4. 父进程创建失败时终止并回收已创建的子进程。处理重复编号、阻塞期间被 kill、父进程退出和异常取消，清除失效 PCB 引用，唤醒仍在等待的组员。连续启动两组任务，验证登记状态不残留。

### 3. 测量口径

- 每次实际等待从入队算到选中，登记和延迟睡眠不计入等待。首次调入时间只写一次。退出前输出 JOB 记录，包括策略、用例、编号、PID、优先级、预计时长、到达、首次运行、完成、等待、CPU 时间。
- 仅当 next != current 时输出 SW，记录相对 tick、原 PID、新 PID。从 t0 统计到最后一个任务退出，输出 SUMMARY。分别汇总全部切换和子任务直接切换，不能把父进程回收子任务时发生的切换都算成抢占。
- 单个任务的周转时间为完成减到达，响应时间为首次运行减到达。对本实验无额外阻塞的计算任务，检查周转是否等于就绪等待加 CPU 时间。若不一致，保留原始记录并排查时钟结算顺序。

### 4. 对照用例与验收

下表每个任务按（到达偏移，预计 CPU 时间，优先级，工作单位）给出。每单位执行 600 万次 volatile 无符号累加。跨策略固定相同工作量，禁止用墙钟截止时间代替计算量。

| 用例 | 任务参数 | 编译策略 | 重点核对 |
| --- | --- | --- | --- |
| CASE=3 | A(0,30,1,30)、B(0,5,1,5)、C(0,15,1,15) | fifo、sjf、srtf | 三者到达均为 0。记录完成顺序和平均周转时间 |
| CASE=4 | A(0,30,1,30)、B(5,4,1,4) | sjf、srtf | B 必须在第 5 tick 就绪。核对首次调入、A 的恢复时刻和实际切换 |

切换配置前执行 make clean。每种组合独立启动 QEMU 五次，核对策略名、任务数、正常退出和内存检查，再汇总逐轮结果。响应为 0 tick 只表示同一节拍内开始执行。恢复默认配置后运行原评分程序，单独报告评分和扩展实验结果。
`````

## Challenge 1：非抢占式静态优先级调度

**负责人：** 2412604-刘泽民

`````markdown
[PROMPT]
**任务**：在 ucore Lab 6 代码库中实现非抢占式静态优先级调度算法，并编写 4 个独立自包含的用户态定量测试程序，文件命名和代码格式与现有 `kern/schedule/` 和 `user/` 保持一致：
1. 新建 `kern/schedule/default_sched_priority_np.c`，实现非抢占式静态优先级调度类 `priority_np_sched_class`（`.name = "priority_np_scheduler"`）。
2. 修改 `kern/schedule/default_sched.h`，增加 `extern struct sched_class priority_np_sched_class;`。
3. 修改 `kern/schedule/sched.c` 的 `sched_init()`，增加 `#if defined(SCHED_PRIO_NP) / #elif defined(SCHED_RR) / #else` 宏切换，默认仍为 `&stride_sched_class`。
4. 修改 `kern/process/proc.c` 的 `do_fork()`，在 `proc->parent = current;` 后增加 `proc->lab6_priority = current->lab6_priority;`。
5. 新建 4 个自包含测试程序 `user/sched_prio_order.c`、`user/sched_mixed.c`、`user/sched_preempt_cmp.c`、`user/sched_starve.c`，仅引用原始 `<ulib.h>`/`<stdio.h>`/`<string.h>`/`<stdlib.h>`，不向 `user/libs/` 增加额外文件。

[RELY]
- `kern/schedule/sched.h`、`kern/schedule/default_sched.h`、`kern/process/proc.h`（`lab6_priority` 数值越大优先级越高）、`libs/list.h`、`kern/debug/assert.h`。
- `user/libs/ulib.h`（`fork`/`exit`/`waitpid`/`yield`/`getpid`/`gettime_msec`/`lab6_setpriority`），`cprintf` 不支持 `%f`，小数用定点整数 `%u.%02u` 输出。

[GUARANTEE]
```c
static void priority_np_init(struct run_queue *rq);
static void priority_np_enqueue(struct run_queue *rq, struct proc_struct *proc);
static void priority_np_dequeue(struct run_queue *rq, struct proc_struct *proc);
static struct proc_struct *priority_np_pick_next(struct run_queue *rq);
static void priority_np_proc_tick(struct run_queue *rq, struct proc_struct *proc);
struct sched_class priority_np_sched_class;
```

[SPECIFICATION]
- `priority_np_init`：初始化 `rq->run_list`，`rq->lab6_run_pool = NULL`，`rq->proc_num = 0`。
- `priority_np_enqueue`：按 `lab6_priority` 降序插入 `rq->run_list`（只插在第一个严格更低优先级节点前，保证同优先级 FIFO）；维护 `proc->rq`、`rq->proc_num`、`proc->time_slice`；不设置 `current->need_resched = 1`。
- `priority_np_dequeue`：断言 `!list_empty(&(proc->run_link)) && proc->rq == rq && rq->proc_num > 0`，摘链并更新计数和 `proc->rq = NULL`。
- `priority_np_pick_next`：队列为空返回 `NULL`，否则返回队首进程，不执行出队。
- `priority_np_proc_tick`：非抢占语义，时钟节拍到来时不置 `proc->need_resched = 1`。
- 4 个测试程序均先标定 10ms 忙等循环数，通过退出码高低 16 位打包回传响应时间与完成时间，父进程统一打印 RT/WT/TT/WTT、ATT/AWT/ART/AWTT、吞吐量与完成顺序。
`````

## Challenge 1：抢占式静态优先级调度

**负责人：** 2412604-刘泽民

`````markdown
[PROMPT]
**任务**：在 ucore Lab 6 代码库中实现抢占式静态优先级调度算法，沿用 `kern/schedule/default_sched_priority_np.c` 的队列结构、函数命名和代码格式：
1. 新建 `kern/schedule/default_sched_priority_p.c`，实现 `priority_p_sched_class`（`.name = "priority_p_scheduler"`）。
2. 修改 `kern/schedule/default_sched.h`，增加 `extern struct sched_class priority_p_sched_class;`。
3. 修改 `kern/schedule/sched.c` 的 `sched_init()`，增加 `#elif defined(SCHED_PRIO_P)` 绑定 `&priority_p_sched_class`，默认仍为 `&stride_sched_class`。

[RELY]
- `kern/schedule/sched.h`、`kern/schedule/default_sched.h`、`kern/schedule/default_sched_priority_np.c`、`kern/process/proc.h`（`idleproc`/`initproc`/`current`、`lab6_priority`、`need_resched`）、`libs/list.h`、`kern/debug/assert.h`。

[GUARANTEE]
```c
static void priority_p_init(struct run_queue *rq);
static void priority_p_enqueue(struct run_queue *rq, struct proc_struct *proc);
static void priority_p_dequeue(struct run_queue *rq, struct proc_struct *proc);
static struct proc_struct *priority_p_pick_next(struct run_queue *rq);
static void priority_p_proc_tick(struct run_queue *rq, struct proc_struct *proc);
struct sched_class priority_p_sched_class;
```

[SPECIFICATION]
- `priority_p_init` / `priority_p_dequeue` / `priority_p_pick_next`：与 `priority_np_*` 保持一致，队列按 `lab6_priority` 降序维护，同优先级保持 FIFO。
- `priority_p_enqueue`：按降序插入并维护队列状态后，当 `current != NULL && proc != current && current != idleproc && proc->lab6_priority > current->lab6_priority` 时，立即置 `current->need_resched = 1`。
- `priority_p_proc_tick`：若 `rq->run_list` 非空且队首进程 `head->lab6_priority > proc->lab6_priority`，置 `proc->need_resched = 1`；若队首优先级不高于当前进程则不触发抢占，同优先级保持 FIFO 连续运行。
`````
