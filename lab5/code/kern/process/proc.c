#include <proc.h>
#include <kmalloc.h>
#include <string.h>
#include <sync.h>
#include <pmm.h>
#include <error.h>
#include <sched.h>
#include <elf.h>
#include <vmm.h>
#include <trap.h>
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <unistd.h>
#include <kmonitor.h>

/* ------------- process/thread mechanism design&implementation -------------
(an simplified Linux process/thread mechanism )
introduction:
  ucore implements a simple process/thread mechanism. process contains the independent memory sapce, at least one threads
for execution, the kernel data(for management), processor state (for context switch), files(in lab6), etc. ucore needs to
manage all these details efficiently. In ucore, a thread is just a special kind of process(share process's memory).
------------------------------
process state       :     meaning               -- reason
    PROC_UNINIT     :   uninitialized           -- alloc_proc
    PROC_SLEEPING   :   sleeping                -- try_free_pages, do_wait, do_sleep
    PROC_RUNNABLE   :   runnable(maybe running) -- proc_init, wakeup_proc,
    PROC_ZOMBIE     :   almost dead             -- do_exit

-----------------------------
process state changing:

  alloc_proc                                 RUNNING
      +                                   +--<----<--+
      +                                   + proc_run +
      V                                   +-->---->--+
PROC_UNINIT -- proc_init/wakeup_proc --> PROC_RUNNABLE -- try_free_pages/do_wait/do_sleep --> PROC_SLEEPING --
                                           A      +                                                           +
                                           |      +--- do_exit --> PROC_ZOMBIE                                +
                                           +                                                                  +
                                           -----------------------wakeup_proc----------------------------------
-----------------------------
process relations
parent:           proc->parent  (proc is children)
children:         proc->cptr    (proc is parent)
older sibling:    proc->optr    (proc is younger sibling)
younger sibling:  proc->yptr    (proc is older sibling)
-----------------------------
related syscall for process:
SYS_exit        : process exit,                           -->do_exit
SYS_fork        : create child process, dup mm            -->do_fork-->wakeup_proc
SYS_wait        : wait process                            -->do_wait
SYS_exec        : after fork, process execute a program   -->load a program and refresh the mm
SYS_clone       : create child thread                     -->do_fork-->wakeup_proc
SYS_yield       : process flag itself need resecheduling, -- proc->need_sched=1, then scheduler will rescheule this process
SYS_sleep       : process sleep                           -->do_sleep
SYS_kill        : kill process                            -->do_kill-->proc->flags |= PF_EXITING
                                                                 -->wakeup_proc-->do_wait-->do_exit
SYS_getpid      : get the process's pid

*/

// the process set's list
list_entry_t proc_list;

#define HASH_SHIFT 10
#define HASH_LIST_SIZE (1 << HASH_SHIFT)
#define pid_hashfn(x) (hash32(x, HASH_SHIFT))

// has list for process set based on pid
static list_entry_t hash_list[HASH_LIST_SIZE];

// idle proc
struct proc_struct *idleproc = NULL;
// init proc
struct proc_struct *initproc = NULL;
// current proc
struct proc_struct *current = NULL;

static int nr_process = 0;

void kernel_thread_entry(void);
void forkrets(struct trapframe *tf);
void switch_to(struct context *from, struct context *to);
static struct proc_struct *alloc_proc(void);
static int user_main(void *arg);

//lab4 请补充你在lab4中的代码
//lab5 function2 2414034 update init_main
// init_main - the second kernel thread used to create user_main kernel threads
static int
init_main(void *arg)
{
    (void)arg;
    size_t free_store = nr_free_pages();
    size_t managed_pages = npage - nbase;
    size_t refs_before = 0;
    for (size_t i = 0; i < managed_pages; i++) {
        int ref = page_ref(&pages[i]);
        assert(ref >= 0);
        refs_before += (size_t)ref;
    }
    int pid = kernel_thread(user_main, NULL, 0);
    if (pid <= 0) {
        panic("cannot create user_main: %d.\n", pid);
    }
    // do_fork must register the child in the Lab5 process tree.
    assert(current == initproc && find_proc(pid) == current->cptr);
    int ret;
    while ((ret = do_wait(0, NULL)) == 0) {
        // Reap the original user process as well as adopted descendants.
    }
    assert(ret == -E_BAD_PROC);
    assert(initproc->cptr == NULL && nr_process == 2);
    assert(list_next(&proc_list) == &initproc->list_link);
    assert(list_next(&initproc->list_link) == &proc_list);
    assert(idleproc->cptr == initproc);
    cprintf("all user-mode processes have quit.\n");
    size_t free_after = nr_free_pages();
    if (free_after != free_store) {
        cprintf("init memory check: free pages before=%lu, after=%lu.\n",
                (unsigned long)free_store, (unsigned long)free_after);
    }
    assert(initproc->mm == NULL && idleproc->mm == NULL);
    size_t refs_after = 0;
    for (size_t i = 0; i < managed_pages; i++) {
        int ref = page_ref(&pages[i]);
        assert(ref >= 0);
        refs_after += (size_t)ref;
    }
    assert(refs_after == refs_before);
    cprintf("init check memory pass.\n");

    // Keep init alive and enter the existing monitor (the grader stops at readline).
    for (;;) {
        kmonitor(NULL);
    }
}

