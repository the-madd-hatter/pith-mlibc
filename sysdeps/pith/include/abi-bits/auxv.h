#ifndef _ABIBITS_AUXV_H
#define _ABIBITS_AUXV_H

/* Auxiliary vector types (AT_*) for Pith OS. */
#define AT_NULL         0   /* End of vector. */
#define AT_IGNORE       1   /* Entry should be ignored. */
#define AT_EXECFD       2   /* File descriptor of program. */
#define AT_PHDR         3   /* Program headers for program. */
#define AT_PHENT        4   /* Size of program header entry. */
#define AT_PHNUM        5   /* Number of program headers. */
#define AT_PAGESZ       6   /* System page size. */
#define AT_BASE         7   /* Base address of interpreter. */
#define AT_FLAGS        8   /* Flags. */
#define AT_ENTRY        9   /* Entry point of program. */
#define AT_NOTELF       10  /* Program is not ELF. */
#define AT_UID          11  /* Real UID. */
#define AT_EUID         12  /* Effective UID. */
#define AT_GID          13  /* Real GID. */
#define AT_EGID         14  /* Effective GID. */
#define AT_CLKTCK       17  /* Frequency at which times() increments. */
#define AT_PLATFORM     15  /* String identifying real platform. */
#define AT_HWCAP        16  /* Machine-dependent hints about processor capabilities. */
#define AT_SECURE       23  /* Secure mode boolean. */
#define AT_RANDOM       25  /* Address of 16 random bytes. */
#define AT_EXECFN       31  /* Filename of executable. */
#define AT_SYSINFO_EHDR 33  /* Pointer to ELF header of vsyscall page. */

#endif /* _ABIBITS_AUXV_H */
