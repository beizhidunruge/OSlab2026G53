#include <proc.h>
#include <sched.h>
#include <sched_jobs.h>
#include <sync.h>
#include <clock.h>
#include <error.h>
#include <stdio.h>
#include <string.h>

#define WT_JOB (WT_INTERRUPTED | 2)
#define UNSET ((size_t)-1)
#define LIMIT 32
#define STR1(x) #x
#define STR(x) STR1(x)

// One experiment at a time. All accesses run with local interrupts disabled.
static struct {
    struct proc_struct *owner;
    struct proc_struct *task[LIMIT];
    uint32_t delay[LIMIT], count, registered, finished, switches;
    size_t start;
} group;

static void cancel_group(void)
{
    for (unsigned i = 0; i < group.count; ++i) {
        struct proc_struct *p = group.task[i];
        if (p) {
            p->job_id = 0;
            if (p->wait_state == WT_JOB) {
                wakeup_proc(p);
            }
        }
    }
    memset(&group, 0, sizeof(group));
}

int sched_job_ready(uint32_t id, uint32_t count, uint32_t delay,
                    uint32_t burst, uint32_t priority)
{
    bool flag;
    local_intr_save(flag);
    int ret = -E_INVAL;
    if (!LAB6_CASE || !current->parent || current->job_id ||
        (current->flags & PF_EXITING)) {
        goto out;
    }
    if (group.owner && group.owner != current->parent) {
        ret = -E_BUSY;
        goto out;
    }
    if (!id || id > count || count > LIMIT || !burst || !priority ||
        (group.owner && (count != group.count || group.task[id-1] ||
                         group.registered == count))) {
        if (group.owner && group.registered < group.count) cancel_group();
        goto out;
    }
    group.owner = current->parent;
    group.count = count;
    group.task[id-1] = current;
    group.delay[id-1] = delay;
    current->job_id = id;
    current->burst_time = current->remaining_time = burst;
    current->lab6_priority = priority;
    current->arrival_time = current->first_run_time = UNSET;
    current->cpu_ticks = current->waiting_time = 0;
    current->time_slice = 0;
    current->state = PROC_SLEEPING;
    current->wait_state = WT_JOB;
    if (++group.registered == count) group.start = ticks + 1;
    schedule();
    ret = current->job_id && current->arrival_time != UNSET ? 0 : -E_KILLED;
out:
    local_intr_restore(flag);
    return ret;
}

void sched_jobs_tick(size_t now)
{
    if (current && current->remaining_time) --current->remaining_time;
    if (!group.owner || group.registered != group.count || now < group.start) return;
    if (current && current->job_id && current->arrival_time != UNSET)
        ++current->cpu_ticks;
    for (unsigned i = 0; i < group.count; ++i) {
        struct proc_struct *p = group.task[i];
        if (p && p->wait_state == WT_JOB && now - group.start >= group.delay[i]) {
            p->arrival_time = p->enqueue_time = now;
            wakeup_proc(p);
        }
    }
}

void sched_job_switch(struct proc_struct *prev, struct proc_struct *next)
{
    if (!group.owner || group.registered != group.count || ticks < group.start) return;
    if (prev->job_id && prev->state == PROC_RUNNABLE) prev->enqueue_time = ticks;
    if (next->job_id && next->arrival_time != UNSET) {
        next->waiting_time += ticks - next->enqueue_time;
        if (next->first_run_time == UNSET) next->first_run_time = ticks;
    }
    ++group.switches;
    cprintf("SW,%d,%d,%d\n", (int)(ticks-group.start), prev->pid, next->pid);
}

void sched_job_exit(struct proc_struct *p, int status)
{
    if (!group.owner) return;
    if (p == group.owner || (p->parent == group.owner && status != 0)) {
        cancel_group();
        return;
    }
    if (!p->job_id) return;
    size_t t = group.start;
    cprintf("JOB,%s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n", STR(LAB6_SCHED),
            LAB6_CASE, p->job_id, p->pid, p->lab6_priority, p->burst_time,
            (int)(p->arrival_time-t), (int)(p->first_run_time-t), (int)(ticks-t),
            (int)p->waiting_time, (int)p->cpu_ticks);
    group.task[p->job_id-1] = NULL;
    p->job_id = 0;
    if (++group.finished == group.count) {
        cprintf("SUMMARY,%d,%d\n", (int)(ticks-t), group.switches);
        memset(&group, 0, sizeof(group));
    }
}
