/*  panelsim main scene: the bare runtime that lets the firmware's own ARM build
 *  of the UI run as a Linux user program under qemu-arm.  It maps the STM32H7
 *  peripheral and core register ranges as plain memory (so a register write the
 *  UI makes lands somewhere harmless), gives newlib a heap, and turns newlib's
 *  file calls into Linux system calls.  Nothing here is fork code.
 *
 *  Licence: GNU GPLv3
 */
#include <stdint.h>
#include <stddef.h>
#include <errno.h>
#include <sys/stat.h>
#include "host.h"

long host_sys(long n, long a, long b, long c, long d, long e, long f)
{
    register long r0 __asm__("r0") = a;
    register long r1 __asm__("r1") = b;
    register long r2 __asm__("r2") = c;
    register long r3 __asm__("r3") = d;
    register long r4 __asm__("r4") = e;
    register long r5 __asm__("r5") = f;
    register long r7 __asm__("r7") = n;
    __asm__ volatile("svc 0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5), "r"(r7) : "memory");
    return r0;
}
enum { SYS_EXIT = 1, SYS_WRITE = 4, SYS_OPEN = 5, SYS_CLOSE = 6, SYS_MMAP2 = 192 };

int host_create(const char* path) { return (int)host_sys(SYS_OPEN, (long)path, 01 | 0100 | 01000, 0644, 0, 0, 0); }
void host_write(int fd, const void* p, size_t n)
{
    const char* c = p;
    while (n > 0)
    {
        long w = host_sys(SYS_WRITE, fd, (long)c, (long)n, 0, 0, 0);
        if (w <= 0) { host_exit(3); }
        c += w; n -= (size_t)w;
    }
}
void host_close(int fd) { host_sys(SYS_CLOSE, fd, 0, 0, 0, 0, 0); }
void host_exit(int code) { host_sys(SYS_EXIT, code, 0, 0, 0, 0, 0); for (;;) { } }

/* newlib's hooks */
static uint8_t heap[8u << 20];
static size_t heap_used;
void* _sbrk(ptrdiff_t inc)
{
    if (inc < 0 || heap_used + (size_t)inc > sizeof heap) { errno = ENOMEM; return (void*)-1; }
    void* p = &heap[heap_used];
    heap_used += (size_t)inc;
    return p;
}
int _write(int fd, const char* p, int n) { host_write(fd, p, (size_t)n); return n; }
int _read(int fd, char* p, int n) { (void)fd; (void)p; (void)n; return 0; }
int _close(int fd) { host_close(fd); return 0; }
int _lseek(int fd, int off, int whence) { (void)fd; (void)off; (void)whence; return 0; }
int _fstat(int fd, struct stat* st) { (void)fd; st->st_mode = S_IFCHR; return 0; }
int _isatty(int fd) { (void)fd; return 1; }
int _getpid(void) { return 1; }
int _kill(int pid, int sig) { (void)pid; (void)sig; host_exit(4); return 0; }
void _exit(int code) { host_exit(code); }
int _open(const char* path, int flags, int mode)
{
    /* newlib's O_WRONLY, O_RDWR, O_APPEND, O_CREAT, O_TRUNC to Linux's */
    int lf = flags & 3;
    if (flags & 0x0008) { lf |= 02000; }
    if (flags & 0x0200) { lf |= 0100; }
    if (flags & 0x0400) { lf |= 01000; }
    return (int)host_sys(SYS_OPEN, (long)path, lf, mode, 0, 0, 0);
}
void _init(void) { }
void _fini(void) { }

/* register ranges as plain memory.  qemu-arm puts the guest's stack and its own
 * mappings from 0x40000000 up, so the APB range (SPI2 at 0x40003800) is not mapped:
 * sim_main.c points the SPI2 handle at a plain struct instead. */
static void map(uint32_t base, uint32_t size)
{
    long r = host_sys(SYS_MMAP2, (long)base, (long)size, 3, 0x22 | 0x100000 /* MAP_FIXED_NOREPLACE */, -1, 0);
    if (r != (long)base) { host_write(2, "peripheral map failed\n", 22); host_exit(2); }
}

extern int main(int argc, char** argv);
extern void __libc_init_array(void);
__attribute__((naked, noreturn)) void _start(void)
{
    __asm__ volatile("mov r0, sp\n bl host_entry\n");
}
__attribute__((used, noreturn)) void host_entry(long* sp)
{
    map(0x48000000u, 0x18000000u);  /* AHB and the D3 domain: the GPIO ports */
    map(0xE0000000u, 0x00100000u);  /* the core's own registers */
    map(0x38000000u, 0x00001000u);  /* SRAM4: the SWD key's word (pmr171_keys_glue.c), read by the usbkbd run alone */
    __libc_init_array();
    host_exit(main((int)sp[0], (char**)&sp[1]));
}
