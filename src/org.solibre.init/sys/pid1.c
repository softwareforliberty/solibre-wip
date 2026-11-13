#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <sys/klog.h>
#include <sys/reboot.h>
#include <unistd.h>

#include "pid1.h"

void pid1_idle(void)
{
	for (;;)
		pause();
}

int pid1_power(int command)
{
	sync();
	reboot(command);
	return -errno;
}

/* klogctl's command number; the kernel names it only in its own headers. */
#define SYSLOG_ACTION_CONSOLE_LEVEL 8

int pid1_console_level(int level)
{
	if (klogctl(SYSLOG_ACTION_CONSOLE_LEVEL, NULL, level) < 0)
		return -errno;
	return 0;
}

int pid1_signal_others(int sig)
{
	if (kill(-1, sig) < 0)
		return -errno;
	return 0;
}

int pid1_signal(pid_t pid, int sig)
{
	if (kill(pid, sig) < 0)
		return -errno;
	return 0;
}

int pid1_disable_cad(void)
{
	if (reboot(RB_DISABLE_CAD) < 0)
		return -errno;
	return 0;
}

void pid1_finish(const struct pid1 *p)
{
	if (p->poweroff)
		pid1_power(RB_POWER_OFF);
	pid1_idle();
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
