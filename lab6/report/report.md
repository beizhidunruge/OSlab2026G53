# 操作系统实验报告

## 实验基本信息

| 项目 | 内容 |
|------|------|
| **实验名称** | Lab 6: 进程调度 |
| **小组成员** | 2412591-贺翰林、2414034-丁欣怡、2412604-刘泽民 |
| **完成日期** | 2026-12-24 |

### 小组分工

练习如何分工？

| 成员 | 负责的练习/模块 |
|------|----------------|
| 2412591-贺翰林 | 基础模块一：调度框架更新与理解；Challenge 1：FIFO、HRRN |
| 2414034-丁欣怡 | 基础模块二：RR 时间片轮转；Challenge 1：SJF、SRTF、任务登记与唤醒、T3/T4 实验；评分与提示词汇总 |
| 2412604-刘泽民 | 基础模块三：Stride 步进调度；Challenge 1：非抢占式优先级调度、抢占式优先级调度 |

实验报告如何分工？

各成员分别完成自己负责的基础模块与 Challenge 部分的实验报告撰写，整体逻辑分析、联调测试结果与总结部分汇总完善。

---

## 一、实验目的

本实验的主要目的是：

1. 理解操作系统的调度管理机制，掌握主动调度、被动调度以及进程状态切换的过程。
2. 熟悉 ucore 的系统调度器框架，理解调度类与运行队列如何将通用调度流程和具体调度策略分开，并实现缺省的 Round-Robin 调度算法。
3. 基于调度器框架实现 Stride Scheduling 调度算法来替换缺省的调度算法，理解进程优先级与 CPU 时间分配比例之间的关系。
4. 学习编写规格化的提示词，借助 AI 辅助完成操作系统核心调度模块的开发与验证。

---

## 二、实验环境

你们使用的 AI 工具

| 成员 | AI 编程工具 | 底层模型 | 备注 |
|------|------------|---------|------|
| 2412591-贺翰林 | DeepSeek Harness | DeepSeek-V4.1-Flash | |
| 2414034-丁欣怡 | Codex | GPT-6.3 Astra | |
| 2412604-刘泽民 | Claude Code（VS Code插件） | DeepSeek-V4.1-Flash | |

**说明：**
- **AI 编程工具**：指具体使用的终端工具、编辑器插件、桌面应用或浏览器界面
- **底层模型**：指该工具使用的大语言模型及版本

---

## 三、实验整体逻辑分析

### 2.1 本章节的逻辑主线

- 本章围绕**操作系统进程调度框架与调度算法的设计实现**展开。
- 在 Lab 4 和 Lab 5 中，`kern/schedule/sched.c` 里的 `schedule()` 是直接遍历 `proc_list` 的固定策略，无法灵活替换调度算法，也没有按优先级分配 CPU 资源的机制。Lab 6 通过引入调度类结构体 `struct sched_class` 和运行队列结构体 `struct run_queue`，把通用的调度流程与具体的调度策略分开，让内核可以按统一接口接入 Round-Robin、Stride 以及其他调度算法。

### 2.2 功能的逐步实现

本章实验按照“先准备框架、再实现简单算法验证流程、最后切换更复杂算法”的顺序推进：

1. 首先补回 Lab 2/3/4/5 的基础代码，并完成**功能模块一（调度器框架准备、代码更新与理解）** → 这一步需要在 `alloc_proc()` 中初始化进程控制块里新增的调度字段（`rq`、`run_link`、`time_slice`、`lab6_run_pool`、`lab6_stride`、`lab6_priority`），在 `interrupt_handler()` 的时钟中断分支中改用 `sched_class_proc_tick(current)` 将时钟节拍交给调度框架，并理解 `sched_init()`、`wakeup_proc()` 和 `schedule()` 如何调用调度类接口。只有把框架和时钟驱动接好，后续的调度算法才能真正运行起来。
2. 接着完成**功能模块二（Round Robin 调度算法）** → 基于运行队列中的双向链表 `run_list` 实现缺省的时间片轮转调度类 `default_sched_class`，先用逻辑最直接的算法验证整个调度框架的初始化、入队、选进程、出队和时间片消耗是否能正常跑通。
3. 然后完成**功能模块三（Stride Scheduling 调度算法）** → 在不改动通用调度流程的前提下，改用 `libs/skew_heap.h` 提供的斜堆优先队列实现 `stride_sched_class`，并在 `sched_init()` 中将当前调度类切换为 `stride_sched_class`，使不同优先级的进程按优先级比例获得 CPU 时间。
4. 最后完成 **Challenge 1** → 基于同一套 `struct sched_class` 框架扩展其他基本调度算法，设计测试用例对比不同算法在各项指标上的表现。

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
        proc->lab6_priority = 1;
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
- `lab6_priority = 1`：为每个新建进程提供正的默认权重，避免进程在显式调用 `lab6_set_priority()` 前以 0 优先级首次入队；`lab6_set_priority()` 仍会把传入的 0 归一化为 1。Stride 控制在计算步长时仍必须对 0 优先级做保护、避免除零（本组合并的 Stride 实现采用步长取 `BIG_STRIDE` 的处理）。

`memset(proc, 0, sizeof(*proc))` 虽然已经把整块内存清零，但调度字段中的链表节点、斜堆节点和优先级具有独立语义，显式初始化可以避免读者误以为这些字段的初值来自“碰巧的零值”。本函数不把进程加入任何运行队列，`rq->proc_num`、`current` 和进程关系链等全局状态均不改变。

##### 2. `interrupt_handler()`：把时钟节拍交给调度类

lab5/lab6 的 `interrupt_handler()` 都在 `IRQ_S_TIMER` 分支中重新设置下一次时钟事件并递增 `ticks`。本模块把原先的直接设置 `need_resched` 改为调用框架提供的统一接口：

```c
case IRQ_S_TIMER:
    clock_set_next_event();
    ticks++;
    sched_jobs_tick(ticks);
    if (current != NULL) sched_class_proc_tick(current);
    // if (ticks % TICK_NUM == 0) print_ticks();  // 最终联调时注释，减少串口输出
    break;
```

- 时钟事件仍由 `clock_set_next_event()` 重新武装，`ticks++` 和 `sched_class_proc_tick(current)` 的调用保持不变。`sched_jobs_tick(ticks)` 是 Challenge 1 集成时加入的作业统计钩子。
- `current == NULL` 时（进程调度框架初始化之前）只更新时钟和计数，不解引用空指针。
- `current` 有效时调用 `sched_class_proc_tick(current)`。该函数在 `sched.c` 中已经实现：如果 `current != idleproc`，它调用当前调度类的 `proc_tick(rq, current)`；如果 `current == idleproc`，它直接设置 `idleproc->need_resched = 1`。
- 本模块不在 `trap.c` 中写死 RR 或 Stride 的时间片策略，也不在中断处理函数中直接调用 `schedule()`。时间片是否耗尽、何时设置 `need_resched` 由具体调度类决定。
- 其它中断原因分支和未知中断的打印逻辑保持不变。
- 另外，`print_ticks()` 中实验三/五遗留的 `#ifdef DEBUG_GRADE` 调试分支会在第 100 tick 自动执行 `panic("EOT: kernel seems ok.")`。lab6 的 `priority` 测试需要运行约 2 秒（超过 100 tick），该分支会使 `make grade` 提前终止测试。联调后删除了该自动 panic；最终合并 Challenge 1 后，为减少测试串口输出，`IRQ_S_TIMER` 中的 `print_ticks()` 调用也被注释。评分脚本和测试程序未改动。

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
| `should_preempt(running, ready)`（可选） | `wakeup_proc()` 在唤醒成功并入队后调用 | Challenge 1 的 SRTF 使用它判断新就绪进程是否比当前进程更短，从而请求抢占；未设置该回调的调度类将其视为 `NULL` |

注：`should_preempt` 是 Challenge 1 为 SRTF 追加的可选扩展，模块一要求的五个核心回调及其调用语义保持不变。

使用函数指针而不是在 `sched.c` 中直接写死固定调度函数，原因如下：

1. **策略与机制分离**：`sched.c` 只负责“入队—选择—出队—切换”的通用流程，具体“选择谁”和“时间片如何消耗”由调度类实现。调度算法可以独立编写和修改，通用流程不需要知道算法内部细节。
2. **可扩展性**：新增 RR、Stride、FIFO、HRRN 等算法时，只需新增一个实现五个核心回调（SRTF 另设可选的 `should_preempt`）的 `struct sched_class` 实例，再把 `sched_class` 指针指向它，不需要改动 `schedule()`、`wakeup_proc()`、进程创建和中断处理的代码。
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
   - 将全局 `sched_class` 指向当前选中的调度类（模板初始指向 `default_sched_class`，模块三完成后切换为 `stride_sched_class`）；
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

本模块不修改 `sched_init()` 中的调度类选择。模块二完成 RR 调度类后即可通过该初始化流程运行 RR 调度；与模块三合并后，`sched_init()` 已改为绑定 `stride_sched_class`，启动日志打印 `sched class: stride_scheduler`。该切换只改变类指针，`schedule()`、`wakeup_proc()` 和中断处理等通用代码无需修改。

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

本模块不实现调度类选择开关。合并前模板的 `sched_init()` 绑定 `default_sched_class`（RR）；合并模块二、模块三后，`sched_init()` 已切换为 `stride_sched_class`，启动日志显示 `sched class: stride_scheduler`。RR 与 Stride 使用同一套 `schedule()`、`wakeup_proc()` 和中断处理代码，说明调度类切换不需要改动通用调度框架。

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

> 说明：该提示词用于模块一三处主体修改；与模块二、模块三联合调试后，将 `lab6_priority` 初值由 0 调整为 1，并移除了 `print_ticks()` 中 `DEBUG_GRADE` 下的自动 panic，详见第三次迭代。最终合并 Challenge 1 时，`IRQ_S_TIMER` 中的 `print_ticks()` 调用被注释并增加 `sched_jobs_tick(ticks)` 作业统计钩子，`struct sched_class` 末尾增加可选 `should_preempt` 供 SRTF 使用；这些是后续扩展，不改变本提示词要求的 `clock_set_next_event()`、`ticks++`、`sched_class_proc_tick(current)` 三个核心动作。

#### 实现迭代过程

本模块的实现经过 3 次迭代：一次提示词审查修订，一次实际代码生成与编译验证，一次与模块二、模块三合并后的联合调试与修正。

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

**阶段性结果（合并前）：**

- 三个目标函数的主体修改完成并通过编译
- 代码改动范围符合模块一要求
- 整机链接和 `make grade` 验证依赖模块二、模块三的调度类，留待合并后联调

**关键改进点总结：**

1. 在 `[RELY]` 中补充了真实的 `sched_class`、`run_queue`、`proc_struct` 字段和当前代码状态，避免 AI 依据 x86 或旧版 ucore 的接口生成代码。
2. 在 `[SPECIFICATION]` 中明确了 `schedule()` 中 `pick_next()` 与 `dequeue()` 的顺序、空队列和 `idleproc` 兜底、`current == NULL` 和 `idleproc` 的时钟中断分支等边界条件。
3. 明确了跨模块依赖：本模块不实现 RR/Stride，不修改 `sched_init()` 的类选择，遇到 `default_sched_class` 未定义时如实保留依赖，不用空实现掩盖。

##### 第三次迭代：与模块二、模块三联合调试

将 origin/main 的模块二 RR 代码、模块三 Stride 代码及报告合并到本分支后，整机编译链接通过；联调过程中发现并修正了以下集成问题。

**遇到的问题与解决策略：**

- **问题1：`alloc_proc()` 的 `lab6_priority` 初值为 0。** 新建进程（尤其是 `fork()` 后尚未调用 `lab6_set_priority()` 的子进程）会以零优先级首次进入就绪队列；模块三的 Stride 实现为处理零优先级采用 `BIG_STRIDE` 作为步长，可能使进程在首次被选中时产生较大的 Stride 偏移。解决：将 `alloc_proc()` 中的 `lab6_priority` 初值改为 1，为未显式设置优先级的进程提供正的默认权重，同时保留 Stride 对零优先级的除零保护，`lab6_set_priority(0)` 仍会归一化为 1。
- **问题2：`make grade` 在 100 tick 处被 `DEBUG_GRADE` 的 EOT 调试分支截断。** 合并后运行 `make grade` 时，RR/Stride 调度类测试和输出检查通过，但评分脚本定义的 `DEBUG_GRADE` 使 `print_ticks()` 在 100 tick 时执行 `panic("EOT: kernel seems ok.")`，而 `priority` 测试需要运行约 2 秒（超过 100 tick），因此无法到达 `all user-mode processes have quit.` 等检查点。解决：删除 `print_ticks()` 中实验三/五遗留的 `#ifdef DEBUG_GRADE` 自动 panic 代码，保留每 `TICK_NUM` 个 tick 的 `cprintf("%d ticks\n", TICK_NUM)` 统计输出；不修改评分脚本和测试程序。（后续合并 Challenge 1 时为减少串口输出又将该调用注释，最终代码不再打印 `100 ticks`。）
- **问题3：合并后 `sched_init()` 的调度类选择。** 模块三已将 `sched_init()` 从 `default_sched_class` 切换为 `stride_sched_class`；本模块未修改该选择，`schedule()`、`wakeup_proc()` 和中断处理通过 `sched_class` 指针自动适配，无需改动通用代码。

**最终验证结果：**

- `make -j4`：整机编译链接成功，生成 `bin/kernel` 和 `bin/ucore.img`。
- 在不定义 `DEBUG_GRADE` 的常规 QEMU 运行中，`priority` 正常完成，输出包含 `sched result: 1 2 2 3 3`、`all user-mode processes have quit.` 和 `init check memory pass.`；`sched result` 会随运行环境波动（联调中还出现过 `1 1 2 2 3`，与指导书示例接近）。
- `make grade`：注入测试通过 `[Test RR Scheduler] PASS`、`[Test Stride Scheduler] PASS`，输出检查通过，最终 `Total Score: 60/60`。
- 代码改动范围内未新增测试/日志文件，未修改评分脚本和用户程序。

**关键改进点总结：**

