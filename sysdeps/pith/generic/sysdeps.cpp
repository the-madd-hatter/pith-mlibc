/**
 * @file sysdeps.cpp
 * @brief Pith OS sysdep implementations for mlibc (plan 03-05).
 *
 * Routes POSIX calls through the Pith kernel ABI:
 *   - File I/O (open/read/write/close/lseek) → IPC to VFS server
 *   - Process lifecycle (fork/exec/exit/waitpid/getpid) → SVC directly
 *   - Memory mapping (sys_vm_map/sys_anon_allocate) → SYS_MMAP
 *   - sys_dup/sys_dup2/sys_pipe/sys_fcntl → ENOSYS (deferred to Phase 4)
 *
 * The VFS endpoint is looked up once via SYS_LOOKUP and cached.
 * A page-aligned static buffer (g_grant_buf) is used as the grant window:
 * SYS_GRANT_MEMORY maps it into the VFS server's address space so path
 * strings and file data can be transferred zero-copy per IPC call.
 *
 * @see abi/include/pith/syscall.h  — syscall numbers
 * @see abi/include/pith/vfs.h      — VFS IPC opcodes
 * @see docs/decisions/0017-ipc-model.md
 * @see docs/decisions/0020-syscall-abi.md
 */

#include <bits/ensure.h>
#include <mlibc/all-sysdeps.hpp>
#include <errno.h>
#include <stdint.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 * Pith ABI constants (mirrored from abi/include/pith/ to avoid pulling in
 * kernel headers into the mlibc build).
 * ---------------------------------------------------------------------------
 */

/* Syscall numbers (ADR-0020) */
#define PITH_SYS_DEBUG_WRITE       0U
#define PITH_SYS_SCHED_YIELD       1U
#define PITH_SYS_IPC_CALL          2U
#define PITH_SYS_IPC_RECV          3U
#define PITH_SYS_IPC_REPLY         4U
#define PITH_SYS_LOOKUP            7U
#define PITH_SYS_REGISTER          8U
#define PITH_SYS_ENDPOINT_BIND     9U
#define PITH_SYS_FORK             11U
#define PITH_SYS_PROCESS_REPLACE  12U
#define PITH_SYS_WAITPID          13U
#define PITH_SYS_EXIT             14U
#define PITH_SYS_GETPID           15U
#define PITH_SYS_GRANT_MEMORY     16U
#define PITH_SYS_MMAP             25U

/* VFS IPC opcodes (abi/include/pith/vfs.h) */
#define PITH_VFS_OP_OPEN      0U
#define PITH_VFS_OP_READ      1U
#define PITH_VFS_OP_WRITE     2U
#define PITH_VFS_OP_CLOSE     3U
#define PITH_VFS_OP_LSEEK     4U
#define PITH_VFS_OP_STAT      5U
#define PITH_VFS_OP_MKDIR     6U
#define PITH_VFS_OP_RMDIR     7U
#define PITH_VFS_OP_UNLINK    8U
#define PITH_VFS_OP_RENAME    9U
#define PITH_VFS_OP_OPENDIR  10U
#define PITH_VFS_OP_READDIR  11U
#define PITH_VFS_OP_CLOSEDIR 12U
#define PITH_VFS_OP_GETCWD   13U
#define PITH_VFS_OP_CHDIR    14U
#define PITH_VFS_OP_EXEC     16U

/* mmap flags */
#define PITH_MAP_PRIVATE   0x02U
#define PITH_MAP_ANONYMOUS 0x20U
#define PITH_PROT_READ     0x01U
#define PITH_PROT_WRITE    0x02U

/* IPC message (four 64-bit words) */
struct pith_ipc_msg {
    uint64_t w[4];
};

/* Grant window size: one page for path strings and file data. */
#define PITH_GRANT_BUF_SIZE 4096U

