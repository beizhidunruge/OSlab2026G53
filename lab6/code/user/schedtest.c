#include <ulib.h>
#include <stdio.h>
#include <schedtest.h>

static void compute(unsigned units)
{
    volatile unsigned x = 0;
    while (units--) {
        for (unsigned i = 0; i < 6000000; ++i) x += i;
    }
}

int main(void)
{
    size_t count;
    const struct sched_job *jobs = sched_case_34(LAB6_CASE, &count);
    int pids[32], status;
    unsigned created = 0;
    if (!jobs || count > 32) return 1;
    for (; created < count; ++created) {
        int pid = fork();
        if (pid < 0) goto fail;
        if (!pid) {
            const struct sched_job *j = &jobs[created];
            if (lab6_job_ready(created+1, count, j->delay_ticks,
                               j->burst_ticks, j->priority) < 0) exit(1);
            compute(j->work_units);
            exit(0);
        }
        pids[created] = pid;
    }
    for (unsigned i = 0; i < count; ++i) {
        if (waitpid(pids[i], &status) || status) goto fail;
        pids[i] = 0;
    }
    return 0;
fail:
    for (unsigned i = 0; i < created; ++i)
        if (pids[i]) kill(pids[i]);
    while (wait() == 0) {}
    cprintf("schedtest failed\n");
    return 1;
}