1. 将 `lab6_priority` 初值设为 1，同时保留 Stride 对零优先级的保护，避免新进程以零权重参与初始调度。
2. 删除 `DEBUG_GRADE` 下 100 tick 的 EOT panic，保留 tick 统计打印，使长时 `priority` 测试能够在评分脚本中完成。
3. 验证了调度框架的解耦效果：模块二/三只需实现各自调度类并在 `sched_init()` 中切换，`schedule()`、`wakeup_proc()`、时钟中断处理均无需修改。

---

### 功能模块二：Round Robin 调度算法

**负责人：** 2414034-丁欣怡

#### 模块功能描述

**需要实现的函数和调度类**

```c
static void RR_init(struct run_queue *rq);
static void RR_enqueue(struct run_queue *rq, struct proc_struct *proc);
static void RR_dequeue(struct run_queue *rq, struct proc_struct *proc);
static struct proc_struct *RR_pick_next(struct run_queue *rq);
static void RR_proc_tick(struct run_queue *rq, struct proc_struct *proc);
struct sched_class default_sched_class;
```

**功能说明**

RR 为就绪进程提供等长的 CPU 时间片。假设 A、B、C 依次就绪，A 用完时间片后回到队尾，B 成为新的队首。若 A 提前阻塞，则等待唤醒后携带剩余时间片重新入队。只有一个进程可运行时，框架可能再次选中当前进程，此时无需切换上下文。

| 操作 | 关键步骤 | 需要保持的条件 |
| --- | --- | --- |
| 初始化 | 用 list_init 建立循环链表哨兵 | 队列为空，计数为 0，时间片上限为正 |
| 入队 | list_add_before 在哨兵前插入 | 节点只能挂入一个队列，idle 不参与轮转 |
| 出队 | list_del_init 摘链并恢复自环 | 清空所属队列，计数减一，保留时间片 |
| 选择 | list_next 取队首，le2proc 还原 PCB | 空队列返回 NULL，重复查看不改变队列 |
| 时钟处理 | 递减正时间片，耗尽时置 need_resched | 不能减成负数，由框架在安全点调度 |

#### 最终提示词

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

#### 提示词设计说明与实现分析

规格将队列状态分为节点、归属和计数三个部分。仅检查进程状态无法发现重复挂链，因此入队前同时检查 rq 和 run_link。评分程序会将运行队列整体清零后调用初始化函数，规格要求此时恢复默认上限 5，又允许框架预设其他正值，以便比较不同时间片。选择和摘链分开，避免框架再次摘除同一节点。

#### 实现迭代过程

##### 第一次迭代：检查首次入队与独立测试

**遇到的问题**

内核可以编译，但首次入队触发 `proc->rq == NULL && list_empty(&proc->run_link)` 断言。此时模块一尚未完成，分配 PCB 时只清零了内存。空链表的两个指针应指向节点自身，清零不能建立自环。同期评分程序还引用了尚未定义的 stride_sched_class，链接失败。

**问题解决策略**

保留断言，在隔离副本中补齐节点初始化、调度类调用和时钟回调，先运行官方 RR 单项测试，再验证空队列、连续查看、出队复用、余量保留和时间片越界。官方单项和边界测试均通过。

##### 第二次迭代：集成调度框架与评分程序

**遇到的问题**

模块一、三合入后，评分程序提示 `no $qemu_out`。单独连接 GDB 时出现 `Truncated register 37 in remote 'g' packet`，调试器未正确识别 RISC-V 寄存器布局。

**问题解决策略与最终结果**

让 gdb-multiarch 加载内核 ELF 再连接 QEMU。原评分脚本中的 RR、Stride、用户程序和内核输出检查全部通过，得分 60/60。

#### QEMU 轮转测试记录

早期隔离测试中，三个同优先级子进程分别完成 1.5 亿次无符号累加。每种配置运行一次，前六次调入顺序均为 3 → 4 → 5 → 3 → 4 → 5。

| 时间片（tick） | 前六次调入时刻（tick） | 首轮 PID 3 到 PID 5 的间隔 | 子任务间直接切换次数 |
| ---: | --- | ---: | ---: |
| 1 | 3、4、5、6、7、8 | 2 | 119 |
| 5 | 1、6、11、16、21、26 | 10 | 14 |
| 10 | 2、12、22、32、42、52 | 20 | 8 |

直接切换次数只统计前后 PID 均为 3、4、5 中不同进程的记录，包含任务退出后的交接。首轮间隔从 PID 3 首次调入算起。

#### 思考题：Lab 6 为什么要修改 Lab 5 的 schedule()？

Lab 5 从当前进程在 `proc_list` 中的位置向后查找，跳过不可运行的进程。这个顺序取决于进程在全局链表中的位置。Lab 6 的 RR 要求按进入就绪队列的先后顺序调度，两种顺序可能不同。

例如，全局链表依次为 A、B、C。A 正在运行，C 已经就绪，B 刚从阻塞中唤醒。此时 RR 就绪队列为 C、B。A 用完时间片后回到队尾，队列变成 C、B、A，所以应当选中 C。若仍从全局链表中的 A 向后扫描，就会选中 B，让刚唤醒的进程越过已经等待的 C。

因此，Lab 6 的 `schedule()` 先将仍可运行的非空闲进程交给调度类入队，再调用 `pick_next` 选择候选，由 `dequeue` 将其摘出。没有候选时才运行空闲进程。这样，RR 可以在常数时间内选出队首，切换到 Stride 时也能沿用同一套调度流程。

#### 思考题：RR 有哪些优缺点？时间片大小如何影响系统性能？

RR 无需预知任务的运行时间。只要进程持续就绪，且新任务从队尾进入，它就能依次获得 CPU。代价是所有进程都按相同的时间片上限轮转，紧急任务也要等待排在前面的任务。

设有 $n$ 个持续就绪的进程，每个进程都用满长度为 $q$ 的时间片。忽略切换开销，一个进程用完时间片后，要等其余 $n-1$ 个进程各运行一次才能再次获得 CPU，等待时间约为 $(n-1)q$。本次实验中三个进程持续竞争 CPU 时，首轮从 PID 3 调入到 PID 5 调入需经过两个时间片。取 $q$ 分别为 1、5、10 tick 时，实测间隔分别为 2、10、20 tick，与推算一致。

时间片越短，后排进程越快得到响应，但切换更频繁。本次三组实验中，子任务之间的直接切换次数分别为 119、14、8。时间片过长时，许多任务能在第一个时间片内完成，RR 的表现趋近先来先服务。选择时间片需要同时考虑响应要求和切换成本，仅凭切换次数还不能确定哪个配置的吞吐量最高。

#### 思考题：如何修改提示词，使 RR 支持优先级？

如果目标是让高优先级进程获得更多 CPU 时间，同时保证低优先级进程也能轮到，可以在原提示词中增加以下约束。

- **[RELY]** 复用 `lab6_priority` 作为权重，数值越大，分配的时间片越长。将队列的 `max_time_slice` 作为基础时间片，明确单次运行的安全上限。
- **[GUARANTEE]** 保留五个 RR 回调和队尾轮转顺序，新增计算进程时间片上限的辅助函数，统一供入队和优先级调整时使用。
- **[SPECIFICATION]** 权重为零时按 1 处理。按基础时间片乘以权重计算个人上限，乘法前检查溢出并限制最大值。新任务或时间片耗尽的任务获得完整个人时间片。提前阻塞的任务保留余量，若优先级降低，则将余量截断到新上限。入队时应按个人上限判断余量是否合法，否则高权重进程的合法余量可能被误判为越界。
- **验收要求** 设置三个持续就绪的计算任务。等权时检查原有轮转顺序。权重为 1、2、3 且未触发上限时，观察多个完整轮次，检查累计 CPU 时间是否接近 1∶2∶3，并确认最低权重任务每轮都能运行。这里应统计运行时间，因为三者每轮被选中的次数仍然相同。

#### 思考题：当前 RR 是否支持多核调度？提示词还需增加哪些要求？

当前实现只适用于单核。调度框架使用全局 `current` 和单个运行队列，关中断只能阻止本核被中断。若两核同时查看队首，可能在任一核摘链之前就选中同一进程，导致重复出队，甚至让同一进程在两核同时运行。

在提示词中应明确每个 CPU 独立维护当前进程和运行队列，用自旋锁保护入队、选取和摘链，将选取与摘链放在同一临界区中。跨核迁移时按固定的 CPU 编号顺序获取两把队列锁，避免相互等待。还要规定唤醒任务时如何选择目标核、何时向远端核发送重调度通知，以及怎样结合 CPU 亲和性进行负载均衡。

验收时至少使用两个核，并发执行唤醒、调度和迁移。检查同一进程不会同时在两核运行、同一节点不会挂入两个队列、迁移前后任务总数守恒，并验证空闲核能够接收可迁移任务。

---

### 功能模块三：Stride Scheduling 调度算法

**负责人：** 2412604-刘泽民

#### 模块功能描述

**需要实现/修改的函数：**

```c
// kern/schedule/default_sched_stride.c
static int proc_stride_comp_f(void *a, void *b);
static void stride_init(struct run_queue *rq);
static void stride_enqueue(struct run_queue *rq, struct proc_struct *proc);
static void stride_dequeue(struct run_queue *rq, struct proc_struct *proc);
static struct proc_struct *stride_pick_next(struct run_queue *rq);
static void stride_proc_tick(struct run_queue *rq, struct proc_struct *proc);
struct sched_class stride_sched_class;

// kern/schedule/sched.c
void sched_init(void); // 将 sched_class 切换为 &stride_sched_class
```

**功能说明：**

在 `kern/schedule/default_sched_stride.c` 中实现基于斜堆优先队列的 Stride Scheduling 调度模块，通过 `kern/schedule/default_sched.h` 中的 `extern struct sched_class stride_sched_class;` 对外声明，并在 `kern/schedule/sched.c` 的 `sched_init()` 中选择 `stride_sched_class` 接入统一调度框架。

与 RR 调度器使用双向链表 `run_list` 不同，Stride 调度器每次都需要选出当前 `lab6_stride` 最小的可运行进程，因此使用 `libs/skew_heap.h` 提供的斜堆作为优先队列来组织就绪进程，将查找最小 `stride` 的开销从遍历整个队列的 $O(n)$ 降到优先队列取堆头的 $O(1)$（插入和删除为均摊 $O(\log n)$）。各字段在模块中的作用如下：

| 所属结构体 | 字段 | 作用 |
|---|---|---|
| `struct run_queue` | `lab6_run_pool` | 指向斜堆优先队列的堆头元素，队列为空时为 `NULL` |
| `struct run_queue` | `proc_num` | 当前在运行队列中的可运行进程数量 |
| `struct run_queue` | `max_time_slice` | 每个进程单次连续运行的最大时间片上限 |
| `struct proc_struct` | `lab6_run_pool` | 当前进程在斜堆中对应的优先队列节点 |
| `struct proc_struct` | `lab6_stride` | 当前进程的 stride 值（无符号 32 位整数），表示调度权 |
| `struct proc_struct` | `lab6_priority` | 当前进程的优先级，数值越大获得的 CPU 时间越多 |
| `struct proc_struct` | `time_slice` / `need_resched` / `rq` | 剩余时间片、重新调度标记、所属运行队列指针 |

**核心函数理解与实现思路：**

1. **`BIG_STRIDE` 与 `proc_stride_comp_f(a, b)`**：
   - 步长按 $\text{pass} = \text{BIG\_STRIDE} / \text{lab6\_priority}$ 计算。因为 `lab6_stride` 是 `uint32_t`，运行时间长了会回绕溢出，不能直接用无符号 `<` 比较。根据任意时刻运行队列中满足 $\text{STRIDE}_{\max} - \text{STRIDE}_{\min} \le \text{PASS}_{\max} \le \text{BIG\_STRIDE}$，将 `BIG_STRIDE` 定义为 32 位有符号整数最大值 `0x7FFFFFFF`，这样任意两个进程的 `lab6_stride` 做无符号减法后再转成 `int32_t`，其正负号就和理论上的大小关系一致。
   - 比较函数通过 `le2proc(a, lab6_run_pool)` 和 `le2proc(b, lab6_run_pool)` 取出两个进程，计算 `int32_t diff = (int32_t)(p->lab6_stride - q->lab6_stride)`，并严格返回 `1`、`0`、`-1`。这里不能直接返回 `diff`，因为 `libs/skew_heap.h` 中的 `skew_heap_merge()` 写的是 `if (comp(a, b) == -1)`，而不是 `< 0`。
2. **`stride_init(rq)`**：
   - 将运行队列初始化为空状态：调用 `list_init(&(rq->run_list))`，把 `rq->lab6_run_pool` 置为 `NULL`，`rq->proc_num` 置为 `0`。`rq->max_time_slice` 已由 `sched_init()` 在调用 `init` 前设为 `MAX_TIME_SLICE`。
3. **`stride_enqueue(rq, proc)`**：
   - 调用 `skew_heap_insert()` 将 `proc->lab6_run_pool` 按 `proc_stride_comp_f` 顺序插入 `rq->lab6_run_pool` 并写回新的堆头指针；设置 `proc->rq = rq` 并将 `rq->proc_num` 加 1。
   - 如果 `proc->time_slice <= 0` 或 `proc->time_slice > rq->max_time_slice`，则重置为 `rq->max_time_slice`，否则保留剩余时间片。入队时不能重置 `proc->lab6_stride`，否则进程用完时间片重新入队后之前累积的进度会丢失，破坏优先级比例；同时斜堆模式下不使用也不检查 `proc->run_link`。
4. **`stride_dequeue(rq, proc)`**：
   - 先用 `assert(proc->rq == rq && rq->proc_num > 0)` 检查队列状态一致，再调用 `skew_heap_remove()` 把 `proc->lab6_run_pool` 从斜堆中移除并更新堆头指针，然后 `rq->proc_num--` 并把 `proc->rq` 置为 `NULL`。
