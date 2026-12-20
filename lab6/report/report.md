# 操作系统实验报告

## 实验基本信息

| 项目 | 内容 |
|------|------|
| **实验名称** | Lab X: [实验名称] |
| **小组成员** | 学号1-姓名1、学号2-姓名2、学号3-姓名3 |
| **完成日期** | YYYY-MM-DD |

### 小组分工

练习如何分工？

| 成员 | 负责的练习/模块 |
|------|----------------|
| 学号1-姓名1 | [练习或模块名称] |
| 学号2-姓名2 | [练习或模块名称] |
| 学号3-姓名3 | [练习或模块名称] |

实验报告如何分工？

---

## 一、实验目的

<!-- 说明本次实验的主要目标和预期成果 -->

本实验的主要目的是：

1. [目的1：例如，理解用户态进程如何通过系统调用进入内核]
2. [目的2：例如，掌握进程创建、执行、退出的完整生命周期]
3. [目的3：例如，学习使用 AI 辅助开发操作系统核心功能]

---

## 二、实验环境

你们使用的 AI 工具

| 成员 | AI 编程工具 | 底层模型 | 备注 |
|------|------------|---------|------|
| 学号1-姓名1 | [例如：Cline（VS Code插件） / Claude Code（终端 Agent） / DeepSeek Harness等] | [例如：Claude Sonnet 4.5 / GPT-5.5 / DeepSeek-V4-Flash等] | [可选：特殊配置等] |
| 学号2-姓名2 | | | |
| 学号3-姓名3 | | | |

**说明：**
- **AI 编程工具**：指具体使用的终端工具、编辑器插件、桌面应用或浏览器界面
- **底层模型**：指该工具使用的大语言模型及版本

---

## 三、实验整体逻辑分析

### 2.1 本章节的逻辑主线

[请用自己的话描述本章实验的核心主线，例如：
- 本章围绕哪个核心主题展开？（例如：用户进程管理、虚拟内存、文件系统等）
- 整个实验解决什么问题？（例如：如何让用户程序运行在操作系统之上）]

### 2.2 功能的逐步实现

[说明本章实验是按照什么顺序逐步实现各个功能的，以及为什么要按这个顺序，例如：

1. 首先实现**功能A** → 为什么首先实现这个？（例如：建立系统调用接口是后续所有用户态功能的基础）
2. 接着再完善**功能B** → 为什么接着实现这个？（例如：有了系统调用后，需要能够加载和启动第一个用户进程）
3. 然后完成**功能C** → 为什么然后实现这个？（例如：有了第一个进程后，需要实现进程复制功能）
4. 最后补充了**功能D** → 为什么最后实现这个？（例如：最后完善进程退出和清理机制，形成完整闭环）]

---

## 四、实验内容与实现

### 功能模块一：调度器框架准备、代码更新与理解

**负责人：** 2412591-贺翰林

#### 模块功能描述

**需要实现/修改的函数：**

```c
static struct proc_struct *alloc_proc(void);          // kern/process/proc.c
void interrupt_handler(struct trapframe *tf);         // kern/trap/trap.c
void schedule(void);                                  // kern/schedule/sched.c
```

**功能说明：**

本模块是 lab6 调度子系统的框架接入层，不实现 RR 或 Stride 的具体调度策略。lab5 中 `schedule()` 直接遍历全局 `proc_list` 寻找下一个可运行进程；lab6 引入了 `struct sched_class` 和 `struct run_queue`，把“选择哪个进程”交给具体调度类，`sched.c` 只保留统一的调度流程。因此，本模块要使调度框架从进程创建、时钟节拍到调度入口三个环节全部接通：

1. **进程创建时确定调度初态**：`alloc_proc()` 为新 PCB 初始化 `rq`、`run_link`、`time_slice`、`lab6_run_pool`、`lab6_stride` 和 `lab6_priority`，保证进程在第一次入队前不会带着未定义的链表节点、斜堆节点或调度参数进入调度框架。
2. **时钟中断把节拍交给调度类**：`interrupt_handler()` 的 `IRQ_S_TIMER` 分支继续重新设置下一次时钟事件并更新 `ticks`，但不再直接写 `current->need_resched`，而是调用 `sched_class_proc_tick(current)`，由当前调度类决定时间片消耗和是否需要重新调度。
3. **调度入口只保留通用流程**：`schedule()` 清除 `need_resched`，把仍可运行的当前进程交还当前调度类，调用 `pick_next()` 选择下一个进程并调用 `dequeue()` 将其取出，没有就绪进程时回退到 `idleproc`，最后在进程不同时调用 `proc_run()`。它不再直接遍历 `proc_list`。

