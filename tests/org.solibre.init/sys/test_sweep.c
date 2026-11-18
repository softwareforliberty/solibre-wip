/* Covers: scene-workers R52, R53, R54 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "../../../src/org.solibre.init/sys/sweep.h"
#include "../../support/check.h"

#define LISTED_UID 61001
#define OTHER_UID 61002
#define PROCESSES "/proc"
#define SETTLE_NS 10000000L
#define SETTLE_TRIES 500
#define STATE_BYTES 512
#define PATH_BYTES 64

static void *wait_for_a_signal(void *unused)
{
	(void)unused;
	while (pause() < 0 || errno != 0)
		errno = 0;
	return NULL;
}

/* A process of `uid`; with `leader_gone` its first thread ends while a second
 * runs, so that its status says zombie though it is alive. */
static pid_t fork_as(uid_t uid, bool leader_gone)
{
	pid_t child = fork();
	pthread_t thread;

	if (child == 0) {
		if (setresuid(uid, uid, uid))
			_exit(1);
		if (leader_gone) {
			pthread_create(&thread, NULL, wait_for_a_signal, NULL);
			syscall(SYS_exit, 0);
		}
		wait_for_a_signal(NULL);
	}
	CHECK(child > 0);
	return child;
}

/*
 * What the test does to a user's process it does as that user, with its
 * effective uid: sending a signal to another user's process takes CAP_KILL,
 * which the audit's container leaves out, and the same owner needs nothing.
 * The effective uid goes back to root, whose saved uid it still is.
 */
static int kill_as(uid_t uid, pid_t pid, int sig)
{
	int result;

	CHECK(seteuid(uid) == 0);
	result = kill(pid, sig);
	CHECK(seteuid(0) == 0);
	return result;
}

/*
 * The sweep over `folder` of the users `uids`, run as `euid`. A sweep that
 * went on as root could signal every process there is, so a failure to
 * become `euid` ends the test.
 */
static int sweep_over(const char *folder, uid_t euid, const uid_t *uids,
		      size_t n)
{
	int remaining;

	if (seteuid(euid))
		_exit(1);
	remaining = sweep_end_uids_in(folder, uids, n);
	CHECK(seteuid(0) == 0);
	return remaining;
}

/* The sweep of the listed user over the real processes, run as that user. */
static int sweep_as(uid_t uid)
{
	return sweep_over(PROCESSES, uid, &uid, 1);
}

static void sleep_a_little(void)
{
	struct timespec pause_for = { .tv_sec = 0, .tv_nsec = SETTLE_NS };

	nanosleep(&pause_for, NULL);
}

/* Whether the status of `pid` has a `Z` on its `State:` line. */
static bool says_zombie(pid_t pid)
{
	char path[PATH_BYTES];
	char text[STATE_BYTES] = "";
	const char *state;
	const char *end;
	FILE *file;

	/* Flawfinder: ignore */
	snprintf(path, sizeof(path), PROCESSES "/%d/status", pid);
	file = fopen(path, "r");
	if (!file)
		return false;
	fread(text, 1, sizeof(text) - 1, file);
	fclose(file);
	state = strstr(text, "\nState:");
	end = state ? strchr(state + 1, '\n') : NULL;
	return end && memchr(state, 'Z', (size_t)(end - state));
}

static void await_zombie_status(pid_t pid)
{
	for (int tries = 0; tries < SETTLE_TRIES && !says_zombie(pid); tries++)
		sleep_a_little();
	CHECK(says_zombie(pid));
}

/* Whether `pid` ended by SIGKILL, which it did not if it is still there
 * after the wait: that one is killed here and reaped. */
static bool is_killed(uid_t uid, pid_t pid)
{
	int status = 0;

	for (int tries = 0; tries < SETTLE_TRIES; tries++) {
		if (waitpid(pid, &status, WNOHANG) == pid)
			return WIFSIGNALED(status) &&
			       WTERMSIG(status) == SIGKILL;
		sleep_a_little();
	}
	kill_as(uid, pid, SIGKILL);
	waitpid(pid, &status, 0);
	return false;
}

static void a_process_whose_first_thread_has_ended_is_ended_all_the_same(void)
{
	const pid_t child = fork_as(LISTED_UID, true);

	await_zombie_status(child);
	CHECK(kill_as(LISTED_UID, child, 0) == 0);
	(void)sweep_as(LISTED_UID);
	CHECK(is_killed(LISTED_UID, child));
	CHECK(sweep_as(LISTED_UID) == 0);
}

static void a_process_of_another_user_is_left_alone(void)
{
	const pid_t ours = fork_as(LISTED_UID, false);
	const pid_t other = fork_as(OTHER_UID, false);

	sleep_a_little();
	CHECK(sweep_as(LISTED_UID) <= 1);
	CHECK(is_killed(LISTED_UID, ours));
	CHECK(kill_as(OTHER_UID, other, 0) == 0);
	kill_as(OTHER_UID, other, SIGKILL);
	CHECK(is_killed(OTHER_UID, other));
}