5. **`stride_pick_next(rq)`**：
   - 如果 `rq->lab6_run_pool == NULL`，说明运行队列为空，直接返回 `NULL`。
   - 否则堆头节点对应的就是当前 `lab6_stride` 最小的进程 `p`，通过 `le2proc(rq->lab6_run_pool, lab6_run_pool)` 取出。更新其 `lab6_stride` 时要单独处理 `p->lab6_priority == 0` 的情况（步长直接取 `BIG_STRIDE`，避免除以 0）；当 `p->lab6_priority > 0` 时累加 `BIG_STRIDE / p->lab6_priority`。该函数只负责选进程和更新 `stride`，不负责出队，出队由通用调度框架 `schedule()` 随后调用 `dequeue` 完成。
6. **`stride_proc_tick(rq, proc)`**：
   - 每次时钟中断由 `sched_class_proc_tick()` 触发。若 `proc->time_slice > 0`，先减 1，减到 0 时将 `proc->need_resched` 置为 1；若进入时 `proc->time_slice <= 0`，直接将 `proc->need_resched` 置为 1。未耗尽时不主动清零 `need_resched`，且因为正在运行的进程已经从运行队列出队，函数不修改 `rq` 也不对 `proc->rq` 做断言。
7. **`stride_sched_class` 与框架交互**：
   - 定义全局结构体 `stride_sched_class`，名称设为 `"stride_scheduler"`，依次绑定上述五个调度接口函数指针。在 `sched_init()` 中将 `sched_class = &stride_sched_class;` 后，进程唤醒（`wakeup_proc`）、切换（`schedule`）和时钟节拍（`sched_class_proc_tick`）都会通过统一接口自动调用 Stride 调度器。

#### 最终提示词

我最终用来生成该功能模块的完整提示词如下：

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

#### 提示词设计说明与 AI 生成结果分析

1. **Stride 调度规则的描述与验证**
   - 我在提示词的 `BIG_STRIDE 约束`、`stride_enqueue`、`stride_pick_next` 和 `stride_proc_tick` 中分别写明了调度规则：定义大常数 `BIG_STRIDE = 0x7FFFFFFF`，每次选择 `lab6_stride` 最小的进程并按 `BIG_STRIDE / lab6_priority` 累加步长；遇到 `lab6_priority == 0` 时步长取 `BIG_STRIDE` 避免除零；入队时保留进程已有 `lab6_stride`，只在 `time_slice` 无效或越界时重置为 `rq->max_time_slice`；时钟中断时递减 `time_slice`，减到 0 或进入时就 `<= 0` 则置 `need_resched = 1`。
   - 对照 AI 在 `kern/schedule/default_sched_stride.c` 生成的代码：`#define BIG_STRIDE 0x7FFFFFFF`、优先级为 0 的分支判断、入队时间片判断、时钟节拍递减和置位逻辑都按要求写出来了，没有在入队时误清 `lab6_stride`，也没有在时间片未耗尽时误清 `need_resched`。

2. **运行队列数据结构的描述与验证**
   - 我在 `[RELY]` 中贴出了 `struct run_queue`、`struct proc_struct` 与 `libs/skew_heap.h` 的真实定义，并特别注明 `skew_heap_merge` 内部用的是 `comp(a, b) == -1`；在 `[SPECIFICATION]` 中要求使用 `rq->lab6_run_pool` 作为斜堆头指针，入队调用 `skew_heap_insert`、出队调用 `skew_heap_remove`，同步维护 `proc->rq` 和 `rq->proc_num`，同时明确斜堆模式下不对 `proc->run_link` 做链表操作或断言。
   - 对照生成的代码：`stride_init`、`stride_enqueue`、`stride_dequeue` 和 `stride_pick_next` 都正确维护了 `rq->lab6_run_pool`、`proc->rq` 和 `rq->proc_num`，`stride_dequeue` 先通过 `assert(proc->rq == rq && rq->proc_num > 0)` 校验再移除节点并置 `proc->rq = NULL`，全程也没有混用 `run_link`。

3. **stride 溢出处理的描述与验证**
   - 我在提示词中根据 $\text{STRIDE}_{\max} - \text{STRIDE}_{\min} \le \text{PASS}_{\max} \le \text{BIG\_STRIDE}$，限定 `BIG_STRIDE` 为 `0x7FFFFFFF`，并在 `proc_stride_comp_f` 中要求将无符号 32 位差值以 `int32_t` 解释后严格返回 `1`、`0`、`-1`，不能直接返回差值。
   - 对照生成的代码：AI 写出了 `int32_t diff = (int32_t)(p->lab6_stride - q->lab6_stride);` 并按 `diff > 0`、`diff == 0`、`else` 分别返回 `1`、`0`、`-1`，既处理了 32 位无符号回绕溢出，也满足了 `skew_heap_merge` 对 `-1` 返回值的要求。

4. **调度框架接口的描述与验证**
   - 我在 `[GUARANTEE]` 中给出了 6 个 `static` 函数和全局 `stride_sched_class` 的函数签名，以及 `sched_init()` 的切换要求；在规格中进一步明确了接口边界：`stride_pick_next` 空队列返回 `NULL` 且不负责出队，`stride_proc_tick` 不修改运行队列也不断言 `proc->rq`，`stride_sched_class.name` 设为 `"stride_scheduler"`。
   - 对照生成的代码：`default_sched_stride.c` 保留了原有的 `#include` 与 `//lab6 function3` 注释标记（我已将 `YOUR CODE` 替换为学号 `2412604`），五个接口函数和全局 `stride_sched_class` 都符合框架要求；`sched.c` 也只改动了 `sched_init()` 中绑定 `sched_class = &stride_sched_class;` 的一行，没有误改其他函数。

#### 实现迭代过程

这个模块在写提示词和让 AI 生成代码的过程中一共改了 2 轮：

---

##### 第一轮：修改初版提示词里的多余约束

**遇到的问题：**
- 问题1：我写第一版提示词时，在 `stride_init` 里多写了一条“当 `rq->max_time_slice <= 0` 时设为 `MAX_TIME_SLICE`”的分支，但 `sched_init()` 在调用 `init` 之前已经设置了 `rq->max_time_slice = MAX_TIME_SLICE`，指导书对 `init` 的要求里也没有这一步，属于多余逻辑。
- 问题2：第一版 `stride_enqueue` 的后置条件我写了“`proc->time_slice` 处于有效范围 `(0, rq->max_time_slice]` 内”，回头看时发现，如果 AI 照着这句话在末尾加上 `assert(proc->time_slice > 0)`，当 `rq->max_time_slice` 未预先配置为正数时会触发断言失败。
- 问题3：第一版在解释为什么不检查 `proc->run_link` 时写得太偏测试用例，不像在描述调度器本身的实现逻辑。

**问题解决策略：**
- 针对问题1：删去 `stride_init` 的多余分支，只保留初始化 `run_list`、`lab6_run_pool = NULL` 和 `proc_num = 0`。
- 针对问题2：把 `stride_enqueue` 的时间片后置条件改成“按运行队列的 `rq->max_time_slice` 完成调整（剩余时间片无效或超过上限时重置为 `rq->max_time_slice`，否则保持原值）”。
- 针对问题3：改成直接说明“采用斜堆组织运行队列时，不对 `proc->run_link` 执行链表操作或断言”。

---

##### 第二轮：生成代码与检查测试

改完提示词后，我让 AI 直接修改项目文件，模块三本身没有出现编译错误或逻辑 bug。

**最终结果：**
- ✅ `kern/schedule/default_sched_stride.c` 一次生成完成，我先单独编译了 `obj/kern/schedule/default_sched_stride.o`，编译通过。
- ✅ 我逐个函数检查了 `proc_stride_comp_f`、`stride_init`、`stride_enqueue`、`stride_dequeue`、`stride_pick_next`、`stride_proc_tick` 与 `stride_sched_class`，都符合规格和指导书要求。
- ✅ 等组员把模块一、模块二的代码合并后，我运行 `user/priority.c` 输出了 `sched result: 1 1 2 2 3`（各优先级进程累计执行次数大致符合优先级比例），`make grade` 获得 `60/60` 满分。

**这一轮下来总结的两点经验：**
1. 在 `[RELY]` 中显式写明 `libs/skew_heap.h` 中是按 `comp(a, b) == -1` 判断的，提前避免了比较函数直接返回差值导致斜堆排序出错的问题。
2. 在 `[SPECIFICATION]` 中把 `stride_enqueue` 不重置 `lab6_stride`、`stride_pick_next` 不出队、`stride_proc_tick` 不检查 `proc->rq` 这些跨函数边界说清楚，生成的代码基本不用返工。

---

#### 思考题：为什么 Stride 算法经过足够多时间片后，分配到的时间片数目和优先级成正比

设运行队列中有 $n$ 个始终处于可运行状态、且每次被调度都会用满一个时间片（长度为 `max_time_slice`）的进程 $P_1, P_2, \dots, P_n$，它们的优先级分别为 $p_1, p_2, \dots, p_n$（$p_i \ge 1$），对应步长为：

$$\text{pass}_i = \frac{\text{BIG\_STRIDE}}{p_i}$$

记所有进程中最大的步长为 $\text{PASS}_{\max} = \max_{1 \le i \le n} \text{pass}_i$。先看一个关键结论：**在任意一次调度前后，运行队列中最大和最小的 `stride` 之差始终满足**

$$\text{STRIDE}_{\max} - \text{STRIDE}_{\min} \le \text{PASS}_{\max}$$

可以用归纳法说明：
- 初始时所有进程的 `stride` 都是 0，差值为 $0 \le \text{PASS}_{\max}$，成立。
- 假设某次调度前不等式成立。本次调度一定选中当前 `stride` 最小的进程 $P_k$（其值为 $\text{STRIDE}_{\min}$），并将它的 `stride` 更新为 $\text{STRIDE}_{\min} + \text{pass}_k$。
  - 更新后，新的最小值 $\text{STRIDE}'_{\min} \ge \text{STRIDE}_{\min}$。
  - 更新后，新的最大值 $\text{STRIDE}'_{\max}$ 有两种情况：如果它仍是原来的 $\text{STRIDE}_{\max}$，那么 $\text{STRIDE}'_{\max} - \text{STRIDE}'_{\min} \le \text{STRIDE}_{\max} - \text{STRIDE}_{\min} \le \text{PASS}_{\max}$；如果它变成了刚更新的 $\text{STRIDE}_{\min} + \text{pass}_k$，那么 $\text{STRIDE}'_{\max} - \text{STRIDE}'_{\min} \le (\text{STRIDE}_{\min} + \text{pass}_k) - \text{STRIDE}_{\min} = \text{pass}_k \le \text{PASS}_{\max}$。
- 所以每次调度后，所有进程的 `stride` 彼此之间最多只差一个 $\text{PASS}_{\max}$，不会越拉越远。

接着设经过足够多的时间片之后，任意两个进程 $P_i$ 和 $P_j$ 各自被调度执行的次数（即分到的时间片数目）分别为 $m_i$ 和 $m_j$。忽略整数除法的舍入误差时，它们当前的 `stride` 为：

$$S_i = m_i \cdot \text{pass}_i = m_i \cdot \frac{\text{BIG\_STRIDE}}{p_i}, \qquad S_j = m_j \cdot \text{pass}_j = m_j \cdot \frac{\text{BIG\_STRIDE}}{p_j}$$

由上面的差值上界 $|S_i - S_j| \le \text{PASS}_{\max}$ 可得：

$$\left| m_i \cdot \frac{\text{BIG\_STRIDE}}{p_i} - m_j \cdot \frac{\text{BIG\_STRIDE}}{p_j} \right| \le \text{PASS}_{\max}$$

两边同除以 $\text{BIG\_STRIDE}$，因为 $\text{PASS}_{\max} \le \text{BIG\_STRIDE}$，所以有：

$$\left| \frac{m_i}{p_i} - \frac{m_j}{p_j} \right| \le \frac{\text{PASS}_{\max}}{\text{BIG\_STRIDE}} \le 1$$

再两边同乘 $\frac{p_i}{m_j}$，得到：

$$\left| \frac{m_i}{m_j} - \frac{p_i}{p_j} \right| \le \frac{p_i}{m_j}$$

当总时间片数足够大时，$m_j$ 变得很大，右边的误差项 $\frac{p_i}{m_j}$ 趋近于 0，因此：

$$\frac{m_i}{m_j} \approx \frac{p_i}{p_j}$$

也就是说，经过足够多的时间片之后，每个进程分到的时间片数目和它的优先级成正比。实际实现中 `BIG_STRIDE / p_i` 存在整数除法向下取整的误差，把 `BIG_STRIDE` 取为尽量大的 `0x7FFFFFFF` 可以使这个截断误差非常小，对最终比例的影响可以忽略。

---

### Challenge 1：实现其他基本调度算法

#### 1. FIFO 与 HRRN 调度算法

**负责人：** 2412591-贺翰林

##### 设计目标与算法思路

本部分是Challenge 1：在 lab6 已有的 `struct sched_class` 框架上实现 **FIFO（先来先服务）** 和 **HRRN（最高响应比优先）** 两个非抢占式调度算法，并用可重复的测试比较它们与 RR 在等待时间、周转时间和完成顺序上的差异。

两种算法的共同实现约定：

- **非抢占**：`proc_tick` 是空操作，不设置 `need_resched`。时钟中断只更新时间计数，不会因为时间片耗尽而切换进程；进程只在退出、阻塞或主动调用 `yield()` 时产生调度。这样才在语义上区分于 lab6 的 RR，而不是把时间片改成另一种大小。
- **使用 `run_queue.run_list`**：`enqueue` 将进程追加到队尾，`dequeue` 将节点摘除并重新初始化；`pick_next` 只选择、不摘链，统一由 `schedule()` 在选中后调用 `sched_class_dequeue()`。
- **公共链表操作**：将 `sched_list_init()`、`sched_list_enqueue()`、`sched_list_dequeue()` 抽到 `sched_common.[ch]`，FIFO 和 HRRN 共用。入队时记录 `enqueue_time`，并维护 `proc->rq`、`rq->proc_num` 与 `run_link`；`idleproc` 不进入普通就绪队列。
- **不改变 RR/Stride**：两个新算法只在各自的 `sched_class` 中实现策略，不修改 `schedule()`、`wakeup_proc()`、中断处理或 RR/Stride 的回调。