说明：指导书的“任务一/任务二”明确要求更新 `alloc_proc()` 和 `interrupt_handler()`；但调度框架要真正生效，lab5 遗留在 `sched.c` 中的 `schedule()` 也必须同步改为调度类框架版本，否则 `wakeup_proc()` 和时钟节拍虽然进入了调度类，实际调度仍会走 lab5 的固定轮询路径。本模块因此也完成了 `schedule()` 的框架化，对应的分析正是任务三中的“`schedule()` 在 lab6 中的变化”。

本模块与其它部分的关系如下：

- `alloc_proc()` 建立调度字段初始状态；`wakeup_proc()` 在 lab6 中负责把变为 `PROC_RUNNABLE` 且不是当前进程的进程加入当前调度类的运行队列。
- 时钟中断通过 `interrupt_handler()` → `sched_class_proc_tick()` → `sched_class->proc_tick()` 驱动时间片。
- `sched.c` 只通过 `sched_class_enqueue()`、`sched_class_dequeue()`、`sched_class_pick_next()` 访问具体调度类，RR、Stride 以及后续 Challenge 1 算法都由各自文件实现五个回调。
- 本模块不修改 `default_sched.c`、`default_sched_stride.c`、`sched.h`、`proc.h`、Makefile、评分脚本和用户程序，也不实现 Challenge 1/2。

#### 核心实现

##### 1. `alloc_proc()`：初始化调度字段

`alloc_proc()` 负责分配 PCB 并初始化各字段。lab6 的 `struct proc_struct` 已经增加了调度相关成员，但原有 `alloc_proc()` 只完成了 lab4/lab5 的基础初始化。本模块在保留原有 `memset()`、`state`、`pid`、`pgdir`、`list_link`、`hash_link` 初始化的基础上补充了以下代码：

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

        proc->rq = NULL;
        list_init(&(proc->run_link));
        proc->time_slice = 0;
        skew_heap_init(&(proc->lab6_run_pool));
        proc->lab6_stride = 0;
        proc->lab6_priority = 0;
    }
    return proc;
}
```

各字段的作用和初值理由如下：

- `rq = NULL`：新进程还没有进入任何运行队列。
- `list_init(&run_link)`：把运行队列链表节点初始化为空节点，避免后续 `list_add_before()`/`list_del_init()` 操作到未初始化的指针。
- `time_slice = 0`：时间片的具体值由具体调度类的 `enqueue()` 根据 `rq->max_time_slice` 初始化，本函数不提前设定时间片。
- `skew_heap_init(&lab6_run_pool)`：将斜堆节点的 `left`、`right`、`parent` 置空，保证 Stride 调度后续使用该节点时状态确定。
- `lab6_stride = 0`：进程的初始 Stride 值。
- `lab6_priority = 0`：表示优先级尚未通过 `lab6_set_priority()` 显式设置；`lab6_set_priority()` 会把传入的 0 归一化为 1，Stride 控制在计算步长时也应把 0 按默认优先级处理，避免除零。

`memset(proc, 0, sizeof(*proc))` 虽然已经把整块内存清零，但调度字段中的链表节点、斜堆节点和优先级具有独立语义，显式初始化可以避免读者误以为这些字段的初值来自“碰巧的零值”。本函数不把进程加入任何运行队列，`rq->proc_num`、`current` 和进程关系链等全局状态均不改变。

##### 2. `interrupt_handler()`：把时钟节拍交给调度类

lab5/lab6 的 `interrupt_handler()` 都在 `IRQ_S_TIMER` 分支中重新设置下一次时钟事件并递增 `ticks`。本模块把原先的直接设置 `need_resched` 改为调用框架提供的统一接口：

```c
case IRQ_S_TIMER:
    clock_set_next_event();
    ticks++;
    if (current != NULL) sched_class_proc_tick(current);
    if (ticks % TICK_NUM == 0) {
        print_ticks();
    }
    break;
