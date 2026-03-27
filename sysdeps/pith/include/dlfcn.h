#ifndef _DLFCN_H
#define _DLFCN_H

/* Pith OS dlfcn.h — minimal stubs for mlibc POSIX build.
 * Real dlopen/dlsym support is deferred to a future phase. */

#define RTLD_DEFAULT ((void *)0)
#define RTLD_NEXT    ((void *)-1)
#define RTLD_LAZY    0x1
#define RTLD_NOW     0x2
#define RTLD_GLOBAL  0x100
#define RTLD_LOCAL   0x000
#define RTLD_NOLOAD  0x4
#define RTLD_DEEPBIND 0x8

/* GCC 12+ dl_find_object structure (used by mlibc dlfcn.cpp). */
struct dl_find_object {
    unsigned long long int dlfo_flags;
    void *dlfo_map_start;
    void *dlfo_map_end;
    void *dlfo_eh_frame;
};

void *dlopen(const char *filename, int flags);
void *dlsym(void *handle, const char *symbol);
int   dlclose(void *handle);
char *dlerror(void);
int   _dl_find_object(void *address, struct dl_find_object *result);

#endif /* _DLFCN_H */