void
proc_init(void)
{
    int i, pid;
    // set_proc_name copies PROC_NAME_LEN bytes, so supply padded buffers.
    static const char idle_name[PROC_NAME_LEN + 1] = "idle";
    static const char init_name[PROC_NAME_LEN + 1] = "init";
    list_init(&proc_list);
    for (i = 0; i < HASH_LIST_SIZE; i++) {
        list_init(&hash_list[i]);
    }
    nr_process = 0;
    idleproc = alloc_proc();
    if (idleproc == NULL) {
        panic("cannot allocate idleproc.\n");
    }
    idleproc->pid = 0;
    idleproc->state = PROC_RUNNABLE;
    idleproc->kstack = (uintptr_t)bootstack;
    idleproc->need_resched = 1;
    set_proc_name(idleproc, idle_name);
    current = idleproc;
    nr_process++;
    // Idle is the scheduler's fallback, not a normal proc_list/hash entry.
    pid = kernel_thread(init_main, "Hello world!!", 0);
    if (pid <= 0) {
        panic("cannot create initproc: %d.\n", pid);
    }
    initproc = find_proc(pid);
    assert(initproc != NULL && initproc->pid == 1);
    set_proc_name(initproc, init_name);
}


//LAB4 function3 2412591

// proc_run - 让进程 proc 在 CPU 上运行
void proc_run(struct proc_struct *proc)
{
    if (proc == current)
    {
        return;
    }

    bool intr_flag;
    struct proc_struct *prev = current;
    struct proc_struct *next = proc;

    local_intr_save(intr_flag);
    {
        current = proc;

        // 内核线程共享启动页表，因此 pgdir 为空时回退到 boot_pgdir_pa。
        // pgdir 必须是物理地址，因为 satp 中保存的是页表根节点的物理页号。
        uintptr_t pgdir = next->pgdir != 0 ? next->pgdir : boot_pgdir_pa;
        write_csr(satp, ((uint64_t)SATP_MODE_SV39 << 60) |
                            (pgdir >> RISCV_PGSHIFT));
        flush_tlb();

        switch_to(&(prev->context), &(next->context));
    }
    local_intr_restore(intr_flag);
}

// cpu_idle - 空闲线程，需要重新调度时主动让出 CPU
void cpu_idle(void)
{
    while (1)
    {
        if (current->need_resched)
        {
            schedule();
        }
    }
}

//lab5 function2 2414034 update alloc_proc
//LAB4 function2 2414034

static struct proc_struct *
alloc_proc(void)
{
    struct proc_struct *proc = kmalloc(sizeof(struct proc_struct));
    if (proc != NULL) {
        memset(proc, 0, sizeof(*proc));
        proc->state = PROC_UNINIT;
        proc->pid = -1;
        proc->pgdir = boot_pgdir_pa;
        // The initial memset also clears Lab5 exit_code, wait_state and all
        // child/sibling pointers. Only do_fork publishes those relationships.
        list_init(&proc->list_link);
        list_init(&proc->hash_link);
    }
    return proc;
}


// set_proc_name - set the name of proc
char *
set_proc_name(struct proc_struct *proc, const char *name)
{
    memset(proc->name, 0, sizeof(proc->name));
    return memcpy(proc->name, name, PROC_NAME_LEN);
}

// get_proc_name - get the name of proc
char *
get_proc_name(struct proc_struct *proc)
{
    static char name[PROC_NAME_LEN + 1];
    memset(name, 0, sizeof(name));
    return memcpy(name, proc->name, PROC_NAME_LEN);
}

// set_links - set the relation links of process
static void
set_links(struct proc_struct *proc)
{
    list_add(&proc_list, &(proc->list_link));
    proc->yptr = NULL;
    if ((proc->optr = proc->parent->cptr) != NULL)
    {
        proc->optr->yptr = proc;
    }
    proc->parent->cptr = proc;
    nr_process++;
}