```

- 时钟事件仍由 `clock_set_next_event()` 重新武装，`ticks++` 和每 `TICK_NUM` 个 tick 的 `print_ticks()` 行为保持不变。
- `current == NULL` 时（进程调度框架初始化之前）只更新时钟和计数，不解引用空指针。
- `current` 有效时调用 `sched_class_proc_tick(current)`。该函数在 `sched.c` 中已经实现：如果 `current != idleproc`，它调用当前调度类的 `proc_tick(rq, current)`；如果 `current == idleproc`，它直接设置 `idleproc->need_resched = 1`。
- 本模块不在 `trap.c` 中写死 RR 或 Stride 的时间片策略，也不在中断处理函数中直接调用 `schedule()`。时间片是否耗尽、何时设置 `need_resched` 由具体调度类决定。
- 其它中断原因分支和未知中断的打印逻辑保持不变。

##### 3. `schedule()`：改为基于 `sched_class` 的通用调度流程

lab5 的 `schedule()` 从当前进程之后开始扫描全局 `proc_list`，取下一个 `PROC_RUNNABLE` 进程，找不到就使用 `idleproc`。该实现与 lab6 的调度类框架重复且绕开了 `run_queue`，因此本模块用以下实现替换它：

```c
void schedule(void)
{
    bool intr_flag;
    struct proc_struct *next = NULL;

    local_intr_save(intr_flag);
    {
        current->need_resched = 0;

        if (current->state == PROC_RUNNABLE)
        {
            sched_class_enqueue(current);
        }

        if ((next = sched_class_pick_next()) != NULL)
        {
            sched_class_dequeue(next);
        }

        if (next == NULL)
        {
            next = idleproc;
        }

        next->runs++;
        if (next != current)
        {
            proc_run(next);
        }
    }
    local_intr_restore(intr_flag);
}
```

实现要点：

- 用 `local_intr_save()`/`local_intr_restore()` 保护从清除 `need_resched`、入队、选择、出队到可能的上下文切换的整个过程，避免队列一致性被时钟中断破坏。
- 进入调度时先清除当前进程的 `need_resched`，表示本次调度请求已经处理。
- 当前进程仍处于 `PROC_RUNNABLE` 时，调用 `sched_class_enqueue(current)` 把它交还给当前调度类；`sched_class_enqueue()` 内部会跳过 `idleproc`。当前进程若已经阻塞或成为僵尸，则不入队。
- `sched_class_pick_next()` 只负责选取，不会自动摘链。因此当其返回非空进程时，需要调用 `sched_class_dequeue(next)` 将选中的进程从运行队列取出。
- 没有可运行进程时以 `idleproc` 兜底；`idleproc` 本来就不在普通运行队列中，因此不对它调用 `sched_class_dequeue()`。
- `next->runs` 递增一次；只有 `next != current` 时才调用 `proc_run(next)` 做实际切换，`next == current` 时继续运行当前进程即可。

#### 框架理解与调度流程分析

##### 1. 调度类结构体 `struct sched_class` 分析

`struct sched_class` 可以看作调度策略的“虚函数表”，`sched.c` 中保存一个指向当前调度类的全局指针。各成员的含义和调用时机如下：

| 成员 | 调用位置 | 作用 |
|------|----------|------|
| `name` | `sched_init()` 打印调度类名称时使用 | 标识当前调度类，便于调试和观察启动日志 |
| `init(rq)` | `sched_init()` 设置 `rq->max_time_slice` 后调用 | 初始化某类调度算法自己的运行队列结构，例如 RR 初始化 `run_list`、`proc_num`，Stride 初始化斜堆头指针和队列计数 |
| `enqueue(rq, proc)` | `wakeup_proc()` 通过 `sched_class_enqueue()` 调用；`schedule()` 对仍可运行的当前进程调用 | 把进程加入就绪队列，并负责该算法特有的入队操作（如设置时间片、把节点插入链表或斜堆） |
| `dequeue(rq, proc)` | `schedule()` 在 `pick_next()` 选中非空进程后通过 `sched_class_dequeue()` 调用 | 把被选中的进程从就绪队列取出，维护进程的 `rq`、队列节点和 `proc_num` |
| `pick_next(rq)` | `schedule()` 通过 `sched_class_pick_next()` 调用 | 按当前算法规则选择下一个可运行进程；运行队列为空时返回 `NULL`，只选择、不摘链 |
| `proc_tick(rq, proc)` | 时钟中断通过 `sched_class_proc_tick()` 调用 | 消耗当前时间片；RR/Stride 在时间片耗尽时设置 `need_resched = 1`。非抢占式算法可将它实现为空操作 |

使用函数指针而不是在 `sched.c` 中直接写死固定调度函数，原因如下：

1. **策略与机制分离**：`sched.c` 只负责“入队—选择—出队—切换”的通用流程，具体“选择谁”和“时间片如何消耗”由调度类实现。调度算法可以独立编写和修改，通用流程不需要知道算法内部细节。
2. **可扩展性**：新增 RR、Stride、FIFO、HRRN 等算法时，只需新增一个实现五个回调的 `struct sched_class` 实例，再把 `sched_class` 指针指向它，不需要改动 `schedule()`、`wakeup_proc()`、进程创建和中断处理的代码。
3. **运行时可切换**：`sched.c` 通过全局 `sched_class` 指针调用接口，切换算法只需要改变这个指针的指向；具体算法内部的函数可以保持 `static`，只暴露调度类结构体。
4. **类似面向对象的设计**：函数指针相当于把一组操作封装成调度类对象，`schedule()` 通过统一接口调用，体现了 C 语言中对多态和“高内聚、低耦合”的模拟。函数指针调用开销相对于进程上下文切换和调度本身很小。

##### 2. `struct run_queue` 在 lab5 与 lab6 中的差异

lab5 的 `kern/schedule/sched.h` 只有 `schedule()` 和 `wakeup_proc()` 的声明，没有 `struct run_queue`、`struct sched_class` 或 `proc_struct` 的调度队列字段；lab5 的 `schedule()` 直接扫描全局 `proc_list`，用 `current->list_link` 定位当前进程之后的位置。也就是说，lab5 没有显式的“运行队列”数据结构，所有可运行进程和其他进程都混在同一个全局进程表中。

lab6 新增了如下运行队列结构：

```c
struct run_queue
{
    list_entry_t run_list;              // 就绪进程链表
    unsigned int proc_num;              // 就绪进程数量
    int max_time_slice;                 // 最大时间片
    skew_heap_entry_t *lab6_run_pool;   // Stride 斜堆的根节点
};
```

并在 `struct proc_struct` 中增加 `rq`、`run_link`、`time_slice`、`lab6_run_pool`、`lab6_stride`、`lab6_priority`。lab6 的运行队列需要同时支持链表和斜堆，原因如下：

- **链表的通用性**：`run_list` 加上进程的 `run_link` 构成一个通用的就绪链表，适合 RR 以及其他按队列顺序选择进程的算法，入队、出队和取队首都可以在 O(1) 时间内完成。它也是调度框架中“运行队列”最直观的表示。
- **斜堆对 Stride 的必要性**：Stride 每次需要选择当前 `lab6_stride` 最小的进程，并在选中后增加该进程的步长。线性扫描每次选择的复杂度是 O(n)；使用 `skew_heap` 优先队列后，插入和删除节点的复杂度为均摊 O(log n)，取最小 Stride 进程直接访问根节点即可。因此为 `run_queue` 预留 `lab6_run_pool` 作为斜堆根指针，`proc_struct` 中预留 `lab6_run_pool` 作为每个进程的堆节点。
- **同一结构兼容不同算法**：调度器框架只维护一个全局 `__rq`，但当前调度类由 `sched_class` 决定。不同调度算法对队列的组织方式不同：RR 需要 FIFO 链表，Stride 需要优先队列。`run_queue` 同时预留两种结构的字段，具体算法只使用自己需要的那一种，`sched.c` 不需要为不同算法定义不同的运行队列类型。
- **共性信息集中管理**：`proc_num` 记录就绪进程数量，`max_time_slice` 提供调度类初始化时间片的基线，二者对所有调度类都有意义。

因此，lab6 的运行队列既要支持链表又要支持斜堆，是为了让同一个调度类接口能够承载“队列型”和“优先级型”两类调度策略，而不是在框架层固定某一种数据结构。

##### 3. `sched_init()`、`wakeup_proc()` 和 `schedule()` 在 lab6 中的实现变化

| 函数 | lab5 行为 | lab6 行为 | 变化原因 |
|------|-----------|-----------|----------|
| `sched_init()` | 无此函数 | 初始化 `timer_list`，把 `sched_class` 绑定到 `default_sched_class`，设置全局 `rq` 和 `max_time_slice`，调用当前调度类的 `init()`，打印调度类名称 | 让调度框架在启动时选择一个调度类并初始化运行队列 |
| `wakeup_proc()` | 只把进程状态从非 `RUNNABLE` 改为 `RUNNABLE`，并将 `wait_state` 置零 | 在原有状态处理的基础上，若 `proc != current`，调用 `sched_class_enqueue(proc)` 将新就绪进程加入当前调度类的队列 | 让被唤醒的进程参与调度类管理；当前进程已经在运行，不应重复入队 |
| `schedule()` | 扫描 `proc_list` 找下一个 `PROC_RUNNABLE` 进程，跳过 `idleproc`，找不到则使用 `idleproc`，递增 `runs` 后调用 `proc_run()` | 清除 `need_resched`，当前进程可运行时通过 `sched_class_enqueue()` 入队，调用 `sched_class_pick_next()` 选择，选中后通过 `sched_class_dequeue()` 出队，无进程则回退 `idleproc`，递增 `runs`，不同时调用 `proc_run()` | 把“选择下一个进程”交给调度类，`sched.c` 不再包含具体调度策略 |

此外，lab6 还新增了 `sched_class_proc_tick()` 辅助函数：它在 `current` 不是 `idleproc` 时调用当前调度类的 `proc_tick()`，否则设置 `idleproc->need_resched = 1`。`interrupt_handler()` 只调用这个统一接口，不需要判断当前调度类是谁。

这些变化使 `sched_init()`、`wakeup_proc()`、`schedule()` 与具体调度算法解耦：它们只操作 `sched_class` 指针和统一的回调接口，不出现 RR、Stride 等算法名称；具体算法只需要实现自己的五个回调。这样调度框架的改动只集中在 `sched.c`，新增调度算法时不会破坏进程管理和中断处理代码。

##### 4. 调度类初始化流程

从内核启动到调度器初始化完成的流程如下：

1. `kern_init()` 完成 BSS 清零、控制台、设备树解析、物理内存管理、中断控制器和 IDT 初始化，并调用 `vmm_init()` 完成虚拟内存管理初始化。
2. 调用 `sched_init()`：
   - 初始化 `timer_list`；
   - 将全局 `sched_class` 指向 `default_sched_class`；
   - 将全局 `rq` 指向静态运行队列 `__rq`；
   - 设置 `rq->max_time_slice = MAX_TIME_SLICE`；
   - 调用 `sched_class->init(rq)`，由当前调度类初始化自己的就绪队列；
   - 打印 `sched class: <name>`，便于确认当前调度算法。
3. 调用 `proc_init()`，创建 `idleproc` 和 `initproc`。`alloc_proc()` 为新 PCB 初始化调度字段，`idleproc`/`initproc` 由此具备进入调度框架所需的确定初态。
4. 调用 `clock_init()` 初始化时钟中断，`intr_enable()` 打开中断，随后进入 `cpu_idle()`。当 `need_resched` 为真时，`cpu_idle()` 调用 `schedule()`，系统进入调度循环。

`default_sched_class` 与调度框架的关联方式如下：

- `default_sched_class` 在 `default_sched.h` 中通过 `extern struct sched_class default_sched_class;` 声明；其定义由 RR 调度类所在的 `default_sched.c` 提供。
- `sched_init()` 通过赋值 `sched_class = &default_sched_class;` 把全局调度类指针绑定到 RR 调度类。
- 之后 `sched_class_enqueue()`、`sched_class_dequeue()`、`sched_class_pick_next()`、`sched_class_proc_tick()` 都通过 `sched_class` 指针间接调用 RR 调度类的函数指针成员。
- 链接器在最终链接时解析 `default_sched_class` 的符号。如果 RR 调度类尚未定义，链接阶段会出现 `undefined reference to default_sched_class`；这是模块二尚未合入时的预期依赖，本模块没有用空实现掩盖它。

本模块不修改 `sched_init()` 中的调度类选择；模块二完成 RR 调度类后即可通过该初始化流程运行 RR 调度。后续完成 Stride 调度类后，只需在 `sched_init()` 中把绑定改为 `stride_sched_class`（或通过编译期选择机制选择）即可切换。

##### 5. 完整的进程调度流程图与 `need_resched` 的作用

调度来源和统一流程如下：

```text
[时钟中断路径]
用户进程被 S 模式时钟中断打断
  → trap 入口保存 Trap frame
  → interrupt_handler(tf) 处理 IRQ_S_TIMER
  → clock_set_next_event(); ticks++
  → current != NULL ? sched_class_proc_tick(current)
       ├─ current == idleproc → idleproc->need_resched = 1
       └─ 其他进程 → sched_class->proc_tick(rq, current)
                      └─ RR/Stride: time_slice 减 1；耗尽时 need_resched = 1
  → trap() 在从用户态返回前检查 current->need_resched
       └─ 为真 → schedule()

