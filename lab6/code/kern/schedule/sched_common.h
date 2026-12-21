#ifndef __KERN_SCHEDULE_SCHED_COMMON_H__
#define __KERN_SCHEDULE_SCHED_COMMON_H__

#include <sched.h>
#include <proc.h>

void sched_list_init(struct run_queue *rq);
void sched_list_enqueue(struct run_queue *rq, struct proc_struct *proc);
void sched_list_dequeue(struct run_queue *rq, struct proc_struct *proc);

#endif /* !__KERN_SCHEDULE_SCHED_COMMON_H__ */
