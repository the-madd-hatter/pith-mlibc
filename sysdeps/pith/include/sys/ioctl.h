#ifndef _SYS_IOCTL_H
#define _SYS_IOCTL_H

/* Minimal ioctl stub for Pith OS. Real ioctl support deferred to Phase 4+. */

#include <abi-bits/ioctls.h>

int ioctl(int fd, unsigned long request, ...);

#endif /* _SYS_IOCTL_H */
