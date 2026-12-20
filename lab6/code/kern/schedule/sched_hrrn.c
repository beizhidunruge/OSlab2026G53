#include <defs.h>
#include <list.h>
#include <proc.h>
#include <assert.h>
#include <sched.h>
#include <default_sched.h>
#include <sched_common.h>
#include <clock.h>

static void
hrrn_init(struct run_queue *rq)
{
    sched_list_init(rq);
}

static void
hrrn_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    sched_list_enqueue(rq, proc);
}

static void
hrrn_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    sched_list_dequeue(rq, proc);
}

static struct proc_struct *
hrrn_pick_next(struct run_queue *rq)
{
    if (list_empty(&(rq->run_list))) {
        return NULL;
    }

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
            uint64_t wp = now >= p->enqueue_time
                              ? (uint64_t)(now - p->enqueue_time) : 0;
            uint64_t wb = now >= best->enqueue_time
                              ? (uint64_t)(now - best->enqueue_time) : 0;

            // Compare (wp + bp) / bp > (wb + bb) / bb without floating point.
            if ((wp + bp) * bb > (wb + bb) * bp) {
                best = p;
            }
        }
        le = list_next(le);
    }

    return best;
}

static void
hrrn_proc_tick(struct run_queue *rq, struct proc_struct *proc)
{
    (void)rq;
    (void)proc;
}

struct sched_class hrrn_sched_class = {
    .name = "HRRN_scheduler",
    .init = hrrn_init,
    .enqueue = hrrn_enqueue,
    .dequeue = hrrn_dequeue,
    .pick_next = hrrn_pick_next,
    .proc_tick = hrrn_proc_tick,
};