/* ---------------------------------------------------------------------------
 * Low-level SVC wrapper
 *
 * AArch64 SVC ABI (ADR-0020):
 *   - Syscall number in x8
 *   - Arguments in x0–x5
 *   - Return value in x0 (int64_t result, negative on POSIX error)
 *   - Errno in x1 (0 on success, POSIX errno on failure)
 *
 * Returns: negative errno on error, non-negative result on success.
 * ---------------------------------------------------------------------------
 */

static inline int64_t
pith_svc0(uint64_t nr)
{
    register uint64_t x0 __asm__("x0") = 0U;
    register uint64_t x8 __asm__("x8") = nr;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8) : "x1", "memory");
    return (int64_t)x0;
}

static inline int64_t
pith_svc1(uint64_t nr, uint64_t a0)
{
    register uint64_t x0 __asm__("x0") = a0;
    register uint64_t x1 __asm__("x1") = 0U;
    register uint64_t x8 __asm__("x8") = nr;
    __asm__ volatile("svc #0" : "+r"(x0), "+r"(x1) : "r"(x8) : "memory");
    return (x1 == 0U) ? (int64_t)x0 : -(int64_t)x1;
}

static inline int64_t
pith_svc2(uint64_t nr, uint64_t a0, uint64_t a1)
{
    register uint64_t x0 __asm__("x0") = a0;
    register uint64_t x1 __asm__("x1") = a1;
    register uint64_t x8 __asm__("x8") = nr;
    __asm__ volatile("svc #0" : "+r"(x0), "+r"(x1) : "r"(x8) : "memory");
    return (x1 == 0U) ? (int64_t)x0 : -(int64_t)x1;
}

static inline int64_t
pith_svc3(uint64_t nr, uint64_t a0, uint64_t a1, uint64_t a2)
{
    register uint64_t x0 __asm__("x0") = a0;
    register uint64_t x1 __asm__("x1") = a1;
    register uint64_t x2 __asm__("x2") = a2;
    register uint64_t x8 __asm__("x8") = nr;
    __asm__ volatile("svc #0" : "+r"(x0), "+r"(x1), "+r"(x2) : "r"(x8) : "memory");
    return (x1 == 0U) ? (int64_t)x0 : -(int64_t)x1;
}

static inline int64_t
pith_svc4(uint64_t nr, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3)
{
    register uint64_t x0 __asm__("x0") = a0;
    register uint64_t x1 __asm__("x1") = a1;
    register uint64_t x2 __asm__("x2") = a2;
    register uint64_t x3 __asm__("x3") = a3;
    register uint64_t x8 __asm__("x8") = nr;
    __asm__ volatile("svc #0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3) : "r"(x8) : "memory");
    return (x1 == 0U) ? (int64_t)x0 : -(int64_t)x1;
}

static inline int64_t
pith_svc6(uint64_t nr, uint64_t a0, uint64_t a1, uint64_t a2,
          uint64_t a3, uint64_t a4, uint64_t a5)
{
    register uint64_t x0 __asm__("x0") = a0;
    register uint64_t x1 __asm__("x1") = a1;
    register uint64_t x2 __asm__("x2") = a2;
    register uint64_t x3 __asm__("x3") = a3;
    register uint64_t x4 __asm__("x4") = a4;
    register uint64_t x5 __asm__("x5") = a5;
    register uint64_t x8 __asm__("x8") = nr;
    __asm__ volatile("svc #0"
                     : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3), "+r"(x4), "+r"(x5)
                     : "r"(x8)
                     : "memory");
    return (x1 == 0U) ? (int64_t)x0 : -(int64_t)x1;
}

/* ---------------------------------------------------------------------------
 * IPC wrappers (SYS_IPC_CALL, SYS_IPC_REPLY)
 * ---------------------------------------------------------------------------
 */