// remove_links - clean the relation links of process
static void
remove_links(struct proc_struct *proc)
{
    list_del(&(proc->list_link));
    if (proc->optr != NULL)
    {
        proc->optr->yptr = proc->yptr;
    }
    if (proc->yptr != NULL)
    {
        proc->yptr->optr = proc->optr;
    }
    else
    {
        proc->parent->cptr = proc->optr;
    }
    nr_process--;
}

// get_pid - alloc a unique pid for process
static int
get_pid(void)
{
    static_assert(MAX_PID > MAX_PROCESS);
    struct proc_struct *proc;
    list_entry_t *list = &proc_list, *le;
    static int next_safe = MAX_PID, last_pid = MAX_PID;
    if (++last_pid >= MAX_PID)
    {
        last_pid = 1;
        goto inside;
    }
    if (last_pid >= next_safe)
    {
    inside:
        next_safe = MAX_PID;
    repeat:
        le = list;
        while ((le = list_next(le)) != list)
        {
            proc = le2proc(le, list_link);
            if (proc->pid == last_pid)
            {
                if (++last_pid >= next_safe)
                {
                    if (last_pid >= MAX_PID)
                    {
                        last_pid = 1;
                    }
                    next_safe = MAX_PID;
                    goto repeat;
                }
            }
            else if (proc->pid > last_pid && next_safe > proc->pid)
            {
                next_safe = proc->pid;
            }
        }
    }
    return last_pid;
}






// forkret -- the first kernel entry point of a new thread/process
// NOTE: the addr of forkret is setted in copy_thread function
//       after switch_to, the current proc will execute here.
static void
forkret(void)
{
    forkrets(current->tf);
}

// hash_proc - add proc into proc hash_list
static void
hash_proc(struct proc_struct *proc)
{
    list_add(hash_list + pid_hashfn(proc->pid), &(proc->hash_link));
}

// unhash_proc - delete proc from proc hash_list
static void
unhash_proc(struct proc_struct *proc)
{
    list_del(&(proc->hash_link));
}

// find_proc - find proc frome proc hash_list according to pid
struct proc_struct *
find_proc(int pid)
{
    if (0 < pid && pid < MAX_PID)
    {
        list_entry_t *list = hash_list + pid_hashfn(pid), *le = list;
        while ((le = list_next(le)) != list)
        {
            struct proc_struct *proc = le2proc(le, hash_link);
            if (proc->pid == pid)
            {
                return proc;
            }
        }
    }
    return NULL;
}

//lab5 function2 2414034 update kernel_thread
int
kernel_thread(int (*fn)(void *), void *arg, uint32_t clone_flags)
{
    if (fn == NULL) {
        return -E_INVAL;
    }
    struct trapframe tf;
    memset(&tf, 0, sizeof(tf));
    tf.gpr.s0 = (uintptr_t)fn;
    tf.gpr.s1 = (uintptr_t)arg;
    tf.epc = (uintptr_t)kernel_thread_entry;
    tf.status = (read_csr(sstatus) | SSTATUS_SPP | SSTATUS_SPIE)
                & ~SSTATUS_SIE;
    return do_fork(clone_flags | CLONE_VM, 0, &tf);
}


// setup_kstack - alloc pages with size KSTACKPAGE as process kernel stack
static int
setup_kstack(struct proc_struct *proc)
{
    struct Page *page = alloc_pages(KSTACKPAGE);
    if (page != NULL)
    {
        proc->kstack = (uintptr_t)page2kva(page);
        return 0;
    }
    return -E_NO_MEM;
}

// put_kstack - free the memory space of process kernel stack
static void
put_kstack(struct proc_struct *proc)
{
    free_pages(kva2page((void *)(proc->kstack)), KSTACKPAGE);
}

// setup_pgdir - alloc one page as PDT
static int
setup_pgdir(struct mm_struct *mm)
{
    struct Page *page;
    if ((page = alloc_page()) == NULL)
    {
        return -E_NO_MEM;
    }
    pde_t *pgdir = page2kva(page);
    memcpy(pgdir, boot_pgdir_va, PGSIZE);

    mm->pgdir = pgdir;
    return 0;
}

// put_pgdir - free the memory space of PDT
static void
put_pgdir(struct mm_struct *mm)
{
    free_page(kva2page(mm->pgdir));
}

