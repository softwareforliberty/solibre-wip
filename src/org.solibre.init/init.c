/*
 * Placeholder PID 1: proves the kernel boots into our userland, then idles.
 *
 * Passing "poweroff" on the kernel command line (the kernel hands unknown
 * bare words to init as arguments) powers the machine off instead, which lets
 * the smoke test run QEMU headless and exit cleanly.
 */
/* sync() and reboot() are outside C99 and strict POSIX. */
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif

#include <stdio.h>
#include <string.h>
#include <sys/reboot.h>
#include <sys/utsname.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    struct utsname u;

    if (uname(&u) == 0)
        printf("\ninit: booted %s %s on %s\n", u.sysname, u.release, u.machine);
    printf("init: placeholder PID 1, nothing else to run yet\n");
    fflush(stdout);

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "poweroff") == 0) {
            printf("init: powering off\n");
            fflush(stdout);
            sync();
            reboot(RB_POWER_OFF);
        }
    }

    /* PID 1 must never exit, or the kernel panics. */
    for (;;)
        pause();
}
