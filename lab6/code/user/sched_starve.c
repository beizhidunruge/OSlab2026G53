#include <ulib.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define NTASK 6
#define LOW_TASK 0
#define HIGH_PRIO 8u
#define LOW_PRIO 1u
#define TASK_BURST_MS 150u
#define BENCH_MAX_TASKS 32u
#define BENCH_CALIB_WINDOW_MS 100u
#define BENCH_CALIB_BATCH 4096u

struct bench_task_result
{
    int id;
    int pid;
    unsigned int prio;
    unsigned int burst_ms;
    unsigned int arrival_ms;
    unsigned int first_run_ms;
    unsigned int finish_ms;
};

struct bench_summary
{
    unsigned int count;
    unsigned int sum_rt_ms;
    unsigned int sum_wt_ms;
    unsigned int sum_tt_ms;
    unsigned int sum_wtt_x100;
    unsigned int max_finish_ms;
};

static inline void
bench_spin_iters(unsigned int iters)
{
    volatile unsigned int x = 1;
    unsigned int i;
    for (i = 0; i < iters; i++)
    {
        x = x * 1664525u + 1013904223u;
    }
}

static inline unsigned int
bench_calibrate_10ms(void)
{
    unsigned int t0, now, total = 0;
    unsigned int loops;

    t0 = gettime_msec();
    while ((now = gettime_msec()) == t0)
    {
    }
    t0 = now;

    do
    {
        bench_spin_iters(BENCH_CALIB_BATCH);
        total += BENCH_CALIB_BATCH;
        now = gettime_msec();
    } while (now - t0 < BENCH_CALIB_WINDOW_MS);

    loops = total / 10u;
    if (loops == 0)
    {
        loops = 1;
    }
    return loops;
}

static inline void
bench_busy_work(unsigned int loops_per_10ms, unsigned int units_10ms)
{
    unsigned int u;
    for (u = 0; u < units_10ms; u++)
    {
        bench_spin_iters(loops_per_10ms);
    }
}

static inline int
bench_pack_times(unsigned int resp_ms, unsigned int finish_ms)
{
    if (resp_ms > 0xFFFFu)
    {
        resp_ms = 0xFFFFu;
    }
    if (finish_ms > 0xFFFFu)
    {
        finish_ms = 0xFFFFu;
    }
    return (int)((resp_ms << 16) | (finish_ms & 0xFFFFu));
}

static inline unsigned int
bench_unpack_resp(int code)
{
    return (((unsigned int)code) >> 16) & 0xFFFFu;
}

static inline unsigned int
bench_unpack_finish(int code)
{
    return ((unsigned int)code) & 0xFFFFu;
}

static inline unsigned int
bench_rt_ms(const struct bench_task_result *r)
{
    return (r->first_run_ms > r->arrival_ms) ? (r->first_run_ms - r->arrival_ms) : 0;
}

static inline unsigned int
bench_tt_ms(const struct bench_task_result *r)
{
    return (r->finish_ms > r->arrival_ms) ? (r->finish_ms - r->arrival_ms) : 0;
}

static inline unsigned int
bench_wt_ms(const struct bench_task_result *r)
{
    unsigned int tt = bench_tt_ms(r);
    // clamp to 0 to absorb 10ms tick quantization
    return (tt > r->burst_ms) ? (tt - r->burst_ms) : 0;
}

static inline unsigned int
bench_wtt_x100(const struct bench_task_result *r)
{
    unsigned int tt = bench_tt_ms(r);
    if (r->burst_ms == 0)
    {
        return 0;
    }
    return tt * 100u / r->burst_ms;
}

static inline void
bench_summary_init(struct bench_summary *s)
{
    s->count = 0;
    s->sum_rt_ms = 0;
    s->sum_wt_ms = 0;
    s->sum_tt_ms = 0;
    s->sum_wtt_x100 = 0;
    s->max_finish_ms = 0;
}

static inline void
bench_summary_add(struct bench_summary *s, const struct bench_task_result *r)
{
    s->count++;
    s->sum_rt_ms += bench_rt_ms(r);
    s->sum_wt_ms += bench_wt_ms(r);
    s->sum_tt_ms += bench_tt_ms(r);
    s->sum_wtt_x100 += bench_wtt_x100(r);
    if (r->finish_ms > s->max_finish_ms)
    {
        s->max_finish_ms = r->finish_ms;
    }
}

static inline void
bench_print_table_header(void)
{
    cprintf(" ID  PID  Prio  Burst(ms) Arrive(ms) FirstRun(ms) Finish(ms)  RT(ms)  WT(ms)  TT(ms)  WTT\n");
}

static inline void
bench_print_task_row(const struct bench_task_result *r)
{
    unsigned int rt = bench_rt_ms(r);
    unsigned int wt = bench_wt_ms(r);
    unsigned int tt = bench_tt_ms(r);
    unsigned int wtt = bench_wtt_x100(r);
    cprintf("%3d %4d %5u %9u %10u %12u %10u %7u %7u %7u  %u.%02u\n",
            r->id, r->pid, r->prio, r->burst_ms, r->arrival_ms,
            r->first_run_ms, r->finish_ms, rt, wt, tt,
            wtt / 100u, wtt % 100u);
}