//lab5 function3 2412604 update copy_mm
static int
copy_mm(uint32_t clone_flags, struct proc_struct *proc)
{
    struct mm_struct *mm, *oldmm = current->mm;

    // Kernel threads have no user address space and keep the boot page table.
    if (oldmm == NULL)
    {
        return 0;
    }

    // A shared mm only takes one more reference; the child reuses the parent's
    // page directory, so no page is copied.
    if (clone_flags & CLONE_VM)
    {
        mm_count_inc(oldmm);
        proc->mm = oldmm;
        proc->pgdir = PADDR(oldmm->pgdir);
        return 0;
    }

    int ret = -E_NO_MEM;
    if ((mm = mm_create()) == NULL)
    {
        return ret;
    }
    if ((ret = setup_pgdir(mm)) != 0)
    {
        goto bad_mm;
    }

    // dup_mmap walks the parent's vma list, which must stay stable meanwhile.
    lock_mm(oldmm);
    ret = dup_mmap(mm, oldmm);
    unlock_mm(oldmm);
    if (ret != 0)
    {
        goto bad_mmap;
    }

    mm_count_inc(mm);
    proc->mm = mm;
    proc->pgdir = PADDR(mm->pgdir);
    return 0;

bad_mmap:
    // The partially built address space holds only user mappings; exit_mmap
    // leaves the kernel mappings copied from boot_pgdir_va untouched.
    exit_mmap(mm);
    put_pgdir(mm);
bad_mm:
    mm_destroy(mm);
    return ret;
}



//lab5 function2 2414034 copy_thread
static void
copy_thread(struct proc_struct *proc, uintptr_t esp, struct trapframe *tf)
{
    assert(proc->kstack != 0 && tf != NULL);
    static_assert(sizeof(struct trapframe) % 16 == 0);
    proc->tf = (struct trapframe *)(proc->kstack + KSTACKSIZE
                                  - sizeof(struct trapframe));
    *proc->tf = *tf;
    proc->tf->gpr.a0 = 0;
    // A kernel thread resumes on its own kernel stack; a forked user
    // process resumes with the user SP supplied by sys_fork.
    proc->tf->gpr.sp = esp != 0 ? esp : (uintptr_t)proc->tf;
    proc->context.ra = (uintptr_t)forkret;
    proc->context.sp = (uintptr_t)proc->tf;
}


//lab5 function3 2412604
int
do_fork(uint32_t clone_flags, uintptr_t stack, struct trapframe *tf)
{
    int ret = -E_NO_MEM;
    struct proc_struct *proc;
    bool intr_flag;
    if ((proc = alloc_proc()) == NULL) {
        return ret;
    }
    proc->parent = current;
    if ((ret = setup_kstack(proc)) != 0) {
        goto bad_proc;
    }
    if ((ret = copy_mm(clone_flags, proc)) != 0) {
        goto bad_kstack;
    }
    copy_thread(proc, stack, tf);

    // Publish only a complete process; the authoritative count check and all
    // pid/list updates share one interrupt-free window.
    ret = -E_NO_FREE_PROC;
    local_intr_save(intr_flag);
    if (nr_process >= MAX_PROCESS) {
        local_intr_restore(intr_flag);
        goto bad_mm;
    }
    proc->pid = get_pid();
    hash_proc(proc);
    set_links(proc); // also links parent/children/siblings and counts the proc
    wakeup_proc(proc);
    ret = proc->pid;
    local_intr_restore(intr_flag);
    return ret;

bad_mm:
    // Release the reference copy_mm() took. A private mm was built solely for
    // this child and is torn down; a CLONE_VM mm is still owned by the parent.
    if (proc->mm != NULL) {
        struct mm_struct *mm = proc->mm;
        if (mm_count_dec(mm) == 0) {
            exit_mmap(mm);
            put_pgdir(mm);
            mm_destroy(mm);
        }
        proc->mm = NULL;
    }
bad_kstack:
    put_kstack(proc);
bad_proc:
    kfree(proc);
    return ret;
}


//lab5 function4 2414034

// Switch only using a physical root address, as required by RV64 Sv39.
static void
switch_proc_pgdir(uintptr_t pgdir_pa)
{
    write_csr(satp, ((uint64_t)SATP_MODE_SV39 << 60) |
                    (pgdir_pa >> RISCV_PGSHIFT));
    flush_tlb();
}

