#include <schedtest.h>

const struct sched_job *sched_case_34(unsigned id, size_t *count)
{
    static const struct sched_job t3[] = {
        {0, 30, 1, 30}, {0, 5, 1, 5}, {0, 15, 1, 15}
    };
    static const struct sched_job t4[] = {{0, 30, 1, 30}, {5, 4, 1, 4}};
    if (id == 3) {
        *count = sizeof(t3) / sizeof(t3[0]);
        return t3;
    }
    if (id == 4) {
        *count = sizeof(t4) / sizeof(t4[0]);
        return t4;
    }
    *count = 0;
    return NULL;
}
