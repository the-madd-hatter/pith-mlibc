#include <errno.h>
#include <sys/ioctl.h>
#include <stdarg.h>

/* Stub ioctl for Pith OS. Real implementation deferred to Phase 4 (terminal I/O). */
int ioctl(int fd, unsigned long request, ...)
{
    (void)fd;
    (void)request;
    errno = ENOSYS;
    return -1;
}
