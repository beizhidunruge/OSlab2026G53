#include <defs.h>
#include <list.h>
#include <proc.h>
#include <assert.h>
#include <sched.h>
#include <default_sched.h>
#include <sched_common.h>

static void
fifo_init(struct run_queue *rq)
{
    sched_list_init(rq);
}

static void
fifo_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    sched_list_enqueue(rq, proc);
}

static void
fifo_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    sched_list_dequeue(rq, proc);
}

static struct proc_struct *
fifo_pick_next(struct run_queue *rq)
{
    if (list_empty(&(rq->run_list))) {
        return NULL;
    }
    return le2proc(list_next(&(rq->run_list)), run_link);
}

static void
fifo_proc_tick(struct run_queue *rq, struct proc_struct *proc)
{
    (void)rq;
    (void)proc;
}

struct sched_class fifo_sched_class = {
    .name = "FIFO_scheduler",
    .init = fifo_init,
    .enqueue = fifo_enqueue,
    .dequeue = fifo_dequeue,
    .pick_next = fifo_pick_next,
    .proc_tick = fifo_proc_tick,
};