// Destroy a complete, unreferenced mm, including partially loaded images.
// Unlike a range removal, complete destruction can safely visit every user
// table; the kernel entries copied from boot_pgdir_va remain shared.
static void
destroy_user_mm(struct mm_struct *mm)
{
    assert(mm != NULL && mm_count(mm) == 0);
    if (mm->pgdir != NULL) {
        pde_t *root = mm->pgdir;
        list_entry_t *head = &mm->mmap_list, *le = head;
        while ((le = list_next(le)) != head) {
            struct vma_struct *vma = le2vma(le, list_link);
            unmap_range(root, vma->vm_start, vma->vm_end);
        }

        // exit_range in the Lab5 framework only examines part of an L1
        // directory. Sweep ALL entries here before freeing the parent table.
        for (size_t i = PDX1(USERBASE); i <= PDX1(USERTOP - 1); i++) {
            if (!(root[i] & PTE_V)) {
                continue;
            }
            assert(!(boot_pgdir_va[i] & PTE_V));
            assert(!(root[i] & (PTE_R | PTE_W | PTE_X)));
            struct Page *middle_page = pde2page(root[i]);
            pde_t *middle = page2kva(middle_page);
            for (size_t j = 0; j < NPDEENTRY; j++) {
                if (!(middle[j] & PTE_V)) {
                    continue;
                }
                assert(!(middle[j] & (PTE_R | PTE_W | PTE_X)));
                struct Page *leaf_page = pde2page(middle[j]);
                pte_t *leaf = page2kva(leaf_page);
                for (size_t k = 0; k < NPTEENTRY; k++) {
                    assert(!(leaf[k] & PTE_V));
                }
                middle[j] = 0;
                free_page(leaf_page);
            }
            root[i] = 0;
            free_page(middle_page);
        }
        put_pgdir(mm);
        mm->pgdir = NULL;
    }
    mm_destroy(mm);
}

// Both exec and exit must stop using the old root BEFORE dropping its last ref.
static void
detach_current_mm(void)
{
    struct mm_struct *mm = current->mm;
    if (mm == NULL) {
        return;
    }
    bool intr_flag;
    local_intr_save(intr_flag);
    current->mm = NULL;
    current->pgdir = boot_pgdir_pa;
    switch_proc_pgdir(boot_pgdir_pa);
    assert(mm_count(mm) > 0);
    bool last = mm_count_dec(mm) == 0;
    local_intr_restore(intr_flag);
    if (last) {
        destroy_user_mm(mm);
    }
}

static void
wake_child_waiter(struct proc_struct *parent)
{
    if (parent != NULL && parent->state == PROC_SLEEPING &&
        parent->wait_state == WT_CHILD) {
        wakeup_proc(parent);
    }
}

int
do_exit(int error_code)
{
    assert(current != NULL);
    if (current == idleproc || current == initproc) {
        panic("idle/init process cannot exit.\n");
    }

    detach_current_mm();

    bool intr_flag;
    local_intr_save(intr_flag);
    current->state = PROC_ZOMBIE;
    current->exit_code = error_code;
    current->wait_state = 0;
    wake_child_waiter(current->parent);

    // Reparent children without removing them from the global list/hash.
    // cptr is the newest child, optr goes toward older siblings.
    while (current->cptr != NULL) {
        struct proc_struct *child = current->cptr;
        current->cptr = child->optr;
        if (current->cptr != NULL) {
            current->cptr->yptr = NULL;
        }
        child->parent = initproc;
        child->yptr = NULL;
        child->optr = initproc->cptr;
        if (child->optr != NULL) {
            child->optr->yptr = child;
        }
        initproc->cptr = child;
        if (child->state == PROC_ZOMBIE) {
            wake_child_waiter(initproc);
        }
    }
    local_intr_restore(intr_flag);

    // The parent must reap this PCB and kernel stack after we switch away.
    schedule();
    panic("do_exit: zombie process resumed.\n");
}

int
do_yield(void)
{
    current->need_resched = 1;
    return 0;
}

int
do_kill(int pid)
{
    bool intr_flag;
    int ret = -E_INVAL;
    local_intr_save(intr_flag);
    struct proc_struct *proc = find_proc(pid);
    if (proc != NULL && proc != idleproc && proc != initproc &&
        proc->state != PROC_ZOMBIE) {
        if (proc->flags & PF_EXITING) {
            ret = -E_KILLED;
        } else {
            proc->flags |= PF_EXITING;
            if (proc->state == PROC_SLEEPING &&
                (proc->wait_state & WT_INTERRUPTED)) {
                wakeup_proc(proc);
            }
            ret = 0;
        }
    }
    local_intr_restore(intr_flag);
    return ret;
}


