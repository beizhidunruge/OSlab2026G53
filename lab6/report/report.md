# 操作系统实验报告

## 实验基本信息

| 项目 | 内容 |
|------|------|
| **实验名称** | Lab 6: 进程调度 |
| **小组成员** | 学号1-姓名1、学号2-姓名2、学号3-姓名3 |
| **完成日期** | 2026-12-20 |

### 小组分工

练习如何分工？

| 成员 | 负责的练习/模块 |
|------|----------------|
| 学号1-姓名1 | 基础模块一：调度框架更新与理解；Challenge 1：FIFO、HRRN |
| 学号2-姓名2 | 基础模块二：RR 时间片轮转；Challenge 1：SJF、SRTF |
| 学号3-姓名3 | 基础模块三：Stride 步进调度；Challenge 1：非抢占式优先级调度、抢占式优先级调度 |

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
| 2412604-刘泽民 | Claude Code（VS Code插件） | DeepSeek-V4.1-Flash | |
| 学号2-姓名2 | | | |
| 学号3-姓名3 | [填写使用的 AI 编程工具] | [填写使用的模型版本] |  |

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

**负责人：** 学号1-姓名1

（由成员一补充）

---

### 功能模块二：Round Robin 调度算法

**负责人：** 学号2-姓名2

（由成员二补充）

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

以下是经过修订后，最终用于生成该功能模块的完整提示词：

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
   - 提示词在 `BIG_STRIDE 约束`、`stride_enqueue`、`stride_pick_next` 和 `stride_proc_tick` 中分别给出调度规则：定义大常数 `BIG_STRIDE = 0x7FFFFFFF`，每次选择 `lab6_stride` 最小的进程并按 `BIG_STRIDE / lab6_priority` 累加步长；遇到 `lab6_priority == 0` 时步长取 `BIG_STRIDE` 避免除零；入队时保留进程已有 `lab6_stride` 并仅在 `time_slice` 无效或越界时重置为 `rq->max_time_slice`；时钟中断时递减 `time_slice` 并在归零或原本 `<= 0` 时置 `need_resched = 1`。
   - 对照 AI 在 `kern/schedule/default_sched_stride.c` 生成的结果：`#define BIG_STRIDE 0x7FFFFFFF`、优先级为 0 的分支判断、入队时间片判断、时钟节拍递减和置位逻辑全部准确落地，没有在入队时误清 `lab6_stride`，也没有在时间片未耗尽时误清 `need_resched`。

2. **运行队列数据结构的描述与验证**
   - 提示词在 `[RELY]` 中给出 `struct run_queue`、`struct proc_struct` 与 `libs/skew_heap.h` 的真实定义，并点明 `skew_heap_merge` 使用 `comp(a, b) == -1` 的约定；在 `[SPECIFICATION]` 中要求使用 `rq->lab6_run_pool` 作为斜堆头指针，入队调用 `skew_heap_insert`、出队调用 `skew_heap_remove`，同步维护 `proc->rq` 和 `rq->proc_num`，同时明确斜堆模式下不对 `proc->run_link` 做链表操作或断言。
   - 对照生成结果：`stride_init`、`stride_enqueue`、`stride_dequeue` 和 `stride_pick_next` 均正确维护了 `rq->lab6_run_pool`、`proc->rq` 和 `rq->proc_num`，`stride_dequeue` 先通过 `assert(proc->rq == rq && rq->proc_num > 0)` 校验再移除节点并置 `proc->rq = NULL`，且全程没有混用 `run_link`。

3. **stride 溢出处理的描述与验证**
   - 提示词依据 $\text{STRIDE}_{\max} - \text{STRIDE}_{\min} \le \text{PASS}_{\max} \le \text{BIG\_STRIDE}$，限定 `BIG_STRIDE` 为 `0x7FFFFFFF`，并在 `proc_stride_comp_f` 中规定将无符号 32 位差值以 `int32_t` 解释后严格返回 `1`、`0`、`-1`，禁止直接返回差值。
   - 对照生成结果：AI 生成了 `int32_t diff = (int32_t)(p->lab6_stride - q->lab6_stride);` 并按 `diff > 0`、`diff == 0`、`else` 分别返回 `1`、`0`、`-1`，既正确处理了 32 位无符号回绕溢出，也满足了 `skew_heap_merge` 对 `-1` 返回值的严格要求。

4. **调度框架接口的描述与验证**
   - 提示词在 `[GUARANTEE]` 中给出 6 个 `static` 函数和全局 `stride_sched_class` 的精确签名，以及 `sched_init()` 的切换要求；在规格中进一步界定接口边界：`stride_pick_next` 空队列返回 `NULL` 且不负责出队，`stride_proc_tick` 不修改运行队列也不断言 `proc->rq`，`stride_sched_class.name` 必须为 `"stride_scheduler"`。
   - 对照生成结果：`default_sched_stride.c` 保留了原有的 `#include` 与 `//lab6 function3 YOUR CODE` 标记，五个接口函数与全局 `stride_sched_class` 完全匹配框架要求；`sched.c` 仅改动了 `sched_init()` 中绑定 `sched_class = &stride_sched_class;` 的一行，没有误改其他函数。

