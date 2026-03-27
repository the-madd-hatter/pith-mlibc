#ifndef _ABIBITS_VM_FLAGS_H
#define _ABIBITS_VM_FLAGS_H

/* Memory protection flags (PROT_*) */
#define PROT_NONE   0x00  /* Page is inaccessible. */
#define PROT_READ   0x01  /* Page is readable. */
#define PROT_WRITE  0x02  /* Page is writable. */
#define PROT_EXEC   0x04  /* Page is executable. */

/* Mapping flags (MAP_*) */
#define MAP_FAILED    ((void *)(-1))
#define MAP_FILE      0x00
#define MAP_PRIVATE   0x02  /* Changes are private. */
#define MAP_SHARED    0x01  /* Share changes. */
#define MAP_FIXED     0x10  /* Interpret addr exactly. */
#define MAP_ANONYMOUS 0x20  /* Don't use a file (anonymous mapping). */
#define MAP_ANON      MAP_ANONYMOUS

/* madvise flags */
#define POSIX_MADV_NORMAL     1
#define POSIX_MADV_SEQUENTIAL 2
#define POSIX_MADV_RANDOM     3
#define POSIX_MADV_DONTNEED   4
#define POSIX_MADV_WILLNEED   5

#endif /* _ABIBITS_VM_FLAGS_H */