[唤醒路径]
wakeup_proc(proc)
  → proc->state = PROC_RUNNABLE，proc->wait_state = 0
  → proc != current ? sched_class_enqueue(proc)

[阻塞/退出/让出路径]
do_wait/do_exit 等把当前进程状态改为非 RUNNABLE（或 ZOMBIE）后直接调用 schedule()
do_yield() 只设置 current->need_resched = 1，等待 trap 返回或 cpu_idle() 消费

[统一调度入口 schedule()]
local_intr_save(intr_flag)
  → current->need_resched = 0
  → current->state == PROC_RUNNABLE ? sched_class_enqueue(current)
  → next = sched_class_pick_next()
  → next != NULL ? sched_class_dequeue(next)
  → next == NULL ? next = idleproc
  → next->runs++
  → next != current ? proc_run(next)
local_intr_restore(intr_flag)

[进程切换]
proc_run(next)
  → current = next
  → 使用 next->pgdir（为空时回退 boot_pgdir_pa）设置 satp，并 flush_tlb()
  → switch_to(&prev->context, &next->context)
```

`cpu_idle()` 在空闲循环中也会检查 `current->need_resched`，为真时调用 `schedule()`。因此，`idleproc` 在空闲时仍然可以被时钟节拍标记为需要重新调度。

`need_resched` 是“延迟调度请求”标志，在调度过程中承担以下作用：

- **由调度类或主动路径设置**：RR/Stride 的 `proc_tick()` 在时间片耗尽时设置 `current->need_resched = 1`；`do_yield()` 也设置该标志。非抢占式调度类的 `proc_tick()` 不做任何事，因此时钟节拍不会触发切换，进程只在阻塞、退出或主动让出时调度。
- **不在中断处理函数中直接切换**：`interrupt_handler()` 只更新调度类的节拍状态，不调用 `schedule()`，避免在中断上下文和 Trap frame 尚未处理完时进行上下文切换。
- **在安全调度点消费**：`trap()` 在从用户态返回前检查 `need_resched` 并调用 `schedule()`；`cpu_idle()` 在空闲循环中检查并调用；当前内核线程在 `in_kernel` 的 trap 分支中不会因时钟中断直接抢占，体现了 ucore 内核线程不可抢占、用户进程可被时钟中断抢占的设计。
- **在调度入口清零**：`schedule()` 一开始就把 `current->need_resched` 清零，表示本次调度请求已经处理；如果当前进程仍可运行，它会被重新入队，等待调度类下一次选择。
- **只表示调度需求，不表示具体算法**：`need_resched` 不关心是 RR 还是 Stride，具体的时间片策略由调度类的 `proc_tick()` 决定；这样调度框架、时钟中断和具体算法之间保持解耦。

##### 6. 调度算法切换机制

在现有框架下增加或切换调度算法，需要完成的修改集中在以下位置：

1. **实现调度类**：在独立源文件中实现 `init`、`enqueue`、`dequeue`、`pick_next`、`proc_tick` 五个函数，并定义对应的 `struct sched_class` 实例。例如 Stride 的 `stride_sched_class` 放在 `default_sched_stride.c` 中，RR 的 `default_sched_class` 放在 `default_sched.c` 中。
2. **声明调度类**：在 `default_sched.h` 中通过 `extern struct sched_class <name>_sched_class;` 声明，使 `sched_init()` 能够引用。
3. **选择调度类**：在 `sched_init()` 中修改 `sched_class` 的绑定，例如从 `&default_sched_class` 改为 `&stride_sched_class`；如果采用编译期选择，则在 Makefile/编译选项中传入选择宏，并通过条件编译只引用被选中的调度类。
4. **保证调度类自身一致**：每个调度类的 `init()` 初始化自己的队列，`enqueue()`/`dequeue()` 维护自己的节点与 `proc_num`，`pick_next()` 不摘链，`proc_tick()` 按是否抢占决定是否设置 `need_resched`。这些约束由调度类自己负责，不需要 `sched.c` 了解。

当前调度框架便于切换算法的原因：

- `sched.c` 只依赖 `sched_class` 中的五个函数指针，新的调度算法不需要修改 `schedule()`、`wakeup_proc()`、`trap()`、`proc.c` 或中断处理逻辑；
- 每个算法被封装在一个调度类的文件中，RR、Stride、FIFO、HRRN 等算法之间互不干扰；
- 切换时只需要改变 `sched_init()` 中的类指针或编译期选择宏，修改点少，容易回退和对比实验；
- 实验评分脚本注入的调度类测试也依赖这一统一接口，RR 和 Stride 只需保证各自 `.name` 与回调正确即可。

本模块不实现调度类选择开关；当前 `sched_init()` 仍绑定 `default_sched_class`（RR）。待模块二提供 RR 调度类后系统可以运行基础调度；模块三提供 Stride 调度类后，再完成 `sched_init()` 到 `stride_sched_class` 的切换（或按小组约定实现 `SCHED` 编译期选择），即完成 lab6 的调度算法切换。

#### 最终提示词

以下是经过迭代优化后，最终成功实现该功能的提示词：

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
  - `proc->lab6_priority = 0`，表示尚未通过 `lab6_set_priority()` 显式设置优先级；后续 Stride 调度在计算步长时必须把零优先级按默认优先级 1 处理。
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

#### 实现迭代过程

本模块的实现经过 2 次迭代：一次提示词审查修订，一次实际代码生成与编译验证。

##### 第一次迭代：提示词审查与修订

提示词初稿完成后，对照工程真实代码检查，发现并修正了以下问题：

**遇到的问题：**
- **问题1：`[RELY]` 中接口原型与实际工程不一致。** 初稿将 `local_intr_save()`/`local_intr_restore()` 写成 `void` 函数原型，将 `memset` 的返回类型写成 `void`；实际 `sync.h` 中前两者是带 `bool` 局部变量的宏，`string.h` 中 `memset` 返回 `void *`。
- **问题2：`schedule()` 规格中对 `dequeue` 时机的描述不够明确。** 初稿写成“在 `proc_run()` 之前或之后”调用 `sched_class_dequeue(next)`，但当前框架的约定是 `pick_next()` 返回非空进程后、`proc_run()` 之前调用一次，并且只在 `next != NULL` 时调用。
- **问题3：调度类切换与验证顺序的边界不清。** 初稿没有明确说明 `sched_init()` 中选择 `stride_sched_class` 属于后续公共接口工作，也没有说明完整验证依赖 RR/Stride 调度类，可能导致 AI 在本模块中修改 `sched_init()` 或添加伪调度类。

**问题解决策略：**
- 针对问题1：核对 `kern/sync/sync.h` 和 `libs/string.h`，在 `[RELY]` 中改为“中断保存/恢复宏”的说明，并修正 `memset` 原型。
- 针对问题2：在 `schedule()` 的 Post-Condition 和 Case 5 中明确 `pick_next()` → `dequeue(next)`（仅非空）→ `runs++` → `proc_run()` 的顺序，同时补充队列为空、`next == current`、`idleproc` 兜底等分支。
- 针对问题3：在操作要求中明确本模块不修改 `sched_init()` 的调度类选择，验证要求中说明 RR/Stride 合入后再进行完整集成测试；这样既避免越界修改，也避免用空实现掩盖外部依赖。

此外，确认 `proc.h` 中六个调度字段已经存在，提示词中明确禁止新增 PCB 字段，并规定只替换 `schedule()` 的 lab5 实现，保留其他框架函数和 lab2～lab5 的既有代码。

**结果：** 修订后的提示词与实际代码接口一致，作为最终版本使用。

##### 第二次迭代：代码生成与编译验证

使用最终提示词修改三个文件：

1. `kern/process/proc.c` 的 `alloc_proc()`：新增 `rq`、`run_link`、`time_slice`、`lab6_run_pool`、`lab6_stride`、`lab6_priority` 的初始化，保留原有 lab4/lab5 字段初始化。
2. `kern/trap/trap.c` 的 `interrupt_handler()`：在 `IRQ_S_TIMER` 分支中用 `sched_class_proc_tick(current)` 替换直接设置 `need_resched`，保留时钟事件重设、`ticks++`、周期打印和其它中断分支。
3. `kern/schedule/sched.c` 的 `schedule()`：用调度类辅助函数实现“清 `need_resched` → 当前可运行时入队 → `pick_next()` → 出队 → 回退 `idleproc` → `runs++` → `proc_run()`”的流程，替换 lab5 的 `proc_list` 遍历。

同时将 `kern/process/proc.c` 和 `kern/trap/trap.c` 中相关 lab6 标记的 `YOUR CODE` 替换为学号 `2412591`，保留 `lab6` 关键字。未新增文件，未修改 `default_sched.c`、`default_sched_stride.c`、头文件、Makefile、评分脚本和用户程序。

**编译验证：**

执行 `make -j4` 后，`kern/process/proc.c`、`kern/trap/trap.c`、`kern/schedule/sched.c` 均编译通过；链接阶段出现：

```text
riscv64-unknown-elf-ld: obj/kern/schedule/sched.o: in function `sched_init':
kern/schedule/sched.c:55: undefined reference to `default_sched_class'
```

该错误来自 `sched_init()` 对 RR 调度类的引用，而 `default_sched.c` 目前只有 `//lab6 function2 YOUR CODE` 占位，RR 调度类尚未由成员二实现。它不是本模块三个函数引入的编译错误。按照提示词中的约束，本模块没有添加空的 `default_sched_class`、测试桩或假实现来消除这一链接错误。