#### 实现迭代过程

本模块在提示词完善与代码生成阶段共经历了 2 次调整，过程如下：

---

##### 第一次迭代：精简提示词中的冗余与潜在断言隐患

**遇到的问题：**
- 问题1：初版提示词在 `stride_init` 中额外写了“当 `rq->max_time_slice <= 0` 时设为 `MAX_TIME_SLICE`”的分支，但 `sched_init()` 在调用 `init` 之前已经设置了 `rq->max_time_slice = MAX_TIME_SLICE`，指导书的 `init` 规格也不包含这一步，属于多余逻辑。
- 问题2：初版 `stride_enqueue` 后置条件写了“`proc->time_slice` 处于有效范围 `(0, rq->max_time_slice]` 内”，如果 AI 据此在末尾加上 `assert(proc->time_slice > 0)`，当 `rq->max_time_slice` 未预先配置为正数时会触发断言失败。
- 问题3：初版对不检查 `proc->run_link` 的原因说明偏测试视角，不够贴合系统本身的架构语义。

**问题解决策略：**
- 针对问题1：删去 `stride_init` 的多余分支，只保留初始化 `run_list`、`lab6_run_pool = NULL` 和 `proc_num = 0`。
- 针对问题2：将 `stride_enqueue` 的时间片后置条件改为“按运行队列的 `rq->max_time_slice` 完成调整（剩余时间片无效或超过上限时重置为 `rq->max_time_slice`，否则保持原值）”。
- 针对问题3：改为直接说明“采用斜堆组织运行队列时，不对 `proc->run_link` 执行链表操作或断言”。

---

##### 第二次迭代：生成代码与静态审查

使用修订后的提示词让 AI 直接修改项目文件，没有在模块三本身遇到编译或逻辑 bug。

**最终结果：**
- ✅ `kern/schedule/default_sched_stride.c` 一次生成完成，单独编译 `obj/kern/schedule/default_sched_stride.o` 通过。
- ✅ 逐函数核对 `proc_stride_comp_f`、`stride_init`、`stride_enqueue`、`stride_dequeue`、`stride_pick_next`、`stride_proc_tick` 与 `stride_sched_class`，均符合规格与指导书要求。
- ⏳ 联调检查中发现当前工作区的 `kern/schedule/sched.c` 里 `schedule()` 仍是 Lab 4 直接扫描 `proc_list` 的旧版本（尚未改为调用 `sched_class_enqueue / sched_class_pick_next / sched_class_dequeue`），且模块一和模块二尚未合并，完整的 `make qemu` 与 `make grade` 验证待组内合入后执行。

**关键改进点总结：**
1. 在 `[RELY]` 中显式写出了 `libs/skew_heap.h` 中 `comp(a, b) == -1` 的判断方式，提前避免了比较函数直接返回差值导致斜堆失序的问题。
2. 在 `[SPECIFICATION]` 中把 `stride_enqueue` 不重置 `lab6_stride`、`stride_pick_next` 不出队、`stride_proc_tick` 不检查 `proc->rq` 这些跨函数边界说清楚，保证生成的模块能一次通过静态核查。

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

### Challenge 1：非抢占式与抢占式静态优先级调度

**负责人：** 学号3-姓名3

（待后续 Challenge 1 完成后补充）

---

## 五、测试与验证

### 模块三单文件编译检查

在完成 `kern/schedule/default_sched_stride.c` 编写及 `sched_init()` 切换后，已确认 `obj/kern/schedule/default_sched_stride.o` 编译生成，无语法错误和警告。

### 联调运行与 `make grade` 验证

（待成员一完成模块一的 `alloc_proc()`、`interrupt_handler()` 以及 `sched.c` 中 Lab 6 版本的 `schedule()`，成员二完成模块二的 `default_sched.c` 合并后，运行 `make qemu` 观察 `user/priority.c` 输出并运行 `make grade`，在此处补充运行输出与截图。）

**测试截图：**

![make qemu 运行 priority 测试结果](./images/stride_priority_result.png)

![make grade 测试通过结果](./images/lab6_grade_result.png)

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

1. **先读真实源码再写 `[RELY]` 非常关键**：比如这次去读了 `libs/skew_heap.h` 才发现 `skew_heap_merge()` 里写死的是 `comp(a, b) == -1` 而不是 `< 0`。如果只凭印象写“返回负数表示小于”，AI 很可能会直接 `return diff;`，导致斜堆排序出错且很难一眼看出来。
2. **提示词要围绕真实系统语义来写，避免把多余假设塞进规格**：第一次起草提示词时在 `stride_init` 里多加了 `max_time_slice <= 0` 的兜底，也在 `stride_enqueue` 里把时间片范围写得过死，复核时发现这既不符合指导书原本的职责划分，还可能诱发 AI 加上不必要的断言。把规格收回到系统本身的真实行为后，生成的实现更简洁，也一次通过了核查。
3. **不能只看单个模块的生成结果，还要核对跨模块衔接**：模块三代码本身检查完没有问题，但在查看 `kern/schedule/sched.c` 时顺带发现 `schedule()` 还是 Lab 4 的旧实现。让 AI 改完局部文件后，还是需要人去核对整个调用链是否接通。
