#include <defs.h>
#include <list.h>
#include <proc.h>
#include <assert.h>
#include <default_sched.h>

static void
priority_p_init(struct run_queue *rq)
{
    list_init(&(rq->run_list));
    rq->lab6_run_pool = NULL;
    rq->proc_num = 0;
}

static void
priority_p_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    list_entry_t *head = &(rq->run_list);
    list_entry_t *le = list_next(head);

    // keep the queue sorted by descending priority; equal priorities stay FIFO
    while (le != head)
    {
        struct proc_struct *p = le2proc(le, run_link);
        if (p->lab6_priority < proc->lab6_priority)
        {
            break;
        }
        le = list_next(le);
    }
    list_add_before(le, &(proc->run_link));

    proc->rq = rq;
    rq->proc_num++;
    if (proc->time_slice <= 0 || proc->time_slice > rq->max_time_slice)
    {
        proc->time_slice = rq->max_time_slice;
    }

    // preempt the current process if the new one has higher priority
    if (current != NULL && proc != current && current != idleproc &&
        proc->lab6_priority > current->lab6_priority)
    {
        current->need_resched = 1;
    }
}

static void
priority_p_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(!list_empty(&(proc->run_link)) && proc->rq == rq && rq->proc_num > 0);
    list_del_init(&(proc->run_link));
    rq->proc_num--;
    proc->rq = NULL;
}

static struct proc_struct *
priority_p_pick_next(struct run_queue *rq)
{
    if (list_empty(&(rq->run_list)))
    {
        return NULL;
    }
    return le2proc(list_next(&(rq->run_list)), run_link);
}

static void
priority_p_proc_tick(struct run_queue *rq, struct proc_struct *proc)
{
    // preempt if a higher priority process is waiting at the queue head
    if (!list_empty(&(rq->run_list)))
    {
        struct proc_struct *head = le2proc(list_next(&(rq->run_list)), run_link);
        if (head->lab6_priority > proc->lab6_priority)
        {
            proc->need_resched = 1;
        }
    }
}

struct sched_class priority_p_sched_class = {
    .name = "priority_p_scheduler",
    .init = priority_p_init,
    .enqueue = priority_p_enqueue,
    .dequeue = priority_p_dequeue,
    .pick_next = priority_p_pick_next,
    .proc_tick = priority_p_proc_tick,
};