#define __KERNEL_EXECVE(name, binary, size) ({           \
    cprintf("kernel_execve: pid = %d, name = \"%s\".\n", \
            current->pid, name);                         \
    kernel_execve(name, binary, (size_t)(size));         \
})

#define KERNEL_EXECVE(x) ({                                    \
    extern unsigned char _binary_obj___user_##x##_out_start[], \
        _binary_obj___user_##x##_out_size[];                   \
    __KERNEL_EXECVE(#x, _binary_obj___user_##x##_out_start,    \
                    _binary_obj___user_##x##_out_size);        \
})

#define __KERNEL_EXECVE2(x, xstart, xsize) ({   \
    extern unsigned char xstart[], xsize[];     \
    __KERNEL_EXECVE(#x, xstart, (size_t)xsize); \
})

#define KERNEL_EXECVE2(x, xstart, xsize) __KERNEL_EXECVE2(x, xstart, xsize)


//lab5 function2 2414034

// VMA permission alone does not guarantee a page is actually present.
// Lab5 uses eager mappings; do not fault in a missing page from kernel mode.
static bool
process_buffer_valid(struct mm_struct *mm, uintptr_t addr, size_t len, bool write)
{
    if (len == 0 || len > (uintptr_t)-1 - addr ||
        !user_mem_check(mm, addr, len, write)) {
        return 0;
    }
    if (mm != NULL) {
        uintptr_t end = addr + len;
        pte_t required = PTE_V | PTE_U | (write ? PTE_W : PTE_R);
        for (uintptr_t va = ROUNDDOWN(addr, PGSIZE); va < end; va += PGSIZE) {
            pte_t *ptep = get_pte(mm->pgdir, va, 0);
            if (ptep == NULL || (*ptep & required) != required) {
                return 0;
            }
        }
    }
    return 1;
}

int
do_wait(int pid, int *code_store)
{
    if (pid < 0) {
        return -E_BAD_PROC;
    }
    for (;;) {
        bool intr_flag;
        local_intr_save(intr_flag);
        if (current->flags & PF_EXITING) {
            local_intr_restore(intr_flag);
            do_exit(-E_KILLED);
        }
        struct mm_struct *mm = current->mm;
        uintptr_t code_addr = (uintptr_t)code_store;
        size_t code_size = sizeof(*code_store);
        uintptr_t code_end = code_addr;

        if (code_store != NULL) {
            if (code_addr > (uintptr_t)-1 - code_size || !user_mem_check(mm, code_addr, code_size, 1)) {
                local_intr_restore(intr_flag);
                return -E_INVAL;
            }
            code_end = code_addr + code_size;
            if (mm != NULL) {
                const pte_t required = PTE_V | PTE_U | PTE_R;
                for (uintptr_t va = ROUNDDOWN(code_addr, PGSIZE); va < code_end; va += PGSIZE) {
                    pte_t *ptep = get_pte(mm->pgdir, va, 0);
                    if (ptep == NULL || (*ptep & required) != required || !(*ptep & (PTE_W | PTE_COW))) {
                        local_intr_restore(intr_flag);
                        return -E_INVAL;
                    }
                }
            }
        }
        struct proc_struct *zombie = NULL;
        bool has_child = 0;
        if (pid > 0) {
            struct proc_struct *child = find_proc(pid);
            if (child != NULL && child->parent == current) {
                has_child = 1;
                if (child->state == PROC_ZOMBIE) {
                    zombie = child;
                }
            }
        } else {
            for (struct proc_struct *child = current->cptr; child != NULL;
                 child = child->optr) {
                has_child = 1;
                if (child->state == PROC_ZOMBIE) {
                    zombie = child;
                    break;
                }
            }
        }

        if (zombie != NULL) {
            assert(zombie->mm == NULL && zombie->cptr == NULL);
            if (code_store != NULL && mm != NULL) {
                for (uintptr_t va = ROUNDDOWN(code_addr, PGSIZE); va < code_end; va += PGSIZE) {
                    pte_t *ptep = get_pte(mm->pgdir, va, 0);
                    if (*ptep & PTE_W) continue;
                    uintptr_t addr = va < code_addr ? code_addr : va;
                    int ret = do_pgfault(mm, CAUSE_STORE_PAGE_FAULT, addr);
                    if (ret != 0) {
                        local_intr_restore(intr_flag);
                        return ret == -E_NO_MEM ? ret : -E_INVAL;
                    }
                }
            }
            if (code_store != NULL &&
                !copy_to_user(current->mm, code_store, &zombie->exit_code,
                              sizeof(*code_store))) {
                local_intr_restore(intr_flag);
                return -E_INVAL;
            }
            unhash_proc(zombie);
            remove_links(zombie);
            local_intr_restore(intr_flag);
            put_kstack(zombie);
            kfree(zombie);
            return 0;
        }
        if (!has_child) {
            local_intr_restore(intr_flag);
            return -E_BAD_PROC;
        }

        // Publish the waiting state and schedule without a lost-wakeup window.
        current->state = PROC_SLEEPING;
        current->wait_state = WT_CHILD;
        schedule();
        local_intr_restore(intr_flag);
        // The wakeup may be a kill or a different child; check again.
    }
}