**FIFO** 只根据到达顺序选择下一个进程：入队到队尾，取队首运行，运行中的进程不会被时钟中断抢占。优点是实现简单、到达顺序公平；当长作业先到达时，后续短作业会等待较久，出现护航效应。

**HRRN** 在每次选择时计算响应比：

$$
R = \frac{W + S}{S} = 1 + \frac{W}{S}
$$

其中 $W$ 是进程本次在就绪队列中的等待时间，$S$ 是预计服务时间（burst）。HRRN 总是选择响应比最高的进程；短作业的 $R$ 增长更快，但长作业的等待时间增加后 $R$ 也会上升，因此在有限作业集合中不会无限饥饿。实现上使用 `W = ticks - enqueue_time`，每轮扫描就绪链表；比较 `(W_a + S_a) / S_a` 与 `(W_b + S_b) / S_b` 时转化为 64 位整数交叉相乘，避免浮点误差和中间溢出；响应比相等时按队列中先入队的进程优先。

##### 数据结构与代码实现

本部分新增或修改的主要内容如下：

| 文件 | 内容 |
|------|------|
| `kern/schedule/sched_common.[ch]` | 公共链表队列入队、出队和初始化 |
| `kern/schedule/sched_fifo.c` | FIFO 调度类和 `fifo_sched_class` |
| `kern/schedule/sched_hrrn.c` | HRRN 调度类和 `hrrn_sched_class` |
| `kern/process/proc.[ch]` | 增加 `burst_time`、`enqueue_time` 字段和 `lab6_set_burst()` |
| `kern/syscall/syscall.c`、`libs/unistd.h`、`user/libs/*` | `SYS_lab6_set_burst`（253）及用户封装 |
| `Makefile`、`kern/schedule/sched.c` | `SCHED` 编译期选择和默认 `stride` |
| `user/sched_test.c` | T1/T2 用户态测试程序 |

`struct proc_struct` 新增的字段为：

```c
uint32_t burst_time;    // HRRN 使用的预计 CPU burst（tick）
size_t enqueue_time;    // 本次进入就绪队列时的 ticks
```

`lab6_set_burst()` 用于让测试控制进程在子进程首次运行前设置其预计 burst：

```c
int lab6_set_burst(int pid, uint32_t burst)
{
    if (pid <= 0) {
        return -E_INVAL;
    }
    struct proc_struct *proc = find_proc(pid);
    if (proc == NULL || proc == idleproc || proc->state == PROC_ZOMBIE) {
        return -E_INVAL;
    }
    proc->burst_time = burst;
    return 0;
}
```

HRRN 的选择逻辑如下，FIFO 的 `pick_next()` 则直接返回 `run_list` 队首：

```c
size_t now = ticks;
struct proc_struct *best = NULL;
list_entry_t *le = list_next(&(rq->run_list));

while (le != &(rq->run_list)) {
    struct proc_struct *p = le2proc(le, run_link);
    if (best == NULL) {
        best = p;
    } else {
        uint64_t bp = p->burst_time ? p->burst_time : 1;
        uint64_t bb = best->burst_time ? best->burst_time : 1;
        uint64_t wp = now >= p->enqueue_time ? (uint64_t)(now - p->enqueue_time) : 0;
        uint64_t wb = now >= best->enqueue_time ? (uint64_t)(now - best->enqueue_time) : 0;

        if ((wp + bp) * bb > (wb + bb) * bp) {
            best = p;
        }
    }
    le = list_next(le);
}
return best;
```

为了在不修改原有 lab6 默认行为的情况下测试新算法，`Makefile` 增加了 `SCHED` 变量，默认值为 `stride`；`sched_init()` 根据编译宏选择调度类，当前包括 `fifo`、`rr`、`sjf`、`hrrn`、`srtf`、`priority` 和 `priority_preempt`，遇到未知值会 `panic`。本部分 T1/T2 使用的命令为：

```text
make clean && make SCHED=fifo build-sched_test && make qemu
make clean && make SCHED=rr build-sched_test && make qemu
make clean && make SCHED=sjf build-sched_test && make qemu
make clean && make SCHED=hrrn build-sched_test && make qemu
```

每次更换 `SCHED` 都先执行 `make clean`，避免 `sched.o` 仍使用上一次的编译宏；`make qemu` 运行 `user/sched_test.c`，测试结束打印 `initproc exit.` 后自动退出。默认 `stride` 下的 `make grade` 不受这些选项影响。

##### 规格和提示词的写法

本部分的提示词采用与模块一相同的四段式结构，但范围限定在 Challenge 1 的两个算法和最小测试支持上。写提示词前核对了以下工程事实：

1. `struct sched_class` 的接口和 `schedule()` 的“先选、再摘、再切换”流程已经固定，所以 `pick_next()` 不能摘链，非抢占性只能通过空的 `proc_tick()` 实现，不能重新实现 RR 的时间片逻辑。
2. FIFO/HRRN 都使用 `run_queue.run_list`，且需要同时维护 `proc->rq`、`run_link`、`proc_num`；入队和出队应抽成公共函数，`enqueue_time` 必须在每次入队时更新。
3. HRRN 需要预计服务时间。当前用户接口不能让父进程直接设置子进程的预计 burst，因此补充了 `SYS_lab6_set_burst`（253）和 `lab6_setburst()`；该接口仅用于实验中的可控测试，不改变 `lab6_setpriority()` 的语义，也不影响 RR/Stride。
4. 为了在同一个工程中复现实验，Makefile 增加 `SCHED` 构建选项，默认仍为 `stride`；切换选项后必须重新编译 `sched.c`，否则会复用旧调度类的目标文件。
5. T2 需要让短作业在长作业等待期间依次到达。用户态控制进程在 fork 之前按目标 tick 忙等待即可实现到达控制；但在 RR 下控制进程本身可能被抢占，所以 T2 只对非抢占式 FIFO/HRRN 做正式对比。

提示词的结构如下：

- `[PROMPT]`：规定两个非抢占调度类、公共链表函数、新字段和测试系统调用、`SCHED` 构建变量、用户测试程序以及默认 `stride` 的回归要求。
- `[RELY]`：给出真实的 `sched_class`、`run_queue`、`proc_struct` 字段和已有辅助函数；说明 `pick_next()` 不摘链、`sched_class_enqueue()` 过滤 `idleproc`、`ticks` 与毫秒的换算，以及 RR/Stride 不可被修改。
- `[GUARANTEE]`：列出 `sched_list_*`、`fifo_sched_class`、`hrrn_sched_class`、`burst_time`/`enqueue_time`、`lab6_set_burst`、系统调用和测试程序。
- `[SPECIFICATION]`：分别规定公共队列不变量、FIFO 的到达顺序、HRRN 的响应比公式和并列/零 burst/溢出处理、`lab6_set_burst` 的校验、`SCHED` 选择规则以及 T1/T2 的测试场景和验证命令。

##### 最终提示词

本部分最终采用的提示词：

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

##### 测试用例与结果

测试程序为 `user/sched_test.c`。它在运行开始时先校准用户态循环工作量与毫秒的换算，使每个作业的实际工作量与其预计 burst 成比例；父进程设置自己较大的 `burst_time`，避免它的 `wait` 循环影响作业对比。测试中的时间均由用户态 `gettime_msec()` 测量，单位为毫秒（1 tick = 10 ms）。下表中的等待时间按 `start - arrival` 计算（即首次响应时间），周转时间按 `finish - arrival` 计算，完成顺序按 `finish` 排序。下表中的数值取自本节末尾的四张成员一实际运行截图；每次运行受校准和 QEMU 输出开销影响，绝对毫秒数会有小幅波动。

**测试步骤：**

1. 进入 `lab6/code`，执行 `make clean`，然后按上一节命令构建并运行当前 `SCHED` 的 `sched_test` 程序。每次切换 `SCHED` 前都重新执行 `make clean`。
2. 分别对 `SCHED=fifo`、`SCHED=rr`、`SCHED=sjf`、`SCHED=hrrn` 重复步骤 1；确认启动行显示对应的 `FIFO_scheduler`、`RR_scheduler`、`SJF_scheduler`、`HRRN_scheduler`。
3. 记录 T1、T2 的 `[T1]`/`[T2]` 作业行，按 `finish` 排序得到完成顺序，并按 `start - arrival`、`finish - arrival` 计算等待和周转时间。T2 的到达时刻由控制进程按 0/100/200/300 ms 触发。
4. 观察测试结束：输出应包含 `[sched] test done`、`all user-mode processes have quit.`、`init check memory pass.`，随后 `initproc exit.` 触发关机路径，QEMU 自动退出。
5. 恢复默认调度器：执行 `make clean && make build-priority && make qemu`，再执行 `make grade`，确认基础模块回归仍为 `Total Score: 60/60`。

> 说明：`make qemu` 使用 Makefile 的 QEMU 目标；`run-*` 目标依赖 Spike，在当前环境不可用，因此本部分统一使用 `make qemu`。最终集成的 `init_main()` 返回 0 触发 `initproc exit.` 后，`panic` 路径会调用 `sbi_shutdown()`，所以命令无需另加 timeout。

在 `SCHED=fifo`、`SCHED=rr`、`SCHED=sjf`、`SCHED=hrrn` 四种配置下均通过 `make clean` + `make SCHED=... build-sched_test` 编译链接，启动日志分别显示 `FIFO_scheduler`、`RR_scheduler`、`SJF_scheduler`、`HRRN_scheduler`，两个测试场景均正常结束。RR 的 T1 用于对照，T2 因控制进程在 RR 下会被抢占，不作为正式到达控制实验；T2 的正式比较对象为 FIFO、SJF、HRRN。

**T1 场景**：四个作业同时到达，依次为 J0（30 ticks）、J1（10 ticks）、J2（5 ticks）、J3（20 ticks）。因为都在同一 tick 之前 `fork` 并入队，FIFO 的完成顺序就是到达顺序；RR、SJF、HRRN 则根据时间片、预计服务时间或响应比选择。结果如下（等待时间和周转时间按相对时间计算）：

| 调度器 | 完成顺序 | 各作业等待时间 J0/J1/J2/J3 (ms) | 平均等待 (ms) | 平均周转 (ms) |
|--------|----------|----------------------------------|---------------|---------------|
| FIFO | J0→J1→J2→J3 | 0 / 250 / 330 / 380 | 240.0 | 372.5 |
| RR | J2→J1→J3→J0 | 10 / 60 / 110 / 150 | 82.5 | 395.0 |
| SJF | J2→J1→J3→J0 | 290 / 40 / 0 / 130 | 115.0 | 250.0 |
| HRRN | J0→J2→J1→J3 | 0 / 310 / 270 / 400 | 245.0 | 390.0 |

T1 说明：

- FIFO 严格按到达顺序运行，长作业 J0 先运行到完成，后面的作业等待。
- SJF 按 `burst_time` 从短到长选择，完成顺序为 J2（5）→J1（10）→J3（20）→J0（30），平均等待和平均周转都明显低于 FIFO；它是非抢占的，长作业会一直等到短作业全部结束。
- RR 的时间片抢占使短作业提前得到 CPU，平均等待时间最低（82.5 ms），但时间片切换和长作业 J0 的多次运行使平均周转时间高于 SJF。
- HRRN 在全体同时到达时，初始等待时间均为 0，响应比都为 1，按队列顺序选择 J0（长作业）。J0 完成后，J2 因 burst 最小、响应比最高而被选中，随后是 J1、J3，完成顺序为 J0→J2→J1→J3。本组截图中 HRRN 的平均等待（245.0 ms）和平均周转（390.0 ms）略高于 FIFO（240.0 ms、372.5 ms），明显高于 SJF，说明 HRRN 不是纯 SJF：初始同时到达时响应比相同，先执行队首长作业 J0，等待时间的影响要到后续选择才体现。

**T2 场景**：J0（40 ticks）在 0 tick 到达；J1、J2、J3（各 5 ticks）分别在 10、20、30 ticks 到达。控制进程在到达时刻通过 fork 产生新作业，并忙等待到下一个到达时刻；任务全部创建后控制进程进入 `wait`，此时队中已有长作业和逐步到达的短作业。结果如下：

| 调度器 | 完成顺序 | 各作业等待时间 J0/J1/J2/J3 (ms) | 平均等待 (ms) | 平均周转 (ms) |
|--------|----------|----------------------------------|---------------|---------------|
| FIFO | J0→J1→J2→J3 | 300 / 520 / 460 / 410 | 422.5 | 532.5 |
| SJF | J1→J2→J3→J0 | 420 / 200 / 140 / 80 | 210.0 | 320.0 |
| HRRN | J1→J2→J3→J0 | 440 / 200 / 140 / 90 | 217.5 | 342.5 |

T2 说明：

- FIFO 在控制进程让出 CPU 后直接选择队首的 J0，长作业先运行，它后面的短作业必须等它完成，短作业等待时间和平均周转时间较大。
- SJF 在控制进程让出 CPU 时选择 burst 最小的 J1，随后 J2、J3、J0，平均等待从 FIFO 的 422.5 ms 降到 210.0 ms。
- HRRN 在控制进程让出 CPU 时，J1、J2、J3 的等待时间分别已积累约 20、10、0 ticks，而 burst 只有 5 ticks，响应比明显高于 J0（40 ticks），因此同样优先运行短作业；J0 的等待时间增加到 440 ms，但由于等待时间增长，它最终仍会获得 CPU，没有无限饥饿。
- T2 中 SJF 与 HRRN 的完成顺序相同，因为本例的短作业 burst 相同且数量有限；HRRN 的价值在于长作业等待越久响应比越高，避免 SJF 在持续短作业到达时可能出现的长期饥饿，这一性质需要更长或连续到达的对照场景才能充分体现。

**测试截图：**

![FIFO 调度器 T1/T2 运行结果](./images/fifo_t1_t2.png)

![RR 调度器运行结果（T1 为正式对照，T2 不作为正式结论）](./images/rr_t1.png)

![SJF 调度器 T1/T2 运行结果](./images/sjf_t1_t2.png)

![HRRN 调度器 T1/T2 运行结果](./images/hrrn_t1_t2.png)

