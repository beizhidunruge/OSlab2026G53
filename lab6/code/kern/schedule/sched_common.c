#include <defs.h>
#include <list.h>
#include <proc.h>
#include <sched.h>
#include <assert.h>
#include <clock.h>
#include <sched_common.h>

void
sched_list_init(struct run_queue *rq)
{
    list_init(&(rq->run_list));
    rq->proc_num = 0;
}

void
sched_list_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    if (proc == idleproc) {
        return;
    }
    assert(proc->rq == NULL && list_empty(&(proc->run_link)));
    proc->rq = rq;
    proc->enqueue_time = ticks;
    list_add_before(&(rq->run_list), &(proc->run_link));
    rq->proc_num++;
}

void
sched_list_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(proc->rq == rq && !list_empty(&(proc->run_link)));
    assert(rq->proc_num > 0);
    list_del_init(&(proc->run_link));
    proc->rq = NULL;
    rq->proc_num--;
}
