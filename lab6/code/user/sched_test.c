#include <defs.h>
#include <stdio.h>
#include <ulib.h>

#define MAX_JOBS 4
#define MS_PER_TICK 10

struct job {
    uint32_t burst;
    uint32_t delay;
};

static struct job t1_jobs[MAX_JOBS] = {
    {30, 0}, {10, 0}, {5, 0}, {20, 0},
};

static struct job t2_jobs[MAX_JOBS] = {
    {40, 0}, {5, 10}, {5, 20}, {5, 30},
};

static volatile uint32_t work_sink;
static uint32_t units_per_ms;
static int current_case;
static uint32_t current_burst;
static int current_index;

static void
work_units(uint32_t units)
{
    volatile uint32_t x = 0x12345678u;
    for (uint32_t i = 0; i < units; i++) {
        x = x * 1664525u + 1013904223u;
    }
    work_sink = x;
}

static void
calibrate(void)
{
    uint32_t units = 100000;
    for (;;) {
        uint32_t t0 = gettime_msec();
        work_units(units);
        uint32_t dt = gettime_msec() - t0;
        if (dt >= 50 || units >= 100000000u) {
            units_per_ms = dt == 0 ? units : units / dt;
            cprintf("[cal] units=%d time=%d ms rate=%d\n",
                    (int)units, (int)dt, (int)units_per_ms);
            return;
        }
        units *= 2;
    }
}

static uint32_t
work_units_for_burst(uint32_t burst_ticks)
{
    uint64_t units = (uint64_t)units_per_ms * (uint64_t)burst_ticks * MS_PER_TICK;
    if (units > 0xffffffffu) {
        units = 0xffffffffu;
    }
    return (uint32_t)units;
}

static void
wait_until_ms(uint32_t target)
{
    while (gettime_msec() < target) {
    }
}

static void
child_run(void)
{
    int case_id = current_case;
    int idx = current_index;
    uint32_t burst = current_burst;
    uint32_t units = work_units_for_burst(burst);

    uint32_t start = gettime_msec();
    work_units(units);
    uint32_t finish = gettime_msec();
    cprintf("[T%d] job %d burst %d start %d finish %d\n",
            case_id, idx, (int)burst, (int)start, (int)finish);
    exit(0);
}

static void
run_case(int case_id, struct job *jobs, int count)
{
    int pids[MAX_JOBS];
    int status;
    uint32_t base = gettime_msec();

    current_case = case_id;
    cprintf("[T%d] case start %d\n", case_id, (int)base);

    for (int i = 0; i < count; i++) {
        if (jobs[i].delay > 0) {
            wait_until_ms(base + jobs[i].delay * MS_PER_TICK);
        }
        current_index = i;
        current_burst = jobs[i].burst;

        int pid = fork();
        if (pid == 0) {
            child_run();
            exit(0);
        }
        if (pid < 0) {
            panic("fork failed");
        }
        pids[i] = pid;

        int ret = lab6_setburst(pid, jobs[i].burst);
        if (ret < 0) {
            panic("lab6_setburst failed: %d", ret);
        }
    }

    for (int i = 0; i < count; i++) {
        waitpid(pids[i], &status);
    }
    cprintf("[T%d] all jobs done %d\n", case_id, (int)gettime_msec());
}

int
main(void)
{
    if (lab6_setburst(getpid(), 1000) < 0) {
        panic("cannot set own burst");
    }
    calibrate();
    run_case(1, t1_jobs, MAX_JOBS);
    run_case(2, t2_jobs, MAX_JOBS);
    cprintf("[sched] test done\n");
    return 0;
}