本部分 T1 的正式分工对照为 FIFO、RR、SJF，T2 为 FIFO、SJF、HRRN；表中另保留 HRRN 的 T1 结果作为补充。SRTF 的抢占场景由成员二的 T3/T4 实验覆盖。上述测试程序最初用于 FIFO、HRRN 与 RR 的对比；SJF/SRTF 合入后，在不修改 FIFO/HRRN 调度类的前提下，只通过切换 `SCHED=sjf` 复用同一个 `user/sched_test.c` 追加了 SJF 对照，并补充了对应数据。测试结果会随 QEMU 运行环境、校准结果和输出开销有小幅波动，但 FIFO 的顺序性和 HRRN 的响应比选择顺序稳定。

修改完成后，在默认 `stride` 下重新执行 `make clean`、`make -j4` 和 `make grade`，结果为 `[Test RR Scheduler] PASS`、`[Test Stride Scheduler] PASS`、`check output: OK`、`Total Score: 60/60`；新增的 FIFO/HRRN 程序没有破坏原有 lab6 回归测试。

##### 实现中的问题与修正

1. **无法从用户态设置另一个进程的预计 burst**：`lab6_set_priority()` 只能修改当前进程，而 HRRN 要求在子进程首次运行前就获得其预期服务时间。修正：增加 `SYS_lab6_set_burst`（253）和 `lab6_setburst(pid, burst)` 用户封装，由测试父进程在 `fork()` 后设置子进程的 `burst_time`；子进程不依赖 RR/Stride 字段。对非法 pid、idleproc 和僵尸进程返回 `-E_INVAL`。
2. **非抢占语义的实现**：如果直接复用 RR 的 `proc_tick()`（递减 `time_slice` 并在耗尽时设置 `need_resched`），FIFO/HRRN 会变成时间片轮转。修正：两个调度类的 `proc_tick()` 都是空操作，只有进程退出、阻塞或主动让出时才通过通用 `schedule()` 切换。
3. **HRRN 响应比计算中的并列与除零**：`burst_time == 0` 时如果直接做除法会除零；响应比相等的进程如果比较逻辑不稳定，可能导致顺序抖动。修正：`burst_time` 为 0 时按 1 处理；使用 64 位交叉相乘比较；使用严格大于号保持队列中先入队者优先。
4. **调度类切换的构建配置**：Makefile 的 `SCHED` 宏改变后，若 `sched.c` 没有重新编译，会继续使用上一次的调度类。修正：测试前执行 `make clean`，并在报告中明确测试命令；`SCHED` 的默认值保持 `stride`，确保原有 `make grade` 仍通过。
5. **T2 在 RR 下无法保持到达控制**：控制进程在忙等待期间可能被 RR 抢占，短作业会提前运行，导致 T2 的“到达时间”失去控制。修正：报告明确 T2 只对非抢占的 FIFO/SJF/HRRN 做正式比较，T1 用于比较 FIFO、RR、SJF（并保留 HRRN 对照）。
6. **合入 SJF/SRTF 后的测试复用**：成员二合入 `sched_sjf`/`sched_srtf` 后，`SCHED` 增加了 `sjf`、`srtf` 等取值；本部分保持 FIFO/HRRN 调度类不变，复用 `user/sched_test.c` 追加 SJF 的 T1/T2 对照。SRTF 需要 `remaining_time` 和可选的抢占回调，其抢占场景由成员二的 T3/T4 测试覆盖。

##### 适用范围与小结

- **FIFO** 实现简单、到达顺序公平，在作业长度相近或强调先来后到的场景下容易理解；但对短作业不利，长作业在前会造成明显的护航效应，短作业等待时间和平均周转时间大。对有限作业集合不会饥饿，但响应时间可能很差。
- **HRRN** 在非抢占算法中兼顾了短作业和等待时间，短作业获得更高响应比，长作业等待越久响应比越高，能缓解 SJF 可能造成的长作业饥饿；但需要预计服务时间（实际系统中通常来自历史运行时间的指数平滑或用户提示），预测偏差会影响选择，且每次选择需要扫描队列，复杂度为 O(n)。它更适合可以估计执行时间的批处理型作业。
- **RR** 通过时间片抢占改善短作业的首次响应和平均等待，但引入切换开销，且时间片大小会显著影响响应时间和吞吐量。
- 本部分完整实现了 FIFO、HRRN 两个非抢占式扩展调度类及可重复的 T1/T2 测试。合并 SJF/SRTF 后，T1/T2 已补充 SJF 对照；SRTF 的抢占场景由成员二 T3/T4 覆盖，优先级算法的定量对比如见 1.4。

---

#### 2. 非抢占式静态优先级调度

**负责人：** 2412604-刘泽民

##### 模块功能描述

**需要实现/修改的函数与文件：**

```c
// kern/schedule/default_sched_priority_np.c
static void priority_np_init(struct run_queue *rq);
static void priority_np_enqueue(struct run_queue *rq, struct proc_struct *proc);
static void priority_np_dequeue(struct run_queue *rq, struct proc_struct *proc);
static struct proc_struct *priority_np_pick_next(struct run_queue *rq);
static void priority_np_proc_tick(struct run_queue *rq, struct proc_struct *proc);
struct sched_class priority_np_sched_class;

// kern/schedule/default_sched.h
extern struct sched_class priority_np_sched_class;

// kern/schedule/sched.c
void sched_init(void); // 通过统一 SCHED=priority 切换调度类，默认仍为 Stride

// kern/process/proc.c
int do_fork(uint32_t clone_flags, uintptr_t stack, struct trapframe *tf); // 子进程继承父进程 lab6_priority
```

**功能说明与核心函数实现思路：**

我在 `kern/schedule/default_sched_priority_np.c` 中实现非抢占式静态优先级调度算法，在 `default_sched.h` 中对外声明 `priority_np_sched_class`，并在 `sched_init()` 中接入统一的 `SCHED=` 切换分支（默认保持 `stride`，指定 `SCHED=priority` 时切换到 `&priority_np_sched_class`）。

沿用 Lab 6 的优先级约定：`lab6_priority` 数值越大表示优先级越高；进程一旦创建并设定优先级，在运行期间调度器不会动态修改它的优先级。

1. **为什么使用有序双向链表 `run_list` 而不是斜堆 `lab6_run_pool`**：
   - 斜堆在合并时会交换左右子树，属于不稳定结构，相同优先级的进程多次插入删除后无法保证按先来先服务（FIFO）顺序出队。
   - 使用 `rq->run_list` 维护按 `lab6_priority` 降序排列的链表，入队时只插在第一个严格更低优先级的节点之前，这样既保证了同优先级严格 FIFO，又让 `pick_next` 和 `dequeue` 保持 $O(1)$。
2. **各接口函数实现**：
   - `priority_np_init(rq)`：初始化 `rq->run_list`，将 `rq->lab6_run_pool` 置为 `NULL`，`rq->proc_num` 置为 `0`。
   - `priority_np_enqueue(rq, proc)`：从 `rq->run_list` 队首向后遍历，找到第一个满足 `p->lab6_priority < proc->lab6_priority` 的节点，调用 `list_add_before()` 把 `proc->run_link` 插到它前面；如果整个队列都没有更低优先级节点，就插到队尾。接着更新 `proc->rq = rq`、`rq->proc_num++`，并在 `proc->time_slice` 无效或超过上限时重置为 `rq->max_time_slice`。入队时不设置 `current->need_resched = 1`，不抢占正在运行的进程。
   - `priority_np_dequeue(rq, proc)`：断言 `!list_empty(&(proc->run_link)) && proc->rq == rq && rq->proc_num > 0`，调用 `list_del_init(&(proc->run_link))`，`rq->proc_num--` 并把 `proc->rq` 置为 `NULL`。
   - `priority_np_pick_next(rq)`：队列为空返回 `NULL`，非空直接返回队首节点对应的进程 `le2proc(list_next(&(rq->run_list)), run_link)`；不执行出队。
   - `priority_np_proc_tick(rq, proc)`：**非抢占的关键点**。时钟中断到来时不递减时间片触发切换，也不设置 `proc->need_resched = 1`，正在执行的进程会一直占用 CPU，直到它主动调用 `exit()`、`wait()` 或 `yield()` 让出处理器。
3. **`do_fork()` 中的优先级继承**：
   - 在 `kern/process/proc.c` 的 `do_fork()` 中设置 `proc->parent = current;` 后增加了一行 `proc->lab6_priority = current->lab6_priority;`。
   - 一方面这符合一般操作系统 `fork` 后子进程继承父进程优先级的常规语义；另一方面在用户态构造同时到达的多任务测试时，如果不继承优先级，第一个拿到 CPU 并调高自己优先级的子进程在 `yield()` 后会立刻再次被优先级调度器选中，导致其他刚 `fork` 出来的子进程还没来得及调用 `lab6_setpriority()` 就被压住。加上继承后，父进程可以在高准备优先级（100）下连续 `fork` 出所有子进程，各子进程各自降为目标优先级（1~10）并 `yield()` 一次，就能确保所有任务在同一时刻带着目标优先级进入就绪队列，对优先级、Stride、RR、FIFO 均适用，也不影响原有 `priority.c` 测试。

##### 最终提示词

我用来生成非抢占式静态优先级调度器和 4 个定量测试用例的提示词如下：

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

##### 实现迭代过程

这部分代码我借助 Claude Code 改了 3 轮：

- **第一轮（写出初版并初步验证）**：先让 AI 写出了非抢占式静态优先级调度器和 4 组定量测试程序，跑了一遍确认高优先级优先、非抢占不打断、长短混合护航效应和低优先级饥饿这几个现象都能测出来。
- **第二轮（统一文件命名与测试代码结构）**：回头看第一版生成的文件时，发现 AI 把内核文件叫成了 `sched_prio_np.c`，还在 `user/libs/` 下多建了一个 `sched_bench.h`。为了和 `kern/schedule/default_sched*.c` 以及 `user/priority.c`、`user/matrix.c` 的结构一致，我让 AI 把内核文件重命名为 `kern/schedule/default_sched_priority_np.c`，内部函数统一叫 `priority_np_*`，同时删掉 `user/libs/sched_bench.h`，让 4 个测试文件各自独立、只引入 `<ulib.h>`/`<stdio.h>`/`<string.h>`/`<stdlib.h>`。
- **第三轮（合入组员代码并统一 `SCHED=` 切换后实测）**：等组员把模块一、模块二以及 `Makefile` 里统一的 `SCHED=` 切换方式合进仓库后，我合并代码并把非抢占式优先级切到了 `SCHED=priority`。接着跑了 `make grade` 拿到 `60/60` 满分（确认 `do_fork()` 里的优先级继承没有破坏原有测试），又分别在 `PRIO_NP`、`Stride`、`RR` 下把 4 组 QEMU 定量测试全跑了一遍，全部正常退出且通过内存检查。

---

#### 3. 抢占式静态优先级调度

**负责人：** 2412604-刘泽民

##### 模块功能描述

**需要实现/修改的函数与文件：**

```c
// kern/schedule/default_sched_priority_p.c
static void priority_p_init(struct run_queue *rq);
static void priority_p_enqueue(struct run_queue *rq, struct proc_struct *proc);
static void priority_p_dequeue(struct run_queue *rq, struct proc_struct *proc);
static struct proc_struct *priority_p_pick_next(struct run_queue *rq);
static void priority_p_proc_tick(struct run_queue *rq, struct proc_struct *proc);
struct sched_class priority_p_sched_class;

// kern/schedule/default_sched.h
extern struct sched_class priority_p_sched_class;

// kern/schedule/sched.c
void sched_init(void); // 通过统一 SCHED=priority_preempt 切换调度类，默认仍为 Stride
```

**功能说明与核心函数实现思路：**

在 `kern/schedule/default_sched_priority_p.c` 中实现抢占式静态优先级调度算法（`.name = "priority_p_scheduler"`），队列组织方式与算法一完全一致：使用 `rq->run_list` 维护按 `lab6_priority` 降序排列的双向链表，相同优先级严格保持 FIFO，从而使算法一与算法二的唯一变量集中在**是否允许高优先级进程抢占当前低优先级进程**。

在 ucore 的 trap 返回路径（`kern/trap/trap.c` 的 `trap()`）中，只要返回用户态前检测到 `current->need_resched == 1`，内核就会调用 `schedule()` 完成进程切换。因此抢占式静态优先级调度器在两个位置触发抢占：

1. **新进程入队即时抢占（`priority_p_enqueue`）**：
   - 将 `proc->run_link` 按优先级降序插入 `rq->run_list` 并同步更新 `proc->rq`、`rq->proc_num` 与 `proc->time_slice` 后，判断：
     ```c
     if (current != NULL && proc != current && current != idleproc &&
         proc->lab6_priority > current->lab6_priority)
     {
         current->need_resched = 1;
     }
     ```
   - 当有更高优先级的进程通过 `wakeup_proc()` 进入就绪队列时，立即把当前低优先级进程的 `need_resched` 置为 1，系统调用或中断返回用户态时即可立刻抢占。加上 `proc != current` 是为了避免 `schedule()` 重新入队当前进程时误触发；加上 `current != NULL && current != idleproc` 用于保证早期初始化与空闲线程场景安全。
2. **时钟节拍抢占检查（`priority_p_proc_tick`）**：
   - 每次时钟中断到来时，如果 `rq->run_list` 非空，取出队首（当前就绪队列中优先级最高）进程 `head = le2proc(list_next(&(rq->run_list)), run_link)`；若 `head->lab6_priority > proc->lab6_priority`，则将 `proc->need_resched = 1`。
   - 这一步用于覆盖“正在运行的进程主动通过 `lab6_set_priority()` 调低自身优先级（例如 `sched_preempt_cmp` 中 `L` 从 10 降回 1），而更高优先级进程已在队首等待”的情况，无需把调度器内部细节耦合进 `proc.c` 的 `lab6_set_priority()`。
   - 若就绪队列为空或队首进程优先级不高于当前进程（`<=`），则不置 `need_resched`，保持纯抢占式静态优先级语义：只会被严格更高优先级的进程抢占，同优先级任务仍按 FIFO 顺序连续运行。