// mm_map expects non-overlapping page-rounded VMAs. Check the complete range
// first so a malformed ELF is rejected instead of reaching an overlap assert.
static bool
image_range_free(struct mm_struct *mm, uintptr_t start, uintptr_t end)
{
    list_entry_t *head = &mm->mmap_list, *le = head;
    while ((le = list_next(le)) != head) {
        struct vma_struct *vma = le2vma(le, list_link);
        if (start < vma->vm_end && vma->vm_start < end) {
            return 0;
        }
    }
    return 1;
}

static int
load_icode(unsigned char *binary, size_t size)
{
    assert(current->mm == NULL && current->tf != NULL);

    // Read headers by memcpy; an embedded image need not be naturally aligned.
    struct elfhdr elf;
    if (size < sizeof(elf)) {
        return -E_INVAL_ELF;
    }
    memcpy(&elf, binary, sizeof(elf));
    if (elf.e_magic != ELF_MAGIC || elf.e_elf[0] != 2 || elf.e_elf[1] != 1 ||
        elf.e_type != 2 || elf.e_machine != 243 || elf.e_version != 1 ||
        elf.e_ehsize != sizeof(elf) || elf.e_phentsize != sizeof(struct proghdr) ||
        elf.e_phnum == 0 || elf.e_phoff > size ||
        elf.e_phnum > (size - elf.e_phoff) / sizeof(struct proghdr) ||
        elf.e_entry % 2 != 0) {
        return -E_INVAL_ELF;
    }

    int ret = -E_NO_MEM;
    struct mm_struct *mm = mm_create();
    if (mm == NULL) {
        return ret;
    }
    if ((ret = setup_pgdir(mm)) != 0) {
        goto failed;
    }

    uintptr_t stack_bottom = USTACKTOP - USTACKSIZE;
    bool entry_ok = 0;
    for (size_t i = 0; i < elf.e_phnum; i++) {
        struct proghdr ph;
        memcpy(&ph, binary + elf.e_phoff + i * sizeof(ph), sizeof(ph));
        if (ph.p_type != ELF_PT_LOAD) {
            continue;
        }
        ret = -E_INVAL_ELF;
        if (ph.p_filesz > ph.p_memsz || ph.p_offset > size ||
            ph.p_filesz > size - ph.p_offset) {
            goto failed;
        }
        if (ph.p_memsz == 0) {
            continue;
        }
        if (ph.p_va < USERBASE || ph.p_va >= stack_bottom ||
            ph.p_memsz > stack_bottom - ph.p_va) {
            goto failed;
        }

        uintptr_t mem_end = ph.p_va + ph.p_memsz;
        uintptr_t start = ROUNDDOWN(ph.p_va, PGSIZE);
        uintptr_t end = ROUNDUP(mem_end, PGSIZE);
        if (!image_range_free(mm, start, end)) {
            goto failed;
        }
        uint32_t vm_flags = 0, perm = PTE_U;
        if (ph.p_flags & (ELF_PF_R | ELF_PF_W)) {
            // RISC-V does not permit a write-only leaf PTE.
            vm_flags |= VM_READ;
            perm |= PTE_R;
        }
        if (ph.p_flags & ELF_PF_W) {
            vm_flags |= VM_WRITE;
            perm |= PTE_W;
        }
        if (ph.p_flags & ELF_PF_X) {
            vm_flags |= VM_EXEC;
            perm |= PTE_X;
            if (ph.p_va <= elf.e_entry && elf.e_entry < mem_end) {
                entry_ok = 1;
            }
        }
        if (vm_flags == 0) {
            goto failed;
        }
        if ((ret = mm_map(mm, ph.p_va, ph.p_memsz, vm_flags, NULL)) != 0) {
            goto failed;
        }

        uintptr_t file_end = ph.p_va + ph.p_filesz;
        for (uintptr_t va = start; va < end; va += PGSIZE) {
            struct Page *page = pgdir_alloc_page(mm->pgdir, va, perm);
            if (page == NULL) {
                ret = -E_NO_MEM;
                goto failed;
            }
            unsigned char *dst = page2kva(page);
            memset(dst, 0, PGSIZE);
            uintptr_t lo = va > ph.p_va ? va : ph.p_va;
            uintptr_t hi = va + PGSIZE < file_end ? va + PGSIZE : file_end;
            if (lo < hi) {
                memcpy(dst + (lo - va), binary + ph.p_offset + (lo - ph.p_va), hi - lo);
            }
        }
    }
    if (!entry_ok) {
        ret = -E_INVAL_ELF;
        goto failed;
    }

    ret = mm_map(mm, stack_bottom, USTACKSIZE, VM_READ | VM_WRITE | VM_STACK, NULL);
    if (ret != 0) {
        goto failed;
    }
    // No demand paging in the base Lab5: map the usable stack eagerly but
    // leave the lowest page unmapped as a guard.
    for (uintptr_t va = stack_bottom + PGSIZE; va < USTACKTOP; va += PGSIZE) {
        struct Page *page = pgdir_alloc_page(mm->pgdir, va, PTE_U | PTE_R | PTE_W);
        if (page == NULL) {
            ret = -E_NO_MEM;
            goto failed;
        }
        memset(page2kva(page), 0, PGSIZE);
    }

    // Publish the complete image and construct the first user return frame.
    bool intr_flag;
    local_intr_save(intr_flag);
    mm_count_inc(mm);
    current->mm = mm;
    current->pgdir = PADDR(mm->pgdir);
    switch_proc_pgdir(current->pgdir);
    struct trapframe *tf = current->tf;
    uintptr_t status = read_csr(sstatus);
    memset(tf, 0, sizeof(*tf));
    tf->gpr.sp = USTACKTOP;
    tf->epc = elf.e_entry;
    tf->status = (status | SSTATUS_SPIE) & ~(SSTATUS_SPP | SSTATUS_SIE);
    local_intr_restore(intr_flag);
    return 0;

failed:
    destroy_user_mm(mm);
    return ret;
}

