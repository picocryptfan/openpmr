/* panelsim main scene: the runtime host.c gives sim_main.c */
#ifndef PANELSIM_HOST_H
#define PANELSIM_HOST_H
#include <stddef.h>
long host_sys(long n, long a, long b, long c, long d, long e, long f);
int host_create(const char* path);
void host_write(int fd, const void* p, size_t n);
void host_close(int fd);
void host_exit(int code) __attribute__((noreturn));
#endif