static inline int64_t
pith_ipc_call(uint32_t ep, const struct pith_ipc_msg *send, struct pith_ipc_msg *recv)
{
    register uint64_t x0 __asm__("x0") = (uint64_t)ep;
    register uint64_t x1 __asm__("x1") = (uint64_t)(uintptr_t)send;
    register uint64_t x2 __asm__("x2") = (uint64_t)(uintptr_t)recv;
    register uint64_t x3 __asm__("x3") = UINT64_MAX; /* no deadline */
    register uint64_t x8 __asm__("x8") = PITH_SYS_IPC_CALL;
    __asm__ volatile("svc #0"
                     : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3)
                     : "r"(x8)
                     : "memory");
    return (int64_t)x0;
}

/* ---------------------------------------------------------------------------
 * VFS endpoint state
 *
 * g_vfs_ep_token: cached capability token for the VFS endpoint.
 * g_grant_buf:    page-aligned 4 KiB buffer shared with the VFS server.
 * g_grant_active: true once SYS_GRANT_MEMORY has been called.
 *
 * All globals are zero-initialized in BSS — g_vfs_ep_token == 0 means
 * "not yet looked up".
 * ---------------------------------------------------------------------------
 */

static uint32_t g_vfs_ep_token = 0U;

/* Page-aligned grant window buffer — mapped into VFS server via SYS_GRANT_MEMORY. */
static uint8_t g_grant_buf[PITH_GRANT_BUF_SIZE] __attribute__((aligned(PITH_GRANT_BUF_SIZE)));

static bool g_grant_active = false;

/**
 * @brief Return the VFS endpoint token, looking it up (and establishing the
 *        grant window) on first call.
 */
static uint32_t
vfs_token(void)
{
    if (g_vfs_ep_token != 0U) {
        return g_vfs_ep_token;
    }

    /* Block until the VFS server registers its endpoint. */
    int64_t tok = pith_svc2(PITH_SYS_LOOKUP,
                             (uint64_t)(uintptr_t)"vfs",
                             UINT64_MAX);
    if (tok < 0) {
        return 0U;
    }
    g_vfs_ep_token = (uint32_t)tok;

    if (!g_grant_active) {
        /* Establish a shared grant: map g_grant_buf into the VFS server's
         * address space (SYS_GRANT_MEMORY).  The VFS server uses this page
         * as its grant_window for path strings and file data. */
        pith_svc3(PITH_SYS_GRANT_MEMORY,
                  (uint64_t)g_vfs_ep_token,
                  (uint64_t)(uintptr_t)g_grant_buf,
                  1U);
        g_grant_active = true;
    }

    return g_vfs_ep_token;
}

/**
 * @brief Copy at most n bytes of src into dst, always NUL-terminating dst.
 */