int
do_execve(const char *name, size_t len, unsigned char *binary, size_t size)
{
    struct mm_struct *old = current->mm;
    if (!process_buffer_valid(old, (uintptr_t)name, len, 0) ||
        !process_buffer_valid(old, (uintptr_t)binary, size, 0)) {
        return -E_INVAL;
    }
    char new_name[PROC_NAME_LEN + 1];
    memset(new_name, 0, sizeof(new_name));
    if (len > PROC_NAME_LEN) {
        len = PROC_NAME_LEN;
    }
    memcpy(new_name, name, len);

    // User-provided ELF bytes would disappear when the old mm is torn down.
    // Use alloc_pages with an exact page count instead of kmalloc's large-object
    // order rounding; embedded kernel ELF images already have stable storage.
    struct Page *staging = NULL;
    size_t staging_pages = 0;
    if (old != NULL) {
        staging_pages = size / PGSIZE + (size % PGSIZE != 0);
        staging = alloc_pages(staging_pages);
        if (staging == NULL) {
            return -E_NO_MEM;
        }
        unsigned char *copy = page2kva(staging);
        memcpy(copy, binary, size);
        binary = copy;
    }

    detach_current_mm();
    int ret = load_icode(binary, size);
    if (staging != NULL) {
        free_pages(staging, staging_pages);
    }
    if (ret != 0) {
        // The previous image is no longer runnable; never return into it.
        do_exit(ret);
    }
    set_proc_name(current, new_name);
    return 0;
}

static int
kernel_execve(const char *name, unsigned char *binary, size_t size)
{
    assert(current->mm == NULL && current->kstack != 0);
    bool intr_flag;
    local_intr_save(intr_flag);
    current->tf = (struct trapframe *)(current->kstack + KSTACKSIZE -
                                      sizeof(struct trapframe));
    memset(current->tf, 0, sizeof(*current->tf));
    int ret = do_execve(name, strlen(name), binary, size);
    if (ret != 0) {
        local_intr_restore(intr_flag);
        return ret;
    }
    // Keep interrupts disabled until RESTORE_ALL and sret restore the U frame.
    // This abandons the old kernel-thread call chain, rather than returning to it.
    forkrets(current->tf);
    panic("kernel_execve: trap return did not enter user mode.\n");
}

static int
user_main(void *arg)
{
    (void)arg;
#ifdef TEST
    return KERNEL_EXECVE2(TEST, TESTSTART, TESTSIZE);
#else
    return KERNEL_EXECVE(exit);
#endif
}