3. **`priority_p_init` / `priority_p_dequeue` / `priority_p_pick_next`**：
   - 与非抢占式版本保持一致：`init` 初始化空链表并清零状态，`dequeue` 断言 `proc->rq == rq && rq->proc_num > 0` 后摘链并置 `proc->rq = NULL`，`pick_next` 直接返回队首进程且不执行出队。

##### 最终提示词

我用来生成抢占式静态优先级调度器的提示词如下：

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

##### 实现迭代过程

这一部分我直接参考前面写好的 `default_sched_priority_np.c` 写了提示词，让 Claude Code 一次生成了 `kern/schedule/default_sched_priority_p.c`，合并组员的 `Makefile` 改动时把切换选项统一改成了 `SCHED=priority_preempt`：
- 编译运行 4 组定量测试没有告警，在 QEMU 中均正常退出并通过内存检查；
- 默认 `SCHED=stride` 下重新执行 `make grade` 依然保持 `60/60` 满分。

---

#### 4. 优先级调度定量测试与多算法对比分析

##### 测试指标与测量方法

为了定量比较不同调度算法的差异，测试程序在用户态统计每个任务的以下指标，并汇总计算平均值与吞吐量：

- **响应时间（RT）**：$RT = T_{\text{first\_run}} - T_{\text{arrive}}$，任务到达后到第一次获得 CPU 开始正式计算经过的时间。
- **周转时间（TT）**：$TT = T_{\text{finish}} - T_{\text{arrive}}$，任务从到达至完成的总耗时。
- **等待时间（WT）**：$WT = \max(0, TT - T_{\text{burst}})$，任务在就绪队列中等待的总时间（下限钳位为 0 以吸收 10ms 时钟粒度的量化误差）。
- **带权周转时间（WTT）**：$WTT = TT / T_{\text{burst}}$，反映相对任务自身计算量的等待惩罚程度。
- **平均指标与吞吐量**：平均周转时间 ATT、平均等待时间 AWT、平均响应时间 ART、平均带权周转时间 AWTT，以及吞吐量 $\text{Throughput} = N / T_{\text{total}}$（单位：$\text{tasks/s}$）。

**两个测量实现细节：**
1. **CPU 工作量标定**：每次测试开始前，父进程先对齐一次 `gettime_msec()` 的 10ms tick 边界，统计 100ms 窗口内 `volatile` 忙等循环的迭代次数，折算出当前宿主机 QEMU 上 10ms 对应的迭代次数 `loops_per_10ms`，再用它来构造 100ms、150ms、200ms、300ms、500ms、600ms、800ms 的确定 CPU 服务时间。
2. **避免并发打印交错与无浮点限制**：每个子进程结束时把相对基准时刻 `t0` 的 `resp_ms`（高 16 位）和 `finish_ms`（低 16 位）打包进 32 位 `exit()` 退出码，父进程通过 `waitpid()` 统一回收后再一次性打印表格；由于 ucore 的 `cprintf` 不支持 `%f`，所有小数指标统一通过定点整数按 `%u.%02u` 输出。

##### 四个测试用例设计及实测结果

我在合并完模块一、模块二和模块三后的代码中，分别用 `SCHED=priority`（非抢占式静态优先级）、`SCHED=priority_preempt`（抢占式静态优先级）、默认 `SCHED=stride`（Stride）和 `SCHED=rr`（RR）编译并在 QEMU RISC-V 环境下实测了下面 4 组用例：

###### 测试 1：`user/sched_prio_order.c`（多优先级排序与同优先级 FIFO）

- **场景设计**：6 个等长任务（每个 burst = 200ms）同时到达，优先级依次为 `{2, 5, 1, 5, 3, 2}`。主要检验优先级调度的排序正确性、同优先级是否严格按 FIFO 执行、以及运行中是否不被时间片打断。

| 调度算法 | ATT (ms) | AWT (ms) | ART (ms) | AWTT | 吞吐量 (tasks/s) | 实际完成顺序与现象 |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| **PRIO_NP** | 673.33 | 475.00 | 480.00 | 3.36 | 5.17 | `T1(5)→T3(5)→T4(3)→T0(2)→T5(2)→T2(1)`，严格按优先级且同优 FIFO；各任务连续运行约 190~200ms 无打断 |
| **PRIO_P** | 688.33 | 490.00 | 491.66 | 3.44 | 5.08 | 同批到达时执行顺序与 `PRIO_NP` 完全一致（`T1→T3→T4→T0→T5→T2`），仅受 QEMU 标定波动影响 |
| **Stride** | 923.33 | 723.33 | 125.00 | 4.61 | 5.21 | 响应更快（ART 125ms），仍按高到低优先级顺序 `T1→T3→T4→T5→T0→T2` 完成，但因并发轮转 ATT 升高 |
| **RR** | 1090.00 | 890.00 | 125.00 | 5.45 | 5.12 | `T0→T2→T3→T5→T1→T4`，不区分优先级，ART 低但 ATT 与 AWTT 最高 |

`SCHED=priority` 下实测截图如下，优先级 5 的 `Task1` 先于 `Task3`、优先级 2 的 `Task0` 先于 `Task5`，且每个任务从 `FirstRun` 到 `Finish` 连续运行约 190~200ms 未被打断：

![PRIO_NP 多优先级排序与同优 FIFO 结果](./images/prio_np_order.png)

###### 测试 2：`user/sched_mixed.c`（长短混合负载与护航效应）

- **场景设计**：5 个任务同时到达，配置为 `T0(prio=1, 800ms)`、`T1(prio=5, 100ms)`、`T2(prio=3, 300ms)`、`T3(prio=4, 100ms)`、`T4(prio=2, 500ms)`，故意将低优先级长作业排在到达顺序最前面，用来对比不同算法在长短作业混合场景下的平均周转、等待与响应时间。

| 调度算法 | ATT (ms) | AWT (ms) | ART (ms) | AWTT | 吞吐量 (tasks/s) | 现象分析 |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| **PRIO_NP** | 706.00 | 346.00 | 352.00 | 1.74 | 2.82 | 高优短作业 `T1(100ms)`、`T3(190ms)` 最先完成，避免长作业挡路，ATT、AWT、AWTT 明显最优 |
| **PRIO_P** | 690.00 | 332.00 | 342.00 | 1.69 | 2.87 | 同批到达场景下与 `PRIO_NP` 调度序列相同（`T1→T3→T2→T4→T0`），ATT/AWTT 同样最优 |
| **Stride** | 904.00 | 544.00 | 100.00 | 2.85 | 2.77 | 既保持 100ms 低 ART，又按 `T1→T3→T2→T4→T0` 顺序完成，在响应和周转之间取得折中 |
| **RR** | 982.00 | 622.00 | 100.00 | 3.21 | 2.95 | ART 很低，但短作业与长作业轮流切分时间片，`T1(100ms)`、`T3(100ms)` 完成时间被拉长至 340ms、430ms（WTT 达 3.40、4.30） |

###### 测试 3：`user/sched_preempt_cmp.c`（错峰到达：非抢占与抢占/时间片对比）

- **场景设计**：低优先级长任务 `L(prio=1, 600ms)` 先启动并独占 CPU 运行 150ms 后，创建高优先级短任务 `H(prio=10, 100ms)`，随后 `L` 继续跑完剩余 450ms（不调用 `yield()`）。专门用于定量测量高优任务中途到达时的响应延迟，直接对比 `PRIO_NP` 与 `PRIO_P`。

| 调度算法 | `H` 响应时间 RT (ms) | `H` 等待时间 WT (ms) | `H` 周转时间 TT (ms) | `H` 带权周转 WTT | `L` 周转时间 TT (ms) | 现象分析 |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| **PRIO_NP** | 430 | 430 | 530 | 5.30 | 570 | 非抢占：`H` 虽然优先级远高于 `L`，仍必须等 `L` 跑完剩余约 430ms 后才能启动，综合 `ATT=550.00ms / ART=215.00ms / AWTT=3.12` |
| **PRIO_P** | **10** | **0** | **100** | **1.00** | 680 | 抢占：`L` 降回低优先级后在下一个时钟节拍（10ms 内）即被 `H` 抢占，`H` 连续跑完后才恢复 `L`，综合 `ATT=390.00ms / ART=5.00ms / AWTT=1.06` 明显优于其余算法 |
| **Stride** | 100 | 90 | 190 | 1.90 | 670 | `L` 时间片用完后切出，`H` 凭借 10:1 的高权重迅速完成，但响应和周转均慢于 `PRIO_P` |
| **RR** | 50 | 90 | 190 | 1.90 | 700 | 仅等 1 个时间片（50ms）即响应，随后与 `L` 按 1:1 轮转完成 |

`SCHED=priority`（非抢占）与 `SCHED=priority_preempt`（抢占）实测对比截图如下：前者 `L` 一直运行到 `570ms` 结束后 `H` 才启动（`RT=430ms`）；后者 `L` 在 `t=140ms` 创建 `H` 并降回优先级 1 后，下一个时钟节拍（`t=150ms`）即被 `H` 抢占（`RT=10ms`、`WT=0ms`、`WTT=1.00`）：

![PRIO_NP 错峰到达测试结果](./images/prio_np_preempt_cmp.png)

![PRIO_P 错峰到达测试结果](./images/prio_p_preempt_cmp.png)

###### 测试 4：`user/sched_starve.c`（低优先级饥饿与公平性）

- **场景设计**：低优先级任务 `Task0(prio=1, 150ms)` 与 5 个高优先级任务 `Task1~5(prio=8, 150ms)` 同时到达，分别统计高优先级组平均值与低优先级 `Task0` 的指标，观察静态优先级调度的饥饿问题。

| 调度算法 | 高优组 ATT / ART (ms) | 低优 `Task0` RT (ms) | 低优 `Task0` WT (ms) | 低优 `Task0` TT (ms) | 低优 `Task0` WTT | 现象分析 |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| **PRIO_NP** | 424.00 / 282.00 | 710 | 690 | 840 | 5.60 | `Task0` 必须等全部 5 个高优任务结束后才开始运行；若高优任务不断到来，`Task0` 会一直得不到 CPU（饥饿） |
| **PRIO_P** | 436.00 / 288.00 | 740 | 750 | 900 | 6.00 | 与 `PRIO_NP` 一样存在低优先级饥饿风险：高优组全部跑完后 `Task0` 才首次获得 CPU |
| **Stride** | 800.00 / 150.00 | 0 | 760 | 910 | 6.06 | `Task0` 很快获得首次响应，并持续按 1:8 份额推进，不会饥饿；同时高优组全部先于 `Task0` 完成 |
| **RR** | 852.00 / 150.00 | 0 | 490 | 640 | 4.26 | 所有任务平等分时间片，低优无饥饿，但高优任务无任何优先保障 |

##### 各调度算法指标差异与适用范围

| 调度算法 | 响应时间 (ART) | 周转/带权周转 (ATT/AWTT) | 优先级保障 | 饥饿风险 | 适用范围 |
| --- | --- | --- | --- | --- | --- |
| **非抢占式静态优先级（PRIO_NP）** | 较差（高优若中途到达仍需等待当前进程结束） | 同批到达且高优偏短时较好 | 强（同批就绪严格按优先级） | **有**（低优可能饿死） | 任务重要度分明、执行过程不宜被打断的批处理系统或分级后台队列 |
| **抢占式静态优先级（PRIO_P）** | 高优任务极佳（`sched_preempt_cmp` 中 `H` 的 RT 仅 10ms），低优较差 | 错峰高优短任务场景最优（综合 AWTT=1.06） | **最强**（高优可立即抢占） | **有**（需配合老化或优先级继承） | 实时控制、紧急告警处理、对高优先级响应延迟敏感的系统 |
| **Stride Scheduling** | 较好（按时间片轮转响应） | 中等（高于串行类算法） | 按优先级比例分配 CPU | **无** | 多租户服务器、需要按权重确定性分配算力且防止低优饥饿的场景 |
| **RR（时间片轮转）** | **很好**（所有任务快速响应） | 较差（轮转拉长单任务完成时间） | 无 | **无** | 通用分时交互系统、多用户终端与桌面环境 |
| **FIFO（先来先服务）** | 差（易受长作业阻塞） | 差（长短混合时护航效应严重） | 无 | **无** | 作业运行时间相近、对交互响应无要求的简单批处理队列 |
| **SJF / SRTF / HRRN**（组内其余算法） | SRTF 对短作业响应好，SJF/HRRN 一般 | SJF/SRTF 理论 ATT/AWT 最优，HRRN 折中 | 偏向短作业（HRRN 兼顾等待时间） | SJF/SRTF 易饿死长作业，HRRN 无饥饿 | 已知或可估计作业运行时间的批处理计算调度 |

---


#### 5. SJF、SRTF 与任务同步实验

**负责人：** 2414034-丁欣怡

##### 模块功能描述

**需要实现或修改的函数和调度类**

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

**功能说明**

SJF 和 SRTF 共用一条就绪队列。T3 观察同时到达时选择顺序对周转的影响，T4 观察短任务中途到达时能否抢占。为排除 fork 和登记耗时，所有子进程先等待同一启动时刻，随后由时钟按到达偏移唤醒。

##### 最终提示词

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

##### 实现迭代过程

**第一轮：对齐现有接口。** 组内已有 SCHED 切换、公共链表和设置预计时长的系统调用。复用这些机制，保留默认 Stride，新增 254 号登记调用。将登记和阻塞放入同一临界区，避免最后一个子进程在其他任务启动前抢先计算。

**第二轮：核对抢占与计时。** 首轮 T4 的轨迹中，子任务退出还会唤醒父进程。若直接把所有切换计为抢占，会把正常回收过程也算进去。逐条核对前后 PID，分别统计全部实际切换和子任务间直接切换，再用周转时间等于等待时间加 CPU 时间校验计算型任务的记录。

**最终结果。** 五种用例与策略组合各运行五轮，共得到 65 条任务记录。所有轮次均通过进程退出和内存检查。

##### 调度规则与登记时序

SJF 每次选择 burst_time 最小的就绪进程。SRTF 使用 remaining_time，在 wakeup_proc 把任务加入队列后检查 should_preempt，只有新任务严格更短才请求抢占。两者均复用公共链表，扫描时遇到相同值保留先入队者，空队列返回 NULL。选择成本 O(n)，摘链和队尾插入 O(1)。未设置预计时长的普通任务按 1 tick 处理。已有 setburst 同时初始化剩余时间。每次时钟只扣减当前任务一次，预计时间减到零也必须等程序自行退出。

