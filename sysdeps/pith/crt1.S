/* crt1.S -- AArch64 C runtime entry for Pith OS (plan 03-05).
 *
 * The kernel sets up the stack with argc/argv/envp/auxv at _start.
 * We pass sp (pointer to argc on stack) and the main function pointer
 * to __mlibc_entry, which sets up the C library and calls main().
 */
    .section .text
    .global _start
    .type   _start, %function
_start:
    /* x0 = sp (pointer to argc on stack) */
    mov     x0, sp
    /* x1 = address of main function */
    adrp    x1, main
    add     x1, x1, :lo12:main
    bl      __mlibc_entry
    /* __mlibc_entry calls exit() and does not return. */
1:  mov     x8, #1          /* SYS_SCHED_YIELD */
    svc     #0
    b       1b
    .size   _start, . - _start
