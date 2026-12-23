#include <sched_common.h>
#include <default_sched.h>

static uint32_t estimate(const struct proc_struct *p)
{
    return p->burst_time ? p->burst_time : 1;
}

static struct proc_struct *pick_next(struct run_queue *rq)
{
    struct proc_struct *best = NULL;
    list_entry_t *head = &rq->run_list;
    for (list_entry_t *le = list_next(head); le != head; le = list_next(le)) {
        struct proc_struct *p = le2proc(le, run_link);
        if (!best || estimate(p) < estimate(best)) {
            best = p;  // Keep FIFO order on ties.
        }
    }
    return best;
}

static void proc_tick(struct run_queue *rq, struct proc_struct *proc)
{
    (void)rq;
    (void)proc;
}

struct sched_class sjf_sched_class = {
    .name = "SJF_scheduler",
    .init = sched_list_init,
    .enqueue = sched_list_enqueue,
    .dequeue = sched_list_dequeue,
    .pick_next = pick_next,
    .proc_tick = proc_tick,
};
