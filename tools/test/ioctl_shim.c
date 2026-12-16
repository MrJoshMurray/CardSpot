// Test only: lets a pseudo-terminal pass the modem-control ioctls a real USB serial port supports.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdarg.h>
#include <sys/ioctl.h>
#include <termios.h>
int ioctl(int fd, unsigned long request, ...) {
    va_list ap; va_start(ap, request); void* arg = va_arg(ap, void*); va_end(ap);
    static int (*real)(int, unsigned long, ...) = 0;
    if (!real) real = (int (*)(int, unsigned long, ...))dlsym(RTLD_NEXT, "ioctl");
    if (request == TIOCMGET) { if (arg) *(int*)arg = 0; return 0; }
    if (request == TIOCMSET || request == TIOCMBIS || request == TIOCMBIC) return 0;
    return real(fd, request, arg);
}
