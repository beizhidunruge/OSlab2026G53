#ifndef LAB6_SCHEDTEST_H
#define LAB6_SCHEDTEST_H
#include <defs.h>
struct sched_job {
    uint32_t delay_ticks, burst_ticks, priority, work_units;
};
const struct sched_job *sched_case_34(unsigned id, size_t *count);
#endif