static void
pith_strncpy(char *dst, const char *src, size_t n)
{
    size_t i = 0U;
    while (i < n - 1U && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

/* ---------------------------------------------------------------------------
 * mlibc sysdep implementations
 * ---------------------------------------------------------------------------
 */

namespace mlibc {

/* --- Console / debug --- */

void
sys_libc_log(const char *message)
{
    if (!message) {
        return;
    }
    size_t len = 0U;
    while (message[len] != '\0') {
        len++;
    }
    pith_svc2(PITH_SYS_DEBUG_WRITE,
              (uint64_t)(uintptr_t)message,
              (uint64_t)len);
}

[[noreturn]] void
sys_libc_panic()
{
    sys_libc_log("mlibc: panic");
    sys_exit(1);
}

/* --- Process lifecycle --- */

[[noreturn]] void
sys_exit(int status)
{
    pith_svc1(PITH_SYS_EXIT, (uint64_t)(uint32_t)status);
    __builtin_unreachable();
}

int
sys_fork(pid_t *child)
{
    int64_t r = pith_svc0(PITH_SYS_FORK);
    if (r < 0) {
        return (int)(-r);
    }
    *child = (pid_t)r;
    return 0;
}

int
sys_execve(const char *path, char *const argv[], char *const envp[])
{
    /* Route exec through VFS server: VFS_OP_EXEC reads the ELF and calls
     * sys_process_replace to replace the calling process's image. */
    uint32_t ep = vfs_token();
    if (ep == 0U) {
        return ENOSYS;
    }

    /* Copy path into grant window for the VFS server to read. */
    pith_strncpy((char *)g_grant_buf, path, PITH_GRANT_BUF_SIZE);

    struct pith_ipc_msg send_msg = {};
    struct pith_ipc_msg recv_msg = {};
    send_msg.w[0] = (uint64_t)PITH_VFS_OP_EXEC;

    /* argc/argv/envp are not forwarded in Phase 3 (no process args). */
    (void)argv;
    (void)envp;

    int64_t r = pith_ipc_call(ep, &send_msg, &recv_msg);
    if (r < 0) {
        return (int)(-r);
    }
    if (recv_msg.w[1] != 0U) {
        return (int)recv_msg.w[1];
    }
    /* exec succeeded: process image replaced, this path is not reached. */
    __builtin_unreachable();
}

int
sys_waitpid(pid_t pid, int *status, int flags, struct rusage *ru, pid_t *ret_pid)
{
    /* Phase 3: sys_waitpid returns EAGAIN for blocking calls.
     * Full wait-channel blocking is deferred to Phase 4 (ADR-0024). */
    (void)ru;
    int64_t r = pith_svc3(PITH_SYS_WAITPID,
                           (uint64_t)(int64_t)pid,
                           (uint64_t)(uintptr_t)status,
                           (uint64_t)(uint32_t)flags);
    if (r < 0) {
        return (int)(-r);
    }
    *ret_pid = (pid_t)r;
    return 0;
}

pid_t
sys_getpid()
{
    int64_t r = pith_svc0(PITH_SYS_GETPID);
    return (r >= 0) ? (pid_t)r : (pid_t)0;
}

/* --- Memory mapping ---
 *
 * CRITICAL: mlibc's malloc() calls sys_vm_map / sys_anon_allocate to obtain
 * heap pages. Both must route to SYS_MMAP. Without these, any mlibc-linked
 * binary crashes on the first heap allocation.
 */

int
sys_vm_map(void *hint, size_t size, int prot, int flags, int fd, off_t offset, void **window)
{
    int64_t r = pith_svc6(PITH_SYS_MMAP,
                           (uint64_t)(uintptr_t)hint,
                           (uint64_t)size,
                           (uint64_t)(uint32_t)prot,
                           (uint64_t)(uint32_t)flags,
                           (uint64_t)(int64_t)fd,
                           (uint64_t)(int64_t)offset);
    if (r < 0) {
        return (int)(-r);
    }
    *window = (void *)(uintptr_t)r;
    return 0;
}

int
sys_vm_unmap(void *pointer, size_t size)
{
    /* Phase 3: munmap not yet implemented; return success to avoid crashing.
     * Memory will leak until Phase 4 adds a proper munmap handler. */
    (void)pointer;
    (void)size;
    return 0;
}

int
sys_anon_allocate(size_t size, void **pointer)
{
    /* Round up to page boundary. */
    size_t aligned = (size + 4095U) & ~(size_t)4095U;
    return sys_vm_map(nullptr, aligned,
                      (int)(PITH_PROT_READ | PITH_PROT_WRITE),
                      (int)(PITH_MAP_ANONYMOUS | PITH_MAP_PRIVATE),
                      -1, 0, pointer);
}

int
sys_anon_free(void *pointer, size_t size)
{
    return sys_vm_unmap(pointer, size);
}

/* --- Thread-control block (single-threaded Phase 3) --- */

int
sys_tcb_set(void *pointer)
{
    /* Write the TCB pointer to TPIDR_EL0 (user-accessible on AArch64).
     * mlibc's RTLD calls this during initialization with its own Tcb
     * allocation.  All subsequent TLS accesses go through TPIDR_EL0. */
    __asm__ volatile("msr tpidr_el0, %0" :: "r"(pointer) : "memory");
    return 0;
}

int
sys_futex_tid()
{
    /* Phase 3: single-threaded.  Return 1 as a stable non-zero TID so
     * mlibc's FutexLockImpl owner checks pass (owner == this_tid). */
    return 1;
}

/* --- Futex (Phase 4 threading) --- */

int
sys_futex_wait(int *pointer, int expected, const struct timespec *time)
{
    /* Deferred to Phase 4 (threading). Single-threaded Phase 3 never blocks. */
    (void)pointer;
    (void)expected;
    (void)time;
    return 0;
}

int
sys_futex_wake(int *pointer)
{
    /* Deferred to Phase 4 (threading). */
    (void)pointer;
    return 0;
}

/* --- File I/O --- */

int
sys_open(const char *path, int flags, mode_t mode, int *fd)
{
    uint32_t ep = vfs_token();
    if (ep == 0U) {
        return ENOSYS;
    }

    /* Copy path into grant window. */
    pith_strncpy((char *)g_grant_buf, path, PITH_GRANT_BUF_SIZE);

    struct pith_ipc_msg send_msg = {};
    struct pith_ipc_msg recv_msg = {};
    send_msg.w[0] = (uint64_t)PITH_VFS_OP_OPEN;
    send_msg.w[1] = (uint64_t)(uint32_t)flags;
    send_msg.w[2] = (uint64_t)(uint32_t)mode;

    int64_t r = pith_ipc_call(ep, &send_msg, &recv_msg);
    if (r < 0) {
        return (int)(-r);
    }
    if (recv_msg.w[1] != 0U) {
        return (int)(uint32_t)recv_msg.w[1];
    }
    *fd = (int)(uint32_t)recv_msg.w[0];
    return 0;
}

int
sys_read(int fd, void *buf, size_t count, ssize_t *bytes_read)
{
    uint32_t ep = vfs_token();
    if (ep == 0U) {
        return ENOSYS;
    }

    /* Clamp to grant window size. */
    if (count > PITH_GRANT_BUF_SIZE) {
        count = PITH_GRANT_BUF_SIZE;
    }

    struct pith_ipc_msg send_msg = {};
    struct pith_ipc_msg recv_msg = {};
    send_msg.w[0] = (uint64_t)PITH_VFS_OP_READ;
    send_msg.w[1] = (uint64_t)(uint32_t)fd;
    send_msg.w[2] = (uint64_t)count;

    int64_t r = pith_ipc_call(ep, &send_msg, &recv_msg);
    if (r < 0) {
        return (int)(-r);
    }
    if (recv_msg.w[1] != 0U) {
        return (int)(uint32_t)recv_msg.w[1];
    }

    ssize_t n = (ssize_t)(uint32_t)recv_msg.w[0];
    /* Copy data from grant window into caller's buffer. */
    if (n > 0) {
        __builtin_memcpy(buf, g_grant_buf, (size_t)n);
    }
    *bytes_read = n;
    return 0;
}

int
sys_write(int fd, const void *buf, size_t count, ssize_t *bytes_written)
{
    uint32_t ep = vfs_token();
    if (ep == 0U) {
        return ENOSYS;
    }

    /* Clamp to grant window size. */
    if (count > PITH_GRANT_BUF_SIZE) {
        count = PITH_GRANT_BUF_SIZE;
    }

    /* Copy data into grant window for the VFS server to read. */
    __builtin_memcpy(g_grant_buf, buf, count);

    struct pith_ipc_msg send_msg = {};
    struct pith_ipc_msg recv_msg = {};
    send_msg.w[0] = (uint64_t)PITH_VFS_OP_WRITE;
    send_msg.w[1] = (uint64_t)(uint32_t)fd;
    send_msg.w[2] = (uint64_t)count;

    int64_t r = pith_ipc_call(ep, &send_msg, &recv_msg);
    if (r < 0) {
        return (int)(-r);
    }
    if (recv_msg.w[1] != 0U) {
        return (int)(uint32_t)recv_msg.w[1];
    }
    *bytes_written = (ssize_t)(uint32_t)recv_msg.w[0];
    return 0;
}

int
sys_close(int fd)
{
    uint32_t ep = vfs_token();
    if (ep == 0U) {
        return ENOSYS;
    }

    struct pith_ipc_msg send_msg = {};
    struct pith_ipc_msg recv_msg = {};
    send_msg.w[0] = (uint64_t)PITH_VFS_OP_CLOSE;
    send_msg.w[1] = (uint64_t)(uint32_t)fd;

    int64_t r = pith_ipc_call(ep, &send_msg, &recv_msg);
    if (r < 0) {
        return (int)(-r);
    }
    if (recv_msg.w[1] != 0U) {
        return (int)(uint32_t)recv_msg.w[1];
    }
    return 0;
}

int
sys_seek(int fd, off_t offset, int whence, off_t *new_offset)
{
    uint32_t ep = vfs_token();
    if (ep == 0U) {
        return ENOSYS;
    }

    struct pith_ipc_msg send_msg = {};
    struct pith_ipc_msg recv_msg = {};
    send_msg.w[0] = (uint64_t)PITH_VFS_OP_LSEEK;
    send_msg.w[1] = (uint64_t)(uint32_t)fd;
    send_msg.w[2] = (uint64_t)(int64_t)offset;
    send_msg.w[3] = (uint64_t)(uint32_t)whence;

    int64_t r = pith_ipc_call(ep, &send_msg, &recv_msg);
    if (r < 0) {
        return (int)(-r);
    }
    if (recv_msg.w[1] != 0U) {
        return (int)(uint32_t)recv_msg.w[1];
    }
    *new_offset = (off_t)(int64_t)recv_msg.w[0];
    return 0;
}

int
sys_isatty(int fd)
{
    /* Phase 3: no TTY support. All FDs are regular files. */
    (void)fd;
    return ENOTTY;
}

/* --- sys_stat --- */

int
sys_stat(fsfd_target fsfdt, int fd, const char *path, int flags, struct stat *statbuf)
{
    uint32_t ep = vfs_token();
    if (ep == 0U) {
        return ENOSYS;
    }

    (void)flags;

    /* For fd-based stat, put fd in the message; for path-based, copy path. */
    if (fsfdt == fsfd_target::path || fsfdt == fsfd_target::fd_path) {
        if (!path) {
            return EINVAL;
        }
        pith_strncpy((char *)g_grant_buf, path, PITH_GRANT_BUF_SIZE);
    }

    struct pith_ipc_msg send_msg = {};
    struct pith_ipc_msg recv_msg = {};
    send_msg.w[0] = (uint64_t)PITH_VFS_OP_STAT;
    send_msg.w[1] = (fsfdt == fsfd_target::fd) ? (uint64_t)(uint32_t)fd : UINT64_MAX;

    int64_t r = pith_ipc_call(ep, &send_msg, &recv_msg);
    if (r < 0) {
        return (int)(-r);
    }
    if (recv_msg.w[1] != 0U) {
        return (int)(uint32_t)recv_msg.w[1];
    }

    /* The VFS server writes a minimal stat into the grant window. */
    __builtin_memcpy(statbuf, g_grant_buf, sizeof(*statbuf));
    return 0;
}

/* --- Directory operations --- */

int
sys_openat(int dirfd, const char *path, int flags, mode_t mode, int *fd)
{
    /* Phase 3: only absolute paths supported. Ignore dirfd. */
    (void)dirfd;
    return sys_open(path, flags, mode, fd);
}

int
sys_open_dir(const char *path, int *handle)
{
    uint32_t ep = vfs_token();
    if (ep == 0U) {
        return ENOSYS;
    }

    pith_strncpy((char *)g_grant_buf, path, PITH_GRANT_BUF_SIZE);

    struct pith_ipc_msg send_msg = {};
    struct pith_ipc_msg recv_msg = {};
    send_msg.w[0] = (uint64_t)PITH_VFS_OP_OPENDIR;

    int64_t r = pith_ipc_call(ep, &send_msg, &recv_msg);
    if (r < 0) {
        return (int)(-r);
    }
    if (recv_msg.w[1] != 0U) {
        return (int)(uint32_t)recv_msg.w[1];
    }
    *handle = (int)(uint32_t)recv_msg.w[0];
    return 0;
}

int
sys_read_entries(int handle, void *buffer, size_t max_size, size_t *bytes_read)
{
    uint32_t ep = vfs_token();
    if (ep == 0U) {
        return ENOSYS;
    }

    if (max_size > PITH_GRANT_BUF_SIZE) {
        max_size = PITH_GRANT_BUF_SIZE;
    }

    struct pith_ipc_msg send_msg = {};
    struct pith_ipc_msg recv_msg = {};
    send_msg.w[0] = (uint64_t)PITH_VFS_OP_READDIR;
    send_msg.w[1] = (uint64_t)(uint32_t)handle;
    send_msg.w[2] = (uint64_t)max_size;

    int64_t r = pith_ipc_call(ep, &send_msg, &recv_msg);
    if (r < 0) {
        return (int)(-r);
    }
    if (recv_msg.w[1] != 0U) {
        return (int)(uint32_t)recv_msg.w[1];
    }
    size_t n = (size_t)(uint32_t)recv_msg.w[0];
    if (n > 0U) {
        __builtin_memcpy(buffer, g_grant_buf, n);
    }
    *bytes_read = n;
    return 0;
}

/* --- Deferred stubs (Phase 4: pipe/dup/fcntl for shell) --- */

int
sys_dup(int fd, int flags, int *newfd)
{
    /* Deferred to Phase 4 (shell needs dup). */
    (void)fd;
    (void)flags;
    (void)newfd;
    return ENOSYS;
}

int
sys_dup2(int fd, int flags, int newfd)
{
    /* Deferred to Phase 4 (shell needs dup2). */
    (void)fd;
    (void)flags;
    (void)newfd;
    return ENOSYS;
}

int
sys_pipe(int *rd, int *wr, int flags)
{
    /* Deferred to Phase 4 (shell needs pipe). */
    (void)rd;
    (void)wr;
    (void)flags;
    return ENOSYS;
}

int
sys_fcntl(int fd, int request, va_list args, int *result)
{
    /* Deferred to Phase 4 (shell needs fcntl). */
    (void)fd;
    (void)request;
    (void)args;
    (void)result;
    return ENOSYS;
}

/* --- mkdir / unlink / rename --- */

int
sys_mkdir(const char *path, mode_t mode)
{
    uint32_t ep = vfs_token();
    if (ep == 0U) {
        return ENOSYS;
    }

    pith_strncpy((char *)g_grant_buf, path, PITH_GRANT_BUF_SIZE);

    struct pith_ipc_msg send_msg = {};
    struct pith_ipc_msg recv_msg = {};
    send_msg.w[0] = (uint64_t)PITH_VFS_OP_MKDIR;
    send_msg.w[1] = (uint64_t)(uint32_t)mode;

    int64_t r = pith_ipc_call(ep, &send_msg, &recv_msg);
    if (r < 0) {
        return (int)(-r);
    }
    if (recv_msg.w[1] != 0U) {
        return (int)(uint32_t)recv_msg.w[1];
    }
    return 0;
}

int
sys_unlinkat(int dirfd, const char *path, int flags)
{
    uint32_t ep = vfs_token();
    if (ep == 0U) {
        return ENOSYS;
    }

    /* Phase 3: ignore dirfd and flags — absolute paths only. */
    (void)dirfd;
    (void)flags;

    pith_strncpy((char *)g_grant_buf, path, PITH_GRANT_BUF_SIZE);

    struct pith_ipc_msg send_msg = {};
    struct pith_ipc_msg recv_msg = {};
    send_msg.w[0] = (uint64_t)PITH_VFS_OP_UNLINK;

    int64_t r = pith_ipc_call(ep, &send_msg, &recv_msg);
    if (r < 0) {
        return (int)(-r);
    }
    if (recv_msg.w[1] != 0U) {
        return (int)(uint32_t)recv_msg.w[1];
    }
    return 0;
}

int
sys_rename(const char *old_path, const char *new_path)
{
    uint32_t ep = vfs_token();
    if (ep == 0U) {
        return ENOSYS;
    }

    /* Pack both paths into grant window: [old\0new\0]. */
    size_t old_len = __builtin_strlen(old_path);
    if (old_len + 1U >= PITH_GRANT_BUF_SIZE) {
        return ENAMETOOLONG;
    }
    __builtin_memcpy(g_grant_buf, old_path, old_len + 1U);
    size_t new_off = old_len + 1U;
    pith_strncpy((char *)(g_grant_buf + new_off), new_path,
                 PITH_GRANT_BUF_SIZE - new_off);

    struct pith_ipc_msg send_msg = {};
    struct pith_ipc_msg recv_msg = {};
    send_msg.w[0] = (uint64_t)PITH_VFS_OP_RENAME;
    send_msg.w[1] = (uint64_t)new_off; /* offset of new_path in grant window */

    int64_t r = pith_ipc_call(ep, &send_msg, &recv_msg);
    if (r < 0) {
        return (int)(-r);
    }
    if (recv_msg.w[1] != 0U) {
        return (int)(uint32_t)recv_msg.w[1];
    }
    return 0;
}

/* --- getcwd / chdir --- */

int
sys_getcwd(char *buf, size_t size)
{
    uint32_t ep = vfs_token();
    if (ep == 0U) {
        return ENOSYS;
    }

    struct pith_ipc_msg send_msg = {};
    struct pith_ipc_msg recv_msg = {};
    send_msg.w[0] = (uint64_t)PITH_VFS_OP_GETCWD;

    int64_t r = pith_ipc_call(ep, &send_msg, &recv_msg);
    if (r < 0) {
        return (int)(-r);
    }
    if (recv_msg.w[1] != 0U) {
        return (int)(uint32_t)recv_msg.w[1];
    }

    pith_strncpy(buf, (const char *)g_grant_buf, size);
    return 0;
}

int
sys_chdir(const char *path)
{
    uint32_t ep = vfs_token();
    if (ep == 0U) {
        return ENOSYS;
    }

    pith_strncpy((char *)g_grant_buf, path, PITH_GRANT_BUF_SIZE);

    struct pith_ipc_msg send_msg = {};
    struct pith_ipc_msg recv_msg = {};
    send_msg.w[0] = (uint64_t)PITH_VFS_OP_CHDIR;

    int64_t r = pith_ipc_call(ep, &send_msg, &recv_msg);
    if (r < 0) {
        return (int)(-r);
    }
    if (recv_msg.w[1] != 0U) {
        return (int)(uint32_t)recv_msg.w[1];
    }
    return 0;
}

/* --- Clock (Phase 4: implement SYS_CLOCK_GET when scheduler exposes timer) --- */

int
sys_clock_get(int clock, time_t *secs, long *nanos)
{
    /*
     * Phase 3 stub: return zero time.
     * Phase 4 will route this to a SYS_CLOCK_GET syscall that reads
     * CNTPCT_EL0 via the kernel and converts to wall/monotonic time.
     */
    (void)clock;
    *secs  = 0;
    *nanos = 0;
    return 0;
}

} /* namespace mlibc */