用户程序通过 254 号系统调用传递编号、总数、到达偏移、预计时长和优先级。单核关中断保护登记和可中断睡眠，最后一个子进程也阻塞。在全员登记后的下一 tick 建立统一零点。时钟先结算当前任务，再按编号唤醒到期进程，因此长任务无需主动让出 CPU。首次就绪前的等待不进入统计。父进程退出、子进程异常退出或登记冲突时清理登记并唤醒等待者。当前只支持一组、最多 32 个任务，CASE=0 禁用登记。

原分工设想的通用测试和输出接口在基线尚未提供。为兼容现有独立用户程序，本次新增 schedtest 作为 T3/T4 入口，在 sched_jobs.c 输出 JOB、SW 和 SUMMARY 记录。CASE=3 和 4 均测至任务全部完成。

##### 测试用例与测量方法

三个任务按编号记作 A、B、C，优先级统一为 1。每个工作单位执行 600 万次 volatile 无符号累加，工作单位数等于预计 tick 数。切换策略时保持工作量不变。预跑 T4 的 A 实测 29 tick，B 实测 3 tick。每种组合独立启动 QEMU 五次。周转为完成减到达，响应为首次调入减到达。所有 65 条任务记录都满足周转等于等待加 CPU 时间。每次真实切换记录前后 PID，从统一起点统计至最后一个子任务退出，包含 idle 首次调入和父进程唤醒。

##### T3 同时到达

A、B、C 预计分别需要 30、5、15 tick，全部在第 0 tick 就绪。每次对三个周转时间取均值，再对五轮等权平均。

| 策略 | 五轮完成顺序 | 平均周转（tick） | 各轮均值范围 |
| --- | --- | ---: | ---: |
| FIFO | A → B → C | 35.53 | 35.00～36.33 |
| SJF | B → C → A | 22.87 | 22.67～23.33 |
| SRTF | B → C → A | 22.87 | 22.67～23.33 |

五轮平均周转时间明细（tick）

| 策略 | 第一轮 | 第二轮 | 第三轮 | 第四轮 | 第五轮 |
| --- | ---: | ---: | ---: | ---: | ---: |
| FIFO | 36.33 | 35.67 | 35.00 | 35.33 | 35.33 |
| SJF | 22.67 | 22.67 | 23.33 | 23.00 | 22.67 |
| SRTF | 23.00 | 22.67 | 22.67 | 23.33 | 22.67 |

短任务先执行后，平均周转较 FIFO 减少约 35.6%。同时到达且没有后续短任务插入，SRTF 没有额外的抢占机会。第一轮 FIFO 实测完成时刻为 28、33、48，说明实际计算量与预估时长存在误差。

##### T4 延迟到达

A 在第 0 tick 到达，估计 30 tick。B 在第 5 tick 到达，估计 4 tick。五轮中两种策略的响应和切换次数各自稳定。

| 策略 | B 响应（tick） | 实际切换 | 子任务直接切换 | 平均总历时（tick） |
| --- | ---: | ---: | ---: | ---: |
| SJF | 23 | 3 | 0 | 31.6 |
| SRTF | 0 | 4 | 1 | 31.8 |

第一轮的调度时间线（单位为 tick，同一时刻的父进程切换在下文说明）

```text
SJF    0 ────────── A ────────── 28 ─ B ─ 32
SRTF   0 ─ A ─ 5 ─ B ─ 8 ─────── A ────── 32
```

首轮 SJF 中 A 在第 28 tick 结束，先唤醒父进程，父进程再次阻塞后 B 才运行。SRTF 在第 5 tick 从 A 直接切到 B，第 8 tick B 退出，经父进程返回 A，第 32 tick A 结束。响应 0 表示同一 tick 内开始执行。增加的一次切换可由轨迹直接验证，0.2 tick 的历时差受时钟粒度、模拟器负载及串口输出影响，无法单独量化一次抢占耗时。

SJF 适合可预估的批处理任务，SRTF 适合短任务错峰到达且要求快速响应的场景。长任务可能因短任务持续进入而饥饿。低估服务时间会让剩余值提前归零，后来的任务可能无法抢占。工程上可考虑动态更新估计和等待老化。

##### 回归与交叉复核

默认 Stride 下原评分脚本得到 60/60。首次评分提示无 QEMU 输出，单独运行 GDB 发现远端寄存器包解析失败。指定 gdb-multiarch 加载 bin/kernel 后恢复。未修改评分文件。额外测试覆盖非法编号、超容量、零时长与优先级、重复编号、kill 阻塞进程以及连续登记两组，均通过并完成内存检查。

复跑成员三的 sched_preempt_cmp，低优先级进程先执行并创建高优先级任务。高优任务的首次响应在非抢占式下为 420 ms，在抢占式下为 20 ms，支持抢占有利于高优任务响应的结论。两种策略各复跑一次，数值与组员历史记录存在波动。该程序使用毫秒，不能与 T4 的 tick 直接相比。

##### 复现方法

在 Lab 6 的代码目录执行下列命令。每次切换编译配置前清理旧目标。每条命令对应一个组合，启动后运行至内存检查通过，最终由 `initproc exit.` 触发关机路径自动退出；如需提前终止，可按 Ctrl+A 再按 X。每种组合重复五次。

```bash
make clean && make SCHED=fifo CASE=3 build-schedtest && make qemu
make clean && make SCHED=sjf CASE=3 build-schedtest && make qemu
make clean && make SCHED=srtf CASE=3 build-schedtest && make qemu
make clean && make SCHED=sjf CASE=4 build-schedtest && make qemu
make clean && make SCHED=srtf CASE=4 build-schedtest && make qemu
```

JOB 依次记录策略、用例、任务编号、PID、优先级、预计时长、到达、首次调入、完成、等待及 CPU 时间。SW 的三列为相对时刻、原 PID 和新 PID。SUMMARY 记录总历时与实际切换次数。

---

#### 6. Challenge 1 评价指标与多算法结果总结

##### 评价指标定义与作用

为了把 Challenge 1 实现的 6 种扩展调度算法（FIFO、HRRN、SJF、SRTF、非抢占式静态优先级 `PRIO_NP`、抢占式静态优先级 `PRIO_P`）和基础模块的 RR、Stride 放到同一套标准下比较，我们主要从**时间延迟、系统效率和调度公平性**三个方面选取了以下评价指标：

| 指标类别 | 指标名称 | 计算方式 / 含义 | 主要反映的问题 |
| --- | --- | --- | --- |
| **时间延迟类** | 响应时间（RT / ART） | $RT = T_{\text{first\_run}} - T_{\text{arrive}}$，ART 为全任务均值 | 任务到达后多久第一次获得 CPU，直接体现交互灵敏度与抢占响应速度 |
| **时间延迟类** | 等待时间（WT / AWT） | $WT = \max(0, TT - T_{\text{burst}})$（非抢占时与首响一致），AWT 为均值 | 任务在就绪队列里纯排队消耗的时间，衡量排队阻塞程度 |
| **时间延迟类** | 周转时间（TT / ATT） | $TT = T_{\text{finish}} - T_{\text{arrive}}$，ATT 为均值 | 任务从提交到完成的总耗时，反映系统处理整批任务的整体效率 |
| **时间延迟类** | 带权周转时间（WTT / AWTT） | $WTT = TT / T_{\text{burst}}$，AWTT 为均值 | 将周转时间按任务自身计算量归一化，专门衡量短任务被长任务拖累的相对惩罚（例如同样多等 300ms，对 100ms 短任务是 4.0 倍惩罚，对 800ms 长任务仅 1.38 倍） |
| **系统效率类** | 吞吐量与总历时 | $\text{Throughput} = N / T_{\text{total}}$（单位 `tasks/s`） | 单位时间内完成的任务数及整批负载跑完所需的总时间 |
| **系统效率类** | 上下文切换次数 | 统计总调度切换次数及子任务间直接切换次数 | 量化时间片轮转和抢占引入的额外切换开销 |
| **行为与公平类** | 完成顺序、优先级保障与饥饿风险 | 对比实际完成链、高低优/长短作业分组指标差 | 检验排序正确性（如降序与同优 FIFO）、关键/短任务是否优先，以及低优/长任务是否会长期拿不到 CPU（饥饿） |

##### 各测试场景核心实测结果汇总

| 测试场景 | 对比算法 | 关键实测数据 | 主要结论 |
| --- | --- | --- | --- |
| T1 / T2（`user/sched_test.c`） | FIFO、RR、SJF、HRRN | T1 同时到达：RR 平均等待最低（`82.5 ms`），SJF 平均周转最优（`250.0 ms`），FIFO / HRRN 分别为 `372.5 / 390.0 ms`；T2 错峰到达：SJF 与 HRRN 将平均等待从 FIFO 的 `422.5 ms` 分别降到 `210.0 / 217.5 ms`、平均周转从 `532.5 ms` 降到 `320.0 / 342.5 ms` | FIFO 在长作业先到时护航效应明显；SJF 周转最优，HRRN 在等待时间积累后同样优先短作业并通过等待老化避免长作业饿死 |
| T3 / T4（`user/schedtest.c`） | FIFO、SJF、SRTF | T3 同时到达：SJF / SRTF 平均周转均为 `22.87 tick`，比 FIFO（`35.53 tick`）降低约 35.6%；T4 延迟到达：短任务 B 响应从 SJF 的 `23 tick` 降到 SRTF 的 `0 tick`，增加 1 次子任务直接切换 | 短作业优先能明显压低平均周转；错峰到达时 SRTF 支持新到短任务立即抢占，但依赖预计服务时间，且持续来短任务时会饿死长作业 |
| 多优先级排序与长短混合（`sched_prio_order`、`sched_mixed`） | PRIO_NP、PRIO_P、Stride、RR | 等长排序：`PRIO_NP` / `PRIO_P` 严格按 `T1(5)→T3(5)→T4(3)→T0(2)→T5(2)→T2(1)` 完成（ATT `673~688 ms` < Stride `923 ms` < RR `1090 ms`）；混合负载：`PRIO_P` / `PRIO_NP` 周转最优（ATT `690 / 706 ms`，AWTT `1.69 / 1.74`），RR 短任务被拉长（AWTT `3.21`） | 有序双向链表同时保证了严格优先级降序和同优先级 FIFO；高优偏短负载下静态优先级周转表现最好，RR 则用较高的周转时间换取低响应时间（ART `100~125 ms`） |
| 错峰到达抢占对比（`sched_preempt_cmp`） | PRIO_NP、PRIO_P、RR、Stride | 高优短任务 `H` 的 `RT / WT / WTT`：`PRIO_P` 为 `10 ms / 0 ms / 1.00`，RR 为 `50 ms / 90 ms / 1.90`，Stride 为 `100 ms / 90 ms / 1.90`，`PRIO_NP` 为 `430 ms / 430 ms / 5.30` | 错峰到达直接拉开非抢占和抢占的差距，`PRIO_P` 在下一个时钟节拍立即抢占低优长任务，显著缩短高优任务响应延迟 |
| 低优先级饥饿测试（`sched_starve`） | PRIO_NP、PRIO_P、Stride、RR | 低优 `Task0` 首次响应：`PRIO_NP` 为 `710 ms`、`PRIO_P` 为 `740 ms`（需等全部高优任务跑完）；Stride 和 RR 均为 `0 ms`，且 Stride 下高优组仍全部先于 `Task0` 完成 | 静态优先级不论是否抢占都存在低优饥饿问题；Stride 在避免饥饿的同时仍能按优先级权重推进任务 |

##### 各类调度算法优缺点差异与适用范围

| 调度算法 | 调度策略特点 | 主要优点 | 主要缺点 | 适用场景 |
| --- | --- | --- | --- | --- |
| **FIFO（先来先服务）** | 非抢占，按到达顺序入队出队 | 实现最简单、几乎无额外切换开销、按到达顺序公平且不会饥饿 | 护航效应严重，长作业先到会阻塞后续所有短作业，响应时间和平均周转都较差，无法区分任务重要度 | 作业运行时间相近、对交互响应无要求的简单批处理队列 |
| **RR（时间片轮转）** | 抢占，按固定时间片轮流运行 | 所有任务都能快速拿到首次 CPU（ART 很低）、绝对公平、不存在饥饿 | 不区分优先级和作业长短；并发切分时间片会拖慢短任务完成时间（ATT/AWTT 偏高），时间片过小会带来明显切换开销 | 通用分时交互系统、多用户终端和桌面环境 |
| **Stride Scheduling** | 抢占，按步长反比于优先级选最小 `stride` | 按优先级比例确定性分配 CPU，高优任务先完成且低优任务持续推进不饥饿；斜堆实现查找开销低（$O(1)$ 取最小、均摊 $O(\log n)$ 维护） | 相比串行优先算法存在时间片切换开销，平均周转时间高于 SJF / 静态优先级；高优任务中途到达时响应速度慢于抢占式优先级 | 多租户服务器、需要按权重公平分配算力并防止饥饿的场景 |
| **SJF（短作业优先）** | 非抢占，选预计服务时间最短的作业 | 任务同时到达时平均等待和平均周转理论最优（T3 比 FIFO 降 35.6%），且无中途抢占切换开销 | 需要提前估计服务时间，估算偏差会影响调度；非抢占导致运行中途新来短作业仍需干等（T4 等 23 tick）；短作业持续到达会饿死长作业 | 作业耗时已知或较易预估的离线批处理计算 |
| **SRTF（最短剩余时间优先）** | 抢占，选剩余运行时间最短的作业 | 兼顾极低的平均周转和对新到短任务的即时响应（T4 响应降到 0 tick） | 依赖剩余时间估计，低估会导致剩余时间提前归零而失去抢占效果；切换次数多于 SJF，长作业饥饿风险更高 | 可估计执行时间且对短作业响应速度要求高的计算场景 |
| **HRRN（最高响应比优先）** | 非抢占，按 $R = 1 + W/S$ 选最大者 | 同时考虑服务时间和等待时间，既照顾短作业又靠等待老化避免长作业无限饥饿（T2 相比 FIFO 明显降低等待与周转） | 仍需预计服务时间；非抢占无法打断正在运行的长作业，全体同时到达时初始响应比都为 1 会先按序执行队首任务；每次选择需扫描队列 $O(n)$ | 可估计运行时间、希望在短作业效率与长作业公平间折中的批处理系统 |
| **非抢占式静态优先级（`PRIO_NP`）** | 非抢占，按优先级降序维护有序链表 | 高优先级严格先运行，有序链表保证同优先级 FIFO；单个任务连续执行不被时间片打断，无多余切换开销，高优偏短负载下 ATT/AWTT 很低 | 存在明显的低优先级饥饿风险（`sched_starve` 中 `Task0` 需等 710 ms）；高优任务中途到达时不能抢占当前低优任务（`sched_preempt_cmp` 中 `H` 需等 430 ms） | 任务重要度分明、执行过程不宜被打断的分级批处理或后台任务队列 |
| **抢占式静态优先级（`PRIO_P`）** | 抢占，高优入队或时钟节拍触发立即切换 | 优先级保障最强，新到达的高优任务可立即抢占当前低优任务（`sched_preempt_cmp` 中 `H` 响应压到 10 ms、WTT 降到 1.00） | 与 `PRIO_NP` 一样存在低优先级饥饿问题（`Task0` 需等 740 ms）；存在抢占切换开销，工程中还可能遇到优先级反转，通常需配合老化或优先级继承机制 | 实时控制、紧急告警处理等对高优先级响应延迟敏感的系统 |

