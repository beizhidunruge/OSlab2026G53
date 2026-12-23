#include <list.h>
#include <sync.h>
#include <proc.h>
#include <sched_jobs.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <default_sched.h>

#ifndef LAB6_SCHED
#define LAB6_SCHED stride
#endif
#define LAB6_SCHED_STR_HELPER(x) #x
#define LAB6_SCHED_STR(x) LAB6_SCHED_STR_HELPER(x)

// the list of timer
static list_entry_t timer_list;

static struct sched_class *sched_class;

static struct run_queue *rq;

static inline void
sched_class_enqueue(struct proc_struct *proc)
{
    if (proc != idleproc)
    {
        sched_class->enqueue(rq, proc);
    }
}

static inline void
sched_class_dequeue(struct proc_struct *proc)
{
    sched_class->dequeue(rq, proc);
}

static inline struct proc_struct *
sched_class_pick_next(void)
{
    return sched_class->pick_next(rq);
}

void sched_class_proc_tick(struct proc_struct *proc)
{
    if (proc != idleproc)
    {
        sched_class->proc_tick(rq, proc);
    }
    else
    {
        proc->need_resched = 1;
    }
}

static struct run_queue __rq;

void sched_init(void)
{
    list_init(&timer_list);

    const char *sched_name = LAB6_SCHED_STR(LAB6_SCHED);
    if (strcmp(sched_name, "sjf") == 0) {
        sched_class = &sjf_sched_class;
    } else if (strcmp(sched_name, "srtf") == 0) {
        sched_class = &srtf_sched_class;
    } else if (strcmp(sched_name, "fifo") == 0) {
        sched_class = &fifo_sched_class;
    } else if (strcmp(sched_name, "hrrn") == 0) {
        sched_class = &hrrn_sched_class;
    } else if (strcmp(sched_name, "priority") == 0) {
        sched_class = &priority_np_sched_class;
    } else if (strcmp(sched_name, "priority_preempt") == 0) {
        sched_class = &priority_p_sched_class;
    } else if (strcmp(sched_name, "rr") == 0) {
        sched_class = &default_sched_class;
    } else if (strcmp(sched_name, "stride") == 0) {
        sched_class = &stride_sched_class;
    } else {
        panic("unknown scheduler class: %s\n", sched_name);
    }

    rq = &__rq;
    rq->max_time_slice = MAX_TIME_SLICE;
    sched_class->init(rq);

    cprintf("sched class: %s\n", sched_class->name);
}

void wakeup_proc(struct proc_struct *proc)
{
    assert(proc->state != PROC_ZOMBIE);
    bool intr_flag;
    local_intr_save(intr_flag);
    {
        if (proc->state != PROC_RUNNABLE)
        {
            proc->state = PROC_RUNNABLE;
            proc->wait_state = 0;
            if (proc != current)
            {
                sched_class_enqueue(proc);
                if (current == idleproc || (sched_class->should_preempt &&
                    sched_class->should_preempt(current, proc))) {
                    current->need_resched = 1;
                }
            }
        }
        else
        {
            warn("wakeup runnable process.\n");
        }
    }
    local_intr_restore(intr_flag);
}

//lab4 请补充你在lab4中的代码
//LAB4 function3 2412591

// schedule - 选择下一个可运行进程并切换到它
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
            sched_job_switch(current, next);
            proc_run(next);
        }
    }
    local_intr_restore(intr_flag);
}
