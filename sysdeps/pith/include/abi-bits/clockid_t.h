#ifndef _ABIBITS_CLOCKID_T_H
#define _ABIBITS_CLOCKID_T_H

typedef long clockid_t;

#define CLOCK_REALTIME            0  /* Realtime clock. */
#define CLOCK_MONOTONIC           1  /* Monotonic clock. */
#define CLOCK_PROCESS_CPUTIME_ID  2  /* Per-process CPU time clock. */
#define CLOCK_THREAD_CPUTIME_ID   3  /* Per-thread CPU time clock. */
#define CLOCK_MONOTONIC_RAW       4  /* Raw monotonic clock. */
#define CLOCK_REALTIME_COARSE     5  /* Coarse realtime clock. */
#define CLOCK_MONOTONIC_COARSE    6  /* Coarse monotonic clock. */
#define CLOCK_BOOTTIME            7  /* Boot time monotonic clock. */

#endif /* _ABIBITS_CLOCKID_T_H */