static inline void
bench_print_metrics(const char *label, const struct bench_summary *s)
{
    unsigned int att, awt, art, awtt;
    if (s->count == 0)
    {
        return;
    }
    att = s->sum_tt_ms * 100u / s->count;
    awt = s->sum_wt_ms * 100u / s->count;
    art = s->sum_rt_ms * 100u / s->count;
    awtt = s->sum_wtt_x100 / s->count;
    cprintf("%s: ATT=%u.%02u ms AWT=%u.%02u ms ART=%u.%02u ms AWTT=%u.%02u\n",
            label,
            att / 100u, att % 100u,
            awt / 100u, awt % 100u,
            art / 100u, art % 100u,
            awtt / 100u, awtt % 100u);
}

static inline void
bench_print_summary(const char *label, const struct bench_summary *s, unsigned int total_ms)
{
    unsigned int att, awt, art, awtt, tp;
    if (s->count == 0)
    {
        return;
    }
    att = s->sum_tt_ms * 100u / s->count;
    awt = s->sum_wt_ms * 100u / s->count;
    art = s->sum_rt_ms * 100u / s->count;
    awtt = s->sum_wtt_x100 / s->count;
    if (total_ms == 0)
    {
        total_ms = 1;
    }
    tp = s->count * 100000u / total_ms;
    cprintf("%s: ATT=%u.%02u ms AWT=%u.%02u ms ART=%u.%02u ms AWTT=%u.%02u  total=%u ms  throughput=%u.%02u tasks/s\n",
            label,
            att / 100u, att % 100u,
            awt / 100u, awt % 100u,
            art / 100u, art % 100u,
            awtt / 100u, awtt % 100u,
            total_ms, tp / 100u, tp % 100u);
}

static inline void
bench_print_completion_order(const struct bench_task_result *tasks, int n)
{
    int order[BENCH_MAX_TASKS];
    int i, j;

    if (n > (int)BENCH_MAX_TASKS)
    {
        n = (int)BENCH_MAX_TASKS;
    }
    for (i = 0; i < n; i++)
    {
        order[i] = i;
    }
    for (i = 0; i < n; i++)
    {
        for (j = i + 1; j < n; j++)
        {
            const struct bench_task_result *a = &tasks[order[i]];
            const struct bench_task_result *b = &tasks[order[j]];
            if (b->finish_ms < a->finish_ms ||
                (b->finish_ms == a->finish_ms && b->id < a->id))
            {
                int tmp = order[i];
                order[i] = order[j];
                order[j] = tmp;
            }
        }
    }
    cprintf("Completion order: ");
    for (i = 0; i < n; i++)
    {
        const struct bench_task_result *r = &tasks[order[i]];
        if (i != 0)
        {
            cprintf(" -> ");
        }
        cprintf("Task%d(prio=%u,finish=%ums)", r->id, r->prio, r->finish_ms);
    }
    cprintf("\n");
}

int
main(void)
{
    unsigned int loops = bench_calibrate_10ms();
    unsigned int t0;
    int pids[NTASK];
    struct bench_task_result res[NTASK];
    struct bench_summary summary, high_summary, low_summary;
    unsigned int total_ms;
    int i;

    lab6_setpriority(100);
    t0 = gettime_msec();

    for (i = 0; i < NTASK; i++)
    {
        int pid = fork();
        if (pid < 0)
        {
            cprintf("fork failed at task %d\n", i);
            return 1;
        }
        if (pid == 0)
        {
            unsigned int target_prio = (i == LOW_TASK) ? LOW_PRIO : HIGH_PRIO;
            unsigned int first_run, finish, resp, fin;
            lab6_setpriority(target_prio);
            yield();
            first_run = gettime_msec();
            bench_busy_work(loops, TASK_BURST_MS / 10u);
            finish = gettime_msec();
            resp = (first_run > t0) ? (first_run - t0) : 0;
            fin = (finish > t0) ? (finish - t0) : 0;
            exit(bench_pack_times(resp, fin));
        }
        pids[i] = pid;
    }

    bench_summary_init(&summary);
    bench_summary_init(&high_summary);
    bench_summary_init(&low_summary);
    for (i = 0; i < NTASK; i++)
    {
        int status = 0;
        waitpid(pids[i], &status);
        res[i].id = i;
        res[i].pid = pids[i];
        res[i].prio = (i == LOW_TASK) ? LOW_PRIO : HIGH_PRIO;
        res[i].burst_ms = TASK_BURST_MS;
        res[i].arrival_ms = 0;
        res[i].first_run_ms = bench_unpack_resp(status);
        res[i].finish_ms = bench_unpack_finish(status);
        bench_summary_add(&summary, &res[i]);
        if (i == LOW_TASK)
        {
            bench_summary_add(&low_summary, &res[i]);
        }
        else
        {
            bench_summary_add(&high_summary, &res[i]);
        }
    }
    total_ms = summary.max_finish_ms;

    cprintf("\n===== sched_starve: starvation risk of static priority =====\n");
    cprintf("Task0: prio=1 burst=150ms; Task1-5: prio=8 burst=150ms (all arrive together)\n");
    bench_print_table_header();
    for (i = 0; i < NTASK; i++)
    {
        bench_print_task_row(&res[i]);
    }
    bench_print_summary("Overall", &summary, total_ms);
    bench_print_metrics("High-prio group (Task1-5) avg", &high_summary);
    bench_print_metrics("Low-prio Task0", &low_summary);
    bench_print_completion_order(res, NTASK);
    return 0;
}