##### 综合对比结论

1. **指标之间存在天然取舍**：没有哪一种算法能在所有指标上同时做到最好——追求平均周转最低倾向 SJF / SRTF，追求全任务低响应与公平倾向 RR，追求高优极低延迟倾向 `PRIO_P`，追求按权重公平且无饥饿倾向 Stride，非抢占下想兼顾短作业效率与防饥饿则倾向 HRRN。
2. **到达模式决定了抢占能否体现优势**：全部任务同时到达时，`SJF` 与 `SRTF`、`PRIO_NP` 与 `PRIO_P` 的执行序列基本相同；只有在错峰到达（长/低优任务运行中途新来短/高优任务）的场景下，`SRTF` 和 `PRIO_P` 的抢占优势才会明显拉开差距。
3. **时间片切分以周转和切换开销换取响应与公平**：RR 和 Stride 通过时间片轮转大幅降低了平均响应时间并消除了饥饿，但并发轮转会拉长单任务完成时间，使 ATT 和 AWTT 高于串行优先类算法，同时增加上下文切换次数。
4. **数据结构选择直接服务于调度语义**：Stride 用斜堆把选最小 `stride` 的开销降到 $O(1)$；静态优先级则用按优先级降序维护的有序双向链表，避免斜堆合并交换子树带来的不稳定性，从而保证同优先级任务严格按 FIFO 顺序执行。

---

## 五、测试与验证

### 编译与运行方式

合并基础模块（调度框架、RR、Stride）及 Challenge 1 全部扩展算法后，在 `lab6/code` 目录下通过统一的 `SCHED=` 编译参数切换调度类（默认 `SCHED=stride`，切换前先执行 `make clean` 避免复用旧目标文件）：

```bash
# 1. 基础模块验证与评分（默认 Stride，覆盖模块一/二/三）
make clean && make build-priority && make qemu
make grade
# 如果本机 GDB 出现 RISC-V 寄存器包解析异常，改用：
# make grade GDB="gdb-multiarch bin/kernel"

# 2. Challenge 1：FIFO / RR / SJF / HRRN（成员一，T1/T2；user/sched_test.c）
make clean && make SCHED=fifo build-sched_test && make qemu
make clean && make SCHED=rr build-sched_test && make qemu
make clean && make SCHED=sjf build-sched_test && make qemu
make clean && make SCHED=hrrn build-sched_test && make qemu

# 3. Challenge 1：SJF / SRTF（成员二，T3/T4；user/schedtest.c）
make clean && make SCHED=sjf CASE=3 build-schedtest && make qemu
make clean && make SCHED=srtf CASE=4 build-schedtest && make qemu

# 4. Challenge 1：非抢占 / 抢占静态优先级（成员三，4 组定量用例）
make clean && make SCHED=priority build-sched_prio_order && make qemu
make clean && make SCHED=priority build-sched_preempt_cmp && make qemu
make clean && make SCHED=priority_preempt build-sched_preempt_cmp && make qemu
```

（其余组合如 `CASE=3/4` 下的 `fifo`/`sjf`/`srtf` 以及 `sched_mixed`/`sched_starve` 均按相同方式切换运行。）联调后在 `kern/trap/trap.c` 的时钟中断分支中注释了 `print_ticks()` 调用以保持串口输出整洁，并在 `kern/process/proc.c` 中恢复 `init_main()` 返回 `0` 触发 `do_exit()` 的 `initproc exit.` 退出流程；`panic` 路径会调用 `sbi_shutdown()`，使各测试运行结束后自动退出 QEMU 且不影响默认 `make grade`（本环境实测 `make grade` 为 60/60）。

### 运行结果

#### 1. 基础模块整体评分（`make grade`）

在默认 `SCHED=stride` 下运行官方评分脚本，联合验证调度框架（模块一）、RR 调度器（模块二）与 Stride 调度器（模块三）：

![make grade 测试通过结果](./images/make_grade.png)

```text
lab6 injection complete
priority:                (3.0s)
  -check result:                               -RR Scheduler:                             OK
  -Stride Scheduler:                         OK
OK
  -check output:                             OK
Total Score: 60/60
```

#### 2. 默认调度器运行演示（Stride 运行 `priority`）

运行 `make clean && make build-priority && make qemu`：

![Stride 调度器运行 priority 结果](./images/stride.png)

```text
sched class: stride_scheduler
++ setup timer interrupts
kernel_execve: pid = 2, name = "priority".
set priority to 6
main: fork ok,now need to wait pids.
set priority to 5
set priority to 4
set priority to 3
set priority to 2
set priority to 1
child pid 7, acc 1648000, time 2010
child pid 6, acc 1376000, time 2010
child pid 5, acc 1100000, time 2010
child pid 4, acc 824000, time 2010
child pid 3, acc 552000, time 2010
main: pid 3, acc 552000, time 2010
main: pid 4, acc 824000, time 2010
main: pid 5, acc 1100000, time 2010
main: pid 6, acc 1376000, time 2010
main: pid 7, acc 1648000, time 2010
main: wait pids over
sched result: 1 1 2 2 3
all user-mode processes have quit.
init check memory pass.
kernel panic at kern/process/proc.c:675:
    initproc exit.
```

5 个优先级为 1~5 的子进程累计执行次数之比约为 `1.00 : 1.49 : 1.99 : 2.49 : 2.99`，`sched result: 1 1 2 2 3` 与指导书示例一致，退出后通过内存检查并触发 `initproc exit.` 正常结束。

#### 3. Challenge 1 各扩展调度算法验证汇总

- **FIFO 与 HRRN（2412591-贺翰林，含 T1/T2 的 RR/SJF 对照）**：分别以 `SCHED=fifo`、`SCHED=rr`、`SCHED=sjf`、`SCHED=hrrn` 构建并运行 `user/sched_test.c`（T1/T2），启动日志正确显示 `FIFO_scheduler` / `RR_scheduler` / `SJF_scheduler` / `HRRN_scheduler`，均通过内存检查。T1 中 FIFO 按到达顺序 `J0→J1→J2→J3` 完成，平均等待 240.0 ms；RR 与 SJF 的平均等待分别降至 82.5 ms、115.0 ms；HRRN 因初始响应比相同而先运行 J0，平均等待 245.0 ms，略高于 FIFO。T2 中 SJF 与 HRRN 都优先执行短作业，平均等待分别为 210.0 ms、217.5 ms，显著低于 FIFO 的 422.5 ms；HRRN 通过等待时间老化保证 J0 最终获得 CPU（完整测试数据、步骤和截图见第四节 Challenge 1.1）。
- **SJF 与 SRTF（2414034-丁欣怡）**：分别以 `SCHED=sjf`、`SCHED=srtf` 构建并运行 `user/schedtest.c`（T3/T4，每种组合重复五轮），全部正常退出并通过内存检查（完整数据见第四节 Challenge 1.5）。其中 T4 第一轮 SRTF 短任务到达抢占的串口输出节选如下：

  ```text
  sched class: SRTF_scheduler
  SW,0,0,3
  SW,5,3,4
  JOB,srtf,4,2,4,1,4,5,5,8,0,3
  SW,8,4,2
  SW,8,2,3
  JOB,srtf,4,1,3,1,30,0,0,32,3,29
  SUMMARY,32,4
  all user-mode processes have quit.
  init check memory pass.
  ```

  第 5 tick 的 `SW` 记录表明 PID 3 将 CPU 交给 PID 4，任务 2 到达与首次调入均为 5，验证其首次响应为 0 tick。
- **非抢占式与抢占式静态优先级（2412604-刘泽民）**：分别以 `SCHED=priority`、`SCHED=priority_preempt` 运行 4 组定量测试（`sched_prio_order`、`sched_mixed`、`sched_preempt_cmp`、`sched_starve`），全部无警告编译、正常退出并通过内存检查。同批到达时严格按优先级降序且同优 FIFO；错峰到达场景中，抢占式将高优先级任务 `H` 的响应时间由 `430 ms` 降至 `10 ms`、综合 `AWTT` 由 `3.12` 降至 `1.06`（完整对比表格与实测截图见第四节 Challenge 1.4）。

---

## 六、实验总结与收获

### 对操作系统的理解

1. **本实验中重要的知识点，以及与对应的 OS 原理中知识点的含义、关系和差异**

   - **调度机制与调度策略分离（调度类框架）**
     - **含义与关系**：OS 原理中强调把“怎么切换进程”的通用机制和“选哪个进程运行”的调度策略分开；Lab 6 用 `struct sched_class` 的一组函数指针（`init`、`enqueue`、`dequeue`、`pick_next`、`proc_tick`）把 `schedule()`、`wakeup_proc()` 等框架代码和 RR、Stride 算法解耦。
     - **差异**：ucore 仅支持单核和一个全局 `run_queue`，同一时刻只能激活一个调度类；真实系统（如 Linux）通常同时维护多个调度类并按优先级逐级挑选任务，且每个 CPU 核心拥有独立的运行队列。

   - **比例份额调度（Stride Scheduling）**
     - **含义与关系**：OS 原理中介绍彩票调度和步进调度，通过按优先级反比设置步长，每次挑选累计步进最小的进程执行，从而在长期运行中按优先级比例分配 CPU 时间。Lab 6 模块三正是这一思想的实现。
     - **差异**：原理分析中通常把 `stride` 当作可以无限增长的数，但在 ucore 实际实现中 `lab6_stride` 是 32 位无符号整数，必须考虑回绕溢出（将 `BIG_STRIDE` 限制在 `0x7FFFFFFF` 并转成 `int32_t` 做差值比较）、整数除法截断、`lab6_priority == 0` 除零保护，同时用斜堆优先队列代替简单扫描来降低 `pick_next` 的时间复杂度。

   - **主动调度与被动调度（时间片与时钟中断）**
     - **含义与关系**：OS 原理将进程调度分为进程主动阻塞/让出 CPU 和时钟中断触发抢占两类；Lab 6 中内核线程不可抢占，依靠 `do_wait`、`do_exit`、`cpu_idle` 等主动调用 `schedule()`，用户进程则靠时钟中断调用 `sched_class_proc_tick()` 消耗 `time_slice` 并置 `need_resched = 1`，在返回用户态前完成抢占切换。
     - **差异**：ucore 的时钟节拍处理只做简单的时间片递减，不涉及真实操作系统中按实际纳秒运行时间记账（如 Linux CFS 的 `vruntime`）和高精度定时器管理。

2. **OS 原理中很重要、但在本实验中没有对应上的知识点**

   - **多核（SMP）调度与负载均衡**：`sched.h` 中虽然用注释预留了 `load_balance` 和 `get_proc`，但本实验只运行在单核环境，没有涉及多核每核运行队列（per-CPU runqueue）、核间任务迁移、缓存亲和性（CPU affinity）以及多核访问运行队列时的锁竞争。
   - **内核态抢占**：ucore 中的内核线程不能被强行抢占，只能主动让出 CPU；而现代通用或实时操作系统通常支持内核态抢占，以减少高优先级任务的响应延迟。
   - **多级反馈队列（MLFQ）与动态优先级调整**：本实验中进程的优先级由用户态程序通过 `lab6_set_priority` 静态设定，调度器不会根据进程是 I/O 密集型还是 CPU 密集型动态升降优先级，也没有防饥饿的老化机制和解决优先级反转的优先级继承协议。
   - **实时调度算法与分组调度**：例如最早截止时间优先（EDF）、速率单调调度（RMS）以及按用户或进程组分配 CPU 配额的组调度机制（如 Linux cgroups）。

### AI 协作开发的经验

1. **先读真实源码再写 `[RELY]` 非常关键**：比如这次在写模块三提示词前，我去读了 `libs/skew_heap.h` 才发现 `skew_heap_merge()` 里写死的是 `comp(a, b) == -1` 而不是 `< 0`。如果只凭印象写“返回负数表示小于”，AI 很可能会直接 `return diff;`，导致斜堆排序出错且很难一眼看出来。
2. **提示词要围绕真实系统语义来写，避免把多余假设塞进规格**：我写第一版模块三提示词时，在 `stride_init` 里多加了 `max_time_slice <= 0` 的兜底，也在 `stride_enqueue` 里把时间片范围写得过死，回头检查时发现这既不符合指导书原本的职责划分，还可能让 AI 加上不必要的断言。把规格收回到系统本身的真实行为后，生成的实现更简洁，也一次就过了检查。
3. **不能只看单个模块的生成结果，还要核对跨模块衔接**：模块三代码本身检查完没有问题，但我看 `kern/schedule/sched.c` 时顺带发现 `schedule()` 还是 Lab 4 的旧实现。让 AI 改完局部文件后，还是需要自己去核对整个调用链是否接通。
