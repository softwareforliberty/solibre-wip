#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/klog.h>
#include <sys/reboot.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <solibre/paths.h>

#include "../core/path.h"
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

#define STATUS_BYTES 2048
#define PATH_BYTES 256
#define UID_KEY "\nUid:"
#define STATUS_NAME "status"
#define STATE_KEY "\nState:"

/* Reads a process's real uid and whether it is a zombie; false when it is gone
 * or its status can't be read. */
static bool read_status(const char *pid, uid_t *uid, bool *zombie)
{
	char dir[PATH_BYTES];
	char path[PATH_BYTES];
	char text[STATUS_BYTES];
	const char *key;
	const char *end;
	ssize_t got;
	int fd;

	if (path_join(dir, sizeof(dir), SOLIBRE_PATH_VIRTUAL_PROCESSES, pid) ||
	    path_join(path, sizeof(path), dir, STATUS_NAME))
		return false;
	fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		return false;
	got = read(fd, text, sizeof(text) - 1);
	close(fd);
	if (got <= 0)
		return false;
	text[got] = '\0';
	key = strstr(text, UID_KEY);
	if (!key)
		return false;
	*uid = (uid_t)strtoul(key + strlen(UID_KEY), NULL, 10);
	key = strstr(text, STATE_KEY);
	end = key ? strchr(key + 1, '\n') : NULL;
	*zombie = key && end && memchr(key, 'Z', (size_t)(end - key));
	return true;
}

static bool is_listed(const uid_t *uids, size_t n, uid_t uid)
{
	for (size_t i = 0; i < n; i++) {
		if (uids[i] == uid)
			return true;
	}
	return false;
}

/* Whether the process still has a live listed user, read now. */
static bool live_listed(const char *pid, const uid_t *uids, size_t n)
{
	uid_t uid = 0;
	bool zombie = false;

	return read_status(pid, &uid, &zombie) && !zombie &&
	       is_listed(uids, n, uid);
}

/*
 * Kills one process of the listed users and says whether it is still alive.
 * The pidfd is opened before the status is read the second time, so that
 * reading and the signal are of the process the pidfd names, never of a pid
 * that was reused in between.
 */
static bool kill_if_listed(const char *pid, const uid_t *uids, size_t n)
{
	struct pollfd gone = { .events = POLLIN };
	bool alive;
	long fd;

	if (!live_listed(pid, uids, n))
		return false;
	fd = syscall(SYS_pidfd_open, atoi(pid), 0);
	if (fd < 0)
		return false;
	gone.fd = (int)fd;
	/* A pidfd becomes readable when its process ends. */
	if (!live_listed(pid, uids, n) || poll(&gone, 1, 0) != 0) {
		close((int)fd);
		return false;
	}
	syscall(SYS_pidfd_send_signal, (int)fd, SIGKILL, NULL, 0);
	alive = poll(&gone, 1, 0) == 0;
	close((int)fd);
	return alive;
}

int pid1_end_uids(const uid_t *uids, size_t n)
{
	DIR *dir = opendir(SOLIBRE_PATH_VIRTUAL_PROCESSES);
	const struct dirent *entry;
	int remaining = 0;

	if (!dir)
		return 0;
	while ((entry = readdir(dir))) {
		if (entry->d_name[0] < '1' || entry->d_name[0] > '9')
			continue;
		if (kill_if_listed(entry->d_name, uids, n))
			remaining++;
	}
	closedir(dir);
	return remaining;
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
