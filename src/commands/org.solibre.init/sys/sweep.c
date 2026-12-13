/* Ending every process of some users (scene-workers R52, R53): the only
 * caller of pidfd_send_signal and of kill(-1). */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include <solibre/identities.h>
#include <solibre/paths.h>

#include "../core/path.h"
#include "sweep.h"

#define SWEEPER SOLIBRE_IDENTITY_DISPLAY_SWEEPER_UID
/* How long the kill-all child may take, in milliseconds. */
#define CHILD_MILLIS 1000
#define STATUS_BYTES 2048
#define PATH_BYTES 256
#define UID_KEY "\nUid:"
#define STATUS_NAME "status"
/* Reads a process's real uid; false when it is gone or its status can't be
 * read. The state line is not read: a leader that exited while its threads
 * run shows `State: Z`, and only the pidfd says the process has ended. */
static bool read_uid(const char *folder, const char *pid, uid_t *uid)
{
	char dir[PATH_BYTES];
	char path[PATH_BYTES];
	char text[STATUS_BYTES];
	const char *key;
	ssize_t got;
	int fd;

	if (path_join(dir, sizeof(dir), folder, pid) ||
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

/* Whether the process has a listed user, read now. */
static bool listed(const char *folder, const char *pid, const uid_t *uids,
		   size_t n)
{
	uid_t uid = 0;

	return read_uid(folder, pid, &uid) && is_listed(uids, n, uid);
}

/*
 * Kills one process of the listed users and says whether it is still alive.
 * The pidfd is opened before the status is read the second time, so that
 * reading and the signal are of the process the pidfd names, never of a pid
 * that was reused in between. The pidfd, not the status, says whether the
 * process has ended.
 */
static bool kill_if_listed(const char *folder, const char *pid,
			   const uid_t *uids, size_t n)
{
	struct pollfd gone = { .events = POLLIN };
	bool alive;
	long fd;

	if (!listed(folder, pid, uids, n))
		return false;
	fd = syscall(SYS_pidfd_open, atoi(pid), 0);
	if (fd < 0)
		return false;
	gone.fd = (int)fd;
	/* A pidfd becomes readable when its whole thread group has ended. */
	if (!listed(folder, pid, uids, n) || poll(&gone, 1, 0) != 0) {
		close((int)fd);
		return false;
	}
	syscall(SYS_pidfd_send_signal, (int)fd, SIGKILL, NULL, 0);
	alive = poll(&gone, 1, 0) == 0;
	close((int)fd);
	return alive;
}

int sweep_end_uids_in(const char *folder, const uid_t *uids, size_t n)
{
	DIR *dir = opendir(folder);
	const struct dirent *entry;
	int remaining = 0;

	if (!dir)
		return 0;
	while ((entry = readdir(dir))) {
		if (entry->d_name[0] < '1' || entry->d_name[0] > '9')
			continue;
		if (kill_if_listed(folder, entry->d_name, uids, n))
			remaining++;
	}
	closedir(dir);
	return remaining;
}

/*
 * The child's code never writes its coverage counters: it ends in _exit.
 * test_sweep.c checks its effects instead.
 */
/* GCOVR_EXCL_START */
static void kill_everything(void)
{
	kill(-1, SIGKILL);
}

/*
 * Signals everything `uid` may signal, as a process whose effective uid is
 * `uid` and whose real and saved uids are the sweeper's, which no other process
 * has: it has no capability left, the kernel allows it the processes whose
 * real or saved uid is `uid` or the sweeper's, and no process of `uid` may
 * signal it, so none can stop it. It never signals as root, so a failed
 * setresuid signals nothing and ends with status 1.
 */
static void kill_all_child(uid_t uid, void (*action)(void))
{
	if (setresuid(SWEEPER, uid, SWEEPER) != 0)
		_exit(1);
	action();
	_exit(0);
}
/* GCOVR_EXCL_STOP */

/*
 * Waits up to CHILD_MILLIS for the child to end. Gives its wait status once
 * it has ended, or -1 when it is still running or has been stopped by then.
 */
static int wait_for(pid_t child)
{
	int status = 0;
	pid_t got;

	for (int waited = 0; waited < CHILD_MILLIS; waited++) {
		got = waitpid(child, &status, WUNTRACED | WNOHANG);
		if (got == child)
			return WIFSTOPPED(status) ? -1 : status;
		if (got < 0 && errno != EINTR)
			return -1;
		poll(NULL, 0, 1);
	}
	return -1;
}

/*
 * Whether the child ended by itself in time, with status 0. A child that is
 * stopped, late, ended by a signal (the helper's own child can end it) or
 * ended with another status (it could not take its ids) did not finish: one
 * still there is killed, which init may do with CAP_KILL, and reaped.
 */
static bool kill_all_as(uid_t uid, void (*action)(void))
{
	pid_t child = fork();
	int status;

	if (child == 0)
		kill_all_child(uid, action);
	if (child < 0)
		return false;
	status = wait_for(child);
	if (status >= 0)
		return WIFEXITED(status) && WEXITSTATUS(status) == 0;
	kill(child, SIGKILL);
	(void)wait_for(child);
	return false;
}

bool sweep_kill_all_with(const uid_t *uids, size_t n, void (*action)(void))
{
	bool done = true;

	for (size_t i = 0; i < n; i++)
		done = kill_all_as(uids[i], action) && done;
	return done;
}

bool sweep_kill_all(const uid_t *uids, size_t n)
{
	return sweep_kill_all_with(uids, n, kill_everything);
}

int sweep_end_uids_with(const uid_t *uids, size_t n, void (*action)(void))
{
	bool done = sweep_kill_all_with(uids, n, action);

	return sweep_end_uids_in(SOLIBRE_PATH_VIRTUAL_PROCESSES, uids, n) +
	       (done ? 0 : 1);
}

int sweep_end_uids(const uid_t *uids, size_t n)
{
	return sweep_end_uids_with(uids, n, kill_everything);
}