static void a_process_that_has_ended_and_is_not_reaped_counts_as_gone(void)
{
	siginfo_t info;
	pid_t child = fork();

	if (child == 0)
		_exit(setresuid(LISTED_UID, LISTED_UID, LISTED_UID) ? 1 : 0);
	CHECK(child > 0);
	CHECK(waitid(P_PID, (id_t)child, &info, WEXITED | WNOWAIT) == 0);
	CHECK(sweep_as(LISTED_UID) == 0);
	CHECK(waitpid(child, NULL, 0) == child);
}

/*
 * A folder with one entry per name, each a status that says `uid`. The folder
 * and its entries can be read by anyone, since the sweep runs as a user.
 */
static void fake_processes(char *folder, const char *const *names, size_t count,
			   uid_t uid)
{
	char path[PATH_BYTES];
	FILE *status;

	int dir;

	CHECK(mkdtemp(folder) != NULL);
	/* mkdtemp makes it private to its owner. */
	dir = open(folder, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	CHECK(dir >= 0 && fchmod(dir, 0755) == 0);
	close(dir);
	for (size_t i = 0; i < count; i++) {
		/* Flawfinder: ignore */
		snprintf(path, sizeof(path), "%s/%s", folder, names[i]);
		CHECK(mkdir(path, 0755) == 0);
		/* Flawfinder: ignore */
		snprintf(path, sizeof(path), "%s/%s/status", folder, names[i]);
		status = fopen(path, "w");
		CHECK(status != NULL);
		if (status) {
			fprintf(status, "Name:\tx\nUid:\t%u\t%u\t%u\t%u\n", uid,
				uid, uid, uid);
			fclose(status);
		}
	}
}

/* Removes what fake_processes made. */
static void remove_fake_processes(const char *folder, const char *const *names,
				  size_t count)
{
	char path[PATH_BYTES];

	for (size_t i = 0; i < count; i++) {
		/* Flawfinder: ignore */
		snprintf(path, sizeof(path), "%s/%s/status", folder, names[i]);
		unlink(path);
		/* Flawfinder: ignore */
		snprintf(path, sizeof(path), "%s/%s", folder, names[i]);
		rmdir(path);
	}
	rmdir(folder);
}

static void a_process_that_cannot_be_signalled_is_still_remaining(void)
{
	char folder[] = "/tmp/sweep-remaining-XXXXXX";
	char name[PATH_BYTES];
	const pid_t other = fork_as(OTHER_UID, false);
	const char *names[] = { name };

	/* Its status, as the sweep reads it, says the listed user's, but it is
	 * another user's, so the signal is refused and it stays. */
	/* Flawfinder: ignore */
	snprintf(name, sizeof(name), "%d", other);
	fake_processes(folder, names, 1, LISTED_UID);
	CHECK(sweep_over(folder, LISTED_UID, &(uid_t){ LISTED_UID }, 1) == 1);
	remove_fake_processes(folder, names, 1);
	CHECK(kill_as(OTHER_UID, other, 0) == 0);
	kill_as(OTHER_UID, other, SIGKILL);
	CHECK(is_killed(OTHER_UID, other));
}

static void only_the_names_of_pids_are_swept(void)
{
	char folder[] = "/tmp/sweep-names-XXXXXX";
	/* Pid 1 is root's, so the listed user cannot end it: it remains. A name
	 * that is no pid is never looked at, and 0 is none. */
	const char *names[] = { "1", "0", "abc", "a1" };

	fake_processes(folder, names, 4, LISTED_UID);
	CHECK(sweep_over(folder, LISTED_UID, &(uid_t){ LISTED_UID }, 1) == 1);
	remove_fake_processes(folder, names, 4);
}

static void every_listed_user_is_swept(void)
{
	const uid_t both[] = { OTHER_UID, LISTED_UID };
	const pid_t ours = fork_as(LISTED_UID, false);

	sleep_a_little();
	(void)sweep_over(PROCESSES, LISTED_UID, both, 2);
	CHECK(is_killed(LISTED_UID, ours));
}

static void a_folder_that_cannot_be_read_leaves_nothing_alive(void)
{
	CHECK(sweep_over("/no/such/folder", LISTED_UID, &(uid_t){ LISTED_UID },
			 1) == 0);
}

int main(void)
{
	/* The folders and files of the fake processes are readable by all. */
	umask(022);
	/* The sweep kills every process of the listed user it can signal, and
	 * the tests make two users of their own; only root can be them. */
	if (geteuid() != 0)
		return 0;
	a_process_whose_first_thread_has_ended_is_ended_all_the_same();
	a_process_of_another_user_is_left_alone();
	a_process_that_has_ended_and_is_not_reaped_counts_as_gone();
	a_process_that_cannot_be_signalled_is_still_remaining();
	only_the_names_of_pids_are_swept();
	every_listed_user_is_swept();
	a_folder_that_cannot_be_read_leaves_nothing_alive();
	return check_status();
}
