/* Covers: scene-workers R52, R53, R54 */
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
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
static bool is_killed(pid_t pid)
{
	int status = 0;

	for (int tries = 0; tries < SETTLE_TRIES; tries++) {
		if (waitpid(pid, &status, WNOHANG) == pid)
			return WIFSIGNALED(status) &&
			       WTERMSIG(status) == SIGKILL;
		sleep_a_little();
	}
	kill(pid, SIGKILL);
	waitpid(pid, &status, 0);
	return false;
}

static void a_process_whose_first_thread_has_ended_is_ended_all_the_same(void)
{
	const uid_t listed = LISTED_UID;
	const pid_t child = fork_as(LISTED_UID, true);

	await_zombie_status(child);
	CHECK(kill(child, 0) == 0);
	(void)sweep_end_uids_in(PROCESSES, &listed, 1);
	CHECK(is_killed(child));
	CHECK(sweep_end_uids_in(PROCESSES, &listed, 1) == 0);
}

static void a_process_of_another_user_is_left_alone(void)
{
	const uid_t listed = LISTED_UID;
	const pid_t ours = fork_as(LISTED_UID, false);
	const pid_t other = fork_as(OTHER_UID, false);

	sleep_a_little();
	CHECK(sweep_end_uids_in(PROCESSES, &listed, 1) <= 1);
	CHECK(is_killed(ours));
	CHECK(kill(other, 0) == 0);
	kill(other, SIGKILL);
	CHECK(is_killed(other));
}

static void a_process_that_has_ended_and_is_not_reaped_counts_as_gone(void)
{
	const uid_t listed = LISTED_UID;
	siginfo_t info;
	pid_t child = fork();

	if (child == 0)
		_exit(setresuid(LISTED_UID, LISTED_UID, LISTED_UID) ? 1 : 0);
	CHECK(child > 0);
	CHECK(waitid(P_PID, (id_t)child, &info, WEXITED | WNOWAIT) == 0);
	CHECK(sweep_end_uids_in(PROCESSES, &listed, 1) == 0);
	CHECK(waitpid(child, NULL, 0) == child);
}

static void a_folder_that_cannot_be_read_leaves_nothing_alive(void)
{
	const uid_t listed = LISTED_UID;

	CHECK(sweep_end_uids_in("/no/such/folder", &listed, 1) == 0);
}

int main(void)
{
	/* The sweep kills every process of the listed user it can signal, and
	 * the tests make two users of their own; only root can be them. */
	if (geteuid() != 0)
		return 0;
	a_process_whose_first_thread_has_ended_is_ended_all_the_same();
	a_process_of_another_user_is_left_alone();
	a_process_that_has_ended_and_is_not_reaped_counts_as_gone();
	a_folder_that_cannot_be_read_leaves_nothing_alive();
	return check_status();
}
