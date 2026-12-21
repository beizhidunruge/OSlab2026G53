#include <ulib.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define L_BURST_MS 600u
#define L_FIRST_MS 150u
#define H_BURST_MS 100u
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

int
main(void)
{
    unsigned int loops = bench_calibrate_10ms();
    unsigned int t0 = gettime_msec();
    unsigned int h_arrive, l_finish;
    int hpid, status = 0;
    struct bench_task_result res[2];
    struct bench_summary summary;
    unsigned int total_ms;
    unsigned int l_rt, l_wt, l_tt, l_wtt;
    unsigned int h_rt, h_wt, h_tt, h_wtt;

    // L runs alone for 150ms first
    lab6_setpriority(1);
    bench_busy_work(loops, L_FIRST_MS / 10u);
    h_arrive = gettime_msec();

    // raise L's priority briefly so H inherits a high priority via do_fork
    lab6_setpriority(10);
    hpid = fork();
    if (hpid < 0)
    {
        cprintf("fork failed for H\n");
        return 1;
    }
    if (hpid == 0)
    {
        unsigned int first_run, resp, finish, fin;
        first_run = gettime_msec();
        resp = (first_run > h_arrive) ? (first_run - h_arrive) : 0;
        bench_busy_work(loops, H_BURST_MS / 10u);
        finish = gettime_msec();
        fin = (finish > h_arrive) ? (finish - h_arrive) : 0;
        exit(bench_pack_times(resp, fin));
    }

    // L restores its low priority and keeps running without yielding
    lab6_setpriority(1);
    bench_busy_work(loops, (L_BURST_MS - L_FIRST_MS) / 10u);
    l_finish = gettime_msec();

    waitpid(hpid, &status);

    res[0].id = 0;
    res[0].pid = getpid();
    res[0].prio = 1;
    res[0].burst_ms = L_BURST_MS;
    res[0].arrival_ms = 0;
    res[0].first_run_ms = 0;
    res[0].finish_ms = (l_finish > t0) ? (l_finish - t0) : 0;

    res[1].id = 1;
    res[1].pid = hpid;
    res[1].prio = 10;
    res[1].burst_ms = H_BURST_MS;
    res[1].arrival_ms = (h_arrive > t0) ? (h_arrive - t0) : 0;
    res[1].first_run_ms = res[1].arrival_ms + bench_unpack_resp(status);
    res[1].finish_ms = res[1].arrival_ms + bench_unpack_finish(status);

    bench_summary_init(&summary);
    bench_summary_add(&summary, &res[0]);
    bench_summary_add(&summary, &res[1]);
    total_ms = summary.max_finish_ms;

    cprintf("\n===== sched_preempt_cmp: staggered arrival, non-preempt vs preempt =====\n");
    cprintf("L(prio=1,burst=600ms) starts first; at +150ms forks H(prio=10,burst=100ms)\n");
    cprintf("Task0=L, Task1=H; arrival=150ms for H\n");
    bench_print_table_header();
    bench_print_task_row(&res[0]);
    bench_print_task_row(&res[1]);
    bench_print_summary("Combined", &summary, total_ms);

    l_rt = bench_rt_ms(&res[0]);
    l_wt = bench_wt_ms(&res[0]);
    l_tt = bench_tt_ms(&res[0]);
    l_wtt = bench_wtt_x100(&res[0]);
    h_rt = bench_rt_ms(&res[1]);
    h_wt = bench_wt_ms(&res[1]);
    h_tt = bench_tt_ms(&res[1]);
    h_wtt = bench_wtt_x100(&res[1]);
    cprintf("L: RT=%ums WT=%ums TT=%ums WTT=%u.%02u | H: RT=%ums WT=%ums TT=%ums WTT=%u.%02u\n",
            l_rt, l_wt, l_tt, l_wtt / 100u, l_wtt % 100u,
            h_rt, h_wt, h_tt, h_wtt / 100u, h_wtt % 100u);
    cprintf("(Non-preemptive priority: H waits for L's remaining 450ms; preemptive/RR/stride: H RT is small)\n");
    return 0;
}
