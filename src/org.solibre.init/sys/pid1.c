#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/reboot.h>
#include <unistd.h>

#include "pid1.h"

#define MESSAGE_BYTES 400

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
	char text[MESSAGE_BYTES];
	va_list args;

	va_start(args, fmt);
	/* The callers' formats are literals, checked by the format attribute. */
	vsnprintf(text, sizeof(text), fmt, args); // Flawfinder: ignore
	va_end(args);
	console_say(&p->con, "error: %s", text);
	pid1_finish(p);
}

void pid1_sleep_ms(unsigned int ms)
{
	usleep(ms * 1000U);
}

int pid1_exec(const char *path, char *const argv[])
{
	/* Running the edition init is the point; the path is fixed by the build. */
	execv(path, argv); // Flawfinder: ignore
	return -errno;
}

int pid1_uname(struct utsname *u)
{
	if (uname(u) != 0)
		return -errno;
	return 0;
}
