
#include <ulib.h>
#include <stdio.h>

// Global variables are placed in the user data area.
// volatile prevents the compiler from eliminating memory accesses.
volatile int cow_value = 100;
volatile int nested_value = 500;
volatile int parent_first_value = 1000;
volatile int kernel_write_status = -1;

void __attribute__((noinline, aligned(4)))
cow_readonly_target(void)
{
    asm volatile("nop");
}


int main(void)
{
    int pid;
    int gpid;
    int code;

    cprintf("COW test start\n");

    // ------------------------------------------------
    // Test 1: Child writes to a shared page.
    // ------------------------------------------------

    pid = fork();
    assert(pid >= 0);

    if (pid == 0)
    {
        assert(cow_value == 100);

        cow_value = 200;
        assert(cow_value == 200);

        // Repeated writes should not trigger another COW.
        cow_value = 201;
        assert(cow_value == 201);

        cprintf("child: cow_value = %d\n", cow_value);
        exit(11);
    }

    assert(cow_value == 100);

    code = 0;
    assert(waitpid(pid, &code) == 0);
    assert(code == 11);

    // Child's modification must not affect the parent.
    assert(cow_value == 100);

    cprintf("test 1 passed: child write isolation\n");


    // ------------------------------------------------
    // Test 2: Parent writes after child has detached.
    // The old page should have ref == 1.
    // ------------------------------------------------

    cow_value = 300;
    assert(cow_value == 300);

    // No additional COW should happen.
    cow_value = 301;
    assert(cow_value == 301);

    cprintf("test 2 passed: exclusive page reuse\n");


    // ------------------------------------------------
    // Test 3: Child exits without writing.
    // Parent should become the only page owner.
    // ------------------------------------------------

    pid = fork();
    assert(pid >= 0);

    if (pid == 0)
    {
        assert(cow_value == 301);
        exit(12);
    }

    code = 0;
    assert(waitpid(pid, &code) == 0);
    assert(code == 12);

    // The parent should restore write permission directly.
    cow_value = 400;
    assert(cow_value == 400);

    cprintf("test 3 passed: fork without write\n");


    // ------------------------------------------------
    // Test 4: Nested fork.
    // Parent -> Child -> Grandchild.
    // ------------------------------------------------

    pid = fork();
    assert(pid >= 0);

    if (pid == 0)
    {
        gpid = fork();
        assert(gpid >= 0);

        if (gpid == 0)
        {
            nested_value = 700;
            assert(nested_value == 700);

            // Repeated writes on the private page.
            nested_value = 701;
            assert(nested_value == 701);

            cprintf("grandchild: nested_value = %d\n",
                    nested_value);

            exit(13);
        }

        code = 0;
        assert(waitpid(gpid, &code) == 0);
        assert(code == 13);

        // Grandchild's write must not affect its parent.
        assert(nested_value == 500);

        nested_value = 600;
        assert(nested_value == 600);

        exit(14);
    }

    code = 0;
    assert(waitpid(pid, &code) == 0);
    assert(code == 14);

    // Neither child nor grandchild should affect the original parent.
    assert(nested_value == 500);

    cprintf("test 4 passed: nested fork isolation\n");


    // ------------------------------------------------
    // Test 5: Parent writes first while child is alive.
    // ------------------------------------------------

    pid = fork();
    assert(pid >= 0);

    if (pid == 0)
    {
        // Give the parent an opportunity to perform its write.
        yield();

        // The parent must not modify the child's shared data.
        assert(parent_first_value == 1000);

        cprintf("child: parent-first isolation passed\n");
        exit(15);
    }

    // The child is still alive and holds the original page.
    parent_first_value = 1100;

    assert(parent_first_value == 1100);

    code = 0;
    assert(waitpid(pid, &code) == 0);
    assert(code == 15);

    assert(parent_first_value == 1100);

    cprintf("test 5 passed: parent-first COW\n");

    // ------------------------------------------------
    // Test 6: Writing to an original readonly code page.
    // The child must not obtain write permission through COW.
    // ------------------------------------------------

    pid = fork();
    assert(pid >= 0);

    if (pid == 0)
    {
        volatile uint32_t *code_page =
            (volatile uint32_t *)(uintptr_t)cow_readonly_target;

        cprintf("readonly test: attempting code page write\n");

        // This store must trigger an unrecoverable user page fault.
        *code_page = 0x12345678;

        // Reaching here means the readonly protection failed.
        exit(99);
    }

    code = 99;
    assert(waitpid(pid, &code) == 0);

    // The child must be terminated by the invalid write,
    // not by the explicit exit(99) above.
    assert(code != 99);

    cprintf("test 6 passed: readonly page protection\n");


    // ------------------------------------------------
    // Test 7: Kernel writes to a user COW page.
    // waitpid() stores the child exit code into user memory.
    // Another child keeps the target data page shared.
    // ------------------------------------------------

    int keeper_pid;
    int exiting_pid;

    // Create a child that keeps sharing the parent's data page, then
    // verifies that the kernel write in parent did not affect its copy.
    keeper_pid = fork();
    assert(keeper_pid >= 0);

    if (keeper_pid == 0)
    {
        for (int i = 0; i < 20; i++)
        {
            yield();
        }
        // Parent's waitpid() wrote 42 into its own COW copy; child must still see -1.
        assert(kernel_write_status == -1);
        exit(77);
    }

    // Create another child that exits immediately.
    exiting_pid = fork();
    assert(exiting_pid >= 0);

    if (exiting_pid == 0)
    {
        exit(42);
    }

    // The kernel writes the child's exit code into a user COW address.
    // keeper_pid is still alive and retains the shared data page.
    assert(waitpid(exiting_pid, (int *)&kernel_write_status) == 0);
    assert(kernel_write_status == 42);

    // Wait for keeper_pid to verify isolation and exit cleanly.
    code = 0;
    assert(waitpid(keeper_pid, &code) == 0);
    assert(code == 77);
    cprintf("test 7 passed: kernel-mode COW write & isolation\n");

    cprintf("cowtest pass!\n");

    return 0;
}
