#ifndef _ABIBITS_LIMITS_H
#define _ABIBITS_LIMITS_H

/* Maximum length of a hostname. */
#define HOST_NAME_MAX 255

/* Maximum number of simultaneously open files per process. */
#define OPEN_MAX 64

/* Maximum number of bytes in a file name component. */
#define NAME_MAX 255

/* Maximum length of a full path name. */
#define PATH_MAX 4096

/* Niceness range. */
#define NZERO 20

/* Maximum number of iovec entries for readv/writev. */
#define IOV_MAX 1024

#endif /* _ABIBITS_LIMITS_H */
