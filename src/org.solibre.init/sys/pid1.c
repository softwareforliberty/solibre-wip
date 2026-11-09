#include <errno.h>
#include <stdarg.h>
#include <sys/reboot.h>
#include <unistd.h>

#include "pid1.h"

void pid1_finish(const struct pid1 *p)
{
	if (p->poweroff) {
		sync();
		reboot(RB_POWER_OFF);
	}
	for (;;)
		pause();
}

void pid1_fail(const struct pid1 *p, const char *fmt, ...)
{
	va_list args;

	va_start(args, fmt);
	console_vsay(&p->con, "error: ", fmt, args);
	va_end(args);
	pid1_finish(p);
}

void pid1_sleep_ms(unsigned int ms)
{
	usleep(ms * 1000U);
}

int pid1_exec(const char *path, char *const argv[])
{
	/* Running the edition init is the point; the build fixes the path. */
	execv(path, argv); // Flawfinder: ignore
	return -errno;
}

int pid1_uname(struct utsname *u)
{
	if (uname(u))
		return -errno;
	return 0;
}
