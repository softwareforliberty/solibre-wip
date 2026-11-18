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

#include <solibre/paths.h>

#include "../core/path.h"
#include "sweep.h"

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
/*
 * Signals everything `uid` may signal, as a process that has become `uid`:
 * its real, effective and saved ids, so it has no capability left and the
 * kernel allows it only the processes whose real or saved uid is `uid`. It
 * never signals as root, so a failed setresuid signals nothing.
 */
static void kill_all_child(uid_t uid)
{
	if (setresuid(uid, uid, uid) == 0)
		kill(-1, SIGKILL);
	_exit(0);
}
/* GCOVR_EXCL_STOP */

static void kill_all_as(uid_t uid)
{
	pid_t child = fork();

	if (child == 0)
		kill_all_child(uid);
	while (child > 0 && waitpid(child, NULL, 0) < 0 && errno == EINTR)
		;
}

void sweep_kill_all(const uid_t *uids, size_t n)
{
	for (size_t i = 0; i < n; i++)
		kill_all_as(uids[i]);
}

int sweep_end_uids(const uid_t *uids, size_t n)
{
	sweep_kill_all(uids, n);
	return sweep_end_uids_in(SOLIBRE_PATH_VIRTUAL_PROCESSES, uids, n);
}
