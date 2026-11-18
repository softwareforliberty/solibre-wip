/* Covers: scene-workers R52, R53, R54 */
#define _GNU_SOURCE
#include <errno.h>
#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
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
#define THIRD_UID 61003
#define SWEEPER_UID 61009
#define LOOP_SECONDS 3
#define LOOP_PROCESSES 4000
#define LOOP_START_ROUNDS 3
#define GONE_TRIES 50
#define NOT_RUN 255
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
 * The sweep over `folder` of the users `uids`, run with `euid` as its
 * effective uid and a user of its own (SWEEPER_UID, so that the sweep does
 * not end itself) as its real one: a signal it sends is refused for every
 * process that neither owns, root's pid 1 among them. Root is its saved uid,
 * which it returns to, so that its coverage counters are written; a failure
 * to become so ends the test, since a sweep that went on as root could signal
 * every process there is.
 */
static int sweep_over(const char *folder, uid_t euid, const uid_t *uids,
		      size_t n)
{
	int remaining;

	if (setresuid(SWEEPER_UID, euid, 0))
		_exit(1);
	remaining = sweep_end_uids_in(folder, uids, n);
	CHECK(setresuid(0, 0, 0) == 0);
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
	/* Pid 1 is root's, and the sweep's ids are all the listed user's, so
	 * the signal to it is refused and it remains. A name that is no pid is
	 * never looked at, and 0 is none. */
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

/*
 * A process of `uid` that forks and ends its parent in a loop: its pid
 * changes every few hundred microseconds, and there are never more than two
 * of its processes, so a listing of pids is out of date by the time anything
 * is signalled. It ends by itself after LOOP_SECONDS, and with at most
 * LOOP_PROCESSES processes of its user.
 */
static void fork_loop(uid_t uid)
{
	struct rlimit cap = { LOOP_PROCESSES, LOOP_PROCESSES };
	struct timespec now = { 0, 0 };
	time_t end;

	if (setresuid(uid, uid, uid) || setrlimit(RLIMIT_NPROC, &cap))
		_exit(1);
	clock_gettime(CLOCK_MONOTONIC, &now);
	end = now.tv_sec + LOOP_SECONDS;
	while (now.tv_sec < end) {
		if (fork() != 0)
			_exit(0);
		clock_gettime(CLOCK_MONOTONIC, &now);
	}
	_exit(0);
}

/* Reaps every child, which are the orphans the loops leave to this process. */
static void reap_all(void)
{
	while (waitpid(-1, NULL, WNOHANG) > 0)
		;
}

/* A loop that has run for a while, its dead reaped as they come, so that its
 * user's process limit is never reached before the test looks. */
static void start_fork_loop(uid_t uid)
{
	pid_t first = fork();

	if (first == 0)
		fork_loop(uid);
	CHECK(first > 0 && waitpid(first, NULL, 0) == first);
	for (int rounds = 0; rounds < LOOP_START_ROUNDS; rounds++) {
		reap_all();
		sleep_a_little();
	}
}

/* Whether the status text has `uid` as the real or the saved uid. */
static bool status_of_user(const char *text, uid_t uid)
{
	unsigned int real = 0;
	unsigned int effective = 0;
	unsigned int saved = 0;
	const char *line = strstr(text, "\nUid:");

	return line &&
	       sscanf(line, "\nUid:\t%u\t%u\t%u", &real, &effective, &saved) ==
		       3 &&
	       (real == uid || saved == uid);
}

/* Whether any process, a zombie included until it is reaped, has `uid` as its
 * real or saved uid: the processes `uid` may signal. (`kill(-1, 0)` says yes
 * for any process there is, signalled or not.) */
static bool any_process_of(uid_t uid)
{
	DIR *dir = opendir(PROCESSES);
	const struct dirent *entry;
	char path[PATH_BYTES];
	char text[STATE_BYTES * 4];
	bool found = false;
	FILE *file;

	CHECK(dir != NULL);
	while (dir && !found && (entry = readdir(dir))) {
		if (entry->d_name[0] < '1' || entry->d_name[0] > '9')
			continue;
		/* Flawfinder: ignore */
		snprintf(path, sizeof(path), PROCESSES "/%.20s/status",
			 entry->d_name);
		file = fopen(path, "r");
		if (!file)
			continue;
		memset(text, 0, sizeof(text));
		fread(text, 1, sizeof(text) - 1, file);
		fclose(file);
		found = status_of_user(text, uid);
	}
	if (dir)
		closedir(dir);
	return found;
}

static bool none_within_a_little(uid_t uid)
{
	for (int tries = 0; tries < GONE_TRIES; tries++) {
		reap_all();
		if (!any_process_of(uid))
			return true;
		sleep_a_little();
	}
	return false;
}

/* The test's own end of a loop, for a failed test: not the code under test. */
static void end_all_of(uid_t uid)
{
	pid_t child;

	fflush(NULL);
	child = fork();
	if (child == 0) {
		if (setresuid(uid, uid, uid) == 0)
			kill(-1, SIGKILL);
		_exit(0);
	}
	CHECK(child > 0 && waitpid(child, NULL, 0) == child);
	CHECK(none_within_a_little(uid));
}

static void
a_process_that_forks_and_ends_its_parent_in_a_loop_is_ended_by_the_kill_all(
	void)
{
	const uid_t listed = LISTED_UID;

	start_fork_loop(listed);
	CHECK(any_process_of(listed));
	sweep_kill_all(&listed, 1);
	CHECK(none_within_a_little(listed));
	end_all_of(listed);
}

static void a_round_of_the_sweep_ends_such_a_loop_too(void)
{
	const uid_t listed = LISTED_UID;

	start_fork_loop(listed);
	CHECK(any_process_of(listed));
	(void)sweep_end_uids(&listed, 1);
	CHECK(none_within_a_little(listed));
	end_all_of(listed);
}

static void the_kill_all_ends_every_listed_user_and_no_other(void)
{
	const uid_t both[] = { OTHER_UID, LISTED_UID };
	const pid_t ours = fork_as(LISTED_UID, false);
	const pid_t theirs = fork_as(OTHER_UID, false);
	const pid_t third = fork_as(THIRD_UID, false);

	sleep_a_little();
	sweep_kill_all(both, 2);
	CHECK(is_killed(LISTED_UID, ours));
	CHECK(is_killed(OTHER_UID, theirs));
	CHECK(kill_as(THIRD_UID, third, 0) == 0);
	kill_as(THIRD_UID, third, SIGKILL);
	CHECK(is_killed(THIRD_UID, third));
}

/*
 * A process that cannot become the user (it has no capability) signals
 * nothing: the kill-all child is not left as the process that called it,
 * whose own processes would be the ones signalled.
 */
static void the_kill_all_signals_nothing_when_it_cannot_become_the_user(void)
{
	const uid_t listed = LISTED_UID;
	int status = 0;
	pid_t caller;

	fflush(NULL);
	caller = fork();
	if (caller == 0) {
		pid_t bystander;

		if (setresuid(THIRD_UID, THIRD_UID, THIRD_UID))
			_exit(NOT_RUN);
		bystander = fork();
		if (bystander == 0)
			wait_for_a_signal(NULL);
		sleep_a_little();
		sweep_kill_all(&listed, 1);
		sleep_a_little();
		/* It is still alive when the wait finds no change. */
		_exit(waitpid(bystander, NULL, WNOHANG) == 0 ? 0 : 1);
	}
	CHECK(caller > 0 && waitpid(caller, &status, 0) == caller);
	CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
	end_all_of(THIRD_UID);
}

/* The cases, run by a process of their own: a kill-all that went wrong in the
 * caller itself would end it with status 0, which the supervisor in `main`
 * does not take for a pass. */
static void run_cases(void)
{
	/* The folders and files of the fake processes are readable by all. */
	umask(022);
	/* The tests make users of their own and the kill-all child needs
	 * CAP_SETUID: only root can run them, and a skip would pass unseen. */
	CHECK(geteuid() == 0);
	if (geteuid() != 0)
		return;
	/* Orphans of the fork loops come to this process, which ends them. */
	CHECK(prctl(PR_SET_CHILD_SUBREAPER, 1) == 0);
	a_process_whose_first_thread_has_ended_is_ended_all_the_same();
	a_process_of_another_user_is_left_alone();
	a_process_that_has_ended_and_is_not_reaped_counts_as_gone();
	a_process_that_cannot_be_signalled_is_still_remaining();
	only_the_names_of_pids_are_swept();
	every_listed_user_is_swept();
	a_folder_that_cannot_be_read_leaves_nothing_alive();
	a_process_that_forks_and_ends_its_parent_in_a_loop_is_ended_by_the_kill_all();
	a_round_of_the_sweep_ends_such_a_loop_too();
	the_kill_all_ends_every_listed_user_and_no_other();
	the_kill_all_signals_nothing_when_it_cannot_become_the_user();
}

int main(void)
{
	int finished[2] = { -1, -1 };
	int status = 0;
	char done = 0;
	pid_t runner;

	CHECK(pipe(finished) == 0);
	fflush(NULL);
	runner = fork();
	if (runner == 0) {
		close(finished[0]);
		run_cases();
		CHECK(write(finished[1], "d", 1) == 1);
		exit(check_status());
	}
	close(finished[1]);
	CHECK(runner > 0 && waitpid(runner, &status, 0) == runner);
	CHECK(read(finished[0], &done, 1) == 1 && done == 'd');
	CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
	return check_status();
}
