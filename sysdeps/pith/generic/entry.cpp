/**
 * @file entry.cpp
 * @brief mlibc entry point for Pith OS (plan 03-05).
 *
 * Called from crt1.S with:
 *   x0 = pointer to argc on the kernel-prepared stack
 *   x1 = pointer to main function
 *
 * Sets up the C library state via __dlapi_enter and then calls main().
 */

#include <stdint.h>
#include <stdlib.h>
#include <bits/ensure.h>
#include <mlibc/elf/startup.h>

extern "C" void __dlapi_enter(uintptr_t *);

extern char **environ;

extern "C" void
__mlibc_entry(uintptr_t *entry_stack, int (*main_fn)(int argc, char *argv[], char *env[]))
{
    __dlapi_enter(entry_stack);
    auto result = main_fn(mlibc::entry_stack.argc, mlibc::entry_stack.argv, environ);
    exit(result);
}