**当前结果：**

经过 2 次迭代，本模块最终：

- ✅ 三个目标文件编译通过
- ✅ 代码改动范围符合提示词要求（仅修改三个目标函数，未新增无关文件）
- ⏳ 整机链接和 `make grade` 验证待成员二完成 RR 调度类后联调
- ⏳ 运行时的调度行为验证（RR/Stride 测试、`priority`/`yield` 等）待 RR、Stride 调度类合入后完成

**关键改进点总结：**

1. 在 `[RELY]` 中补充了真实的 `sched_class`、`run_queue`、`proc_struct` 字段和当前代码状态，避免 AI 依据 x86 或旧版 ucore 的接口生成代码。
2. 在 `[SPECIFICATION]` 中明确了 `schedule()` 中 `pick_next()` 与 `dequeue()` 的顺序、空队列和 `idleproc` 兜底、`current == NULL` 和 `idleproc` 的时钟中断分支等边界条件。
3. 明确了跨模块依赖：本模块不实现 RR/Stride，不修改 `sched_init()` 的类选择，遇到 `default_sched_class` 未定义时如实保留依赖，不用空实现掩盖。

---

<!-- 功能模块二：RR 调度算法、功能模块三：Stride 调度算法以及 Challenge 1 由其他成员或后续工作补充。 -->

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

