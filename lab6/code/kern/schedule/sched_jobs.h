#ifndef LAB6_SCHED_JOBS_H
#define LAB6_SCHED_JOBS_H
#include <defs.h>
struct proc_struct;
int sched_job_ready(uint32_t id, uint32_t count, uint32_t delay,
                    uint32_t burst, uint32_t priority);
void sched_jobs_tick(size_t now);
void sched_job_switch(struct proc_struct *prev, struct proc_struct *next);
void sched_job_exit(struct proc_struct *proc, int status);
#endif
