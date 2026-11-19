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

#include <solibre/identities.h>

#include "../../../src/org.solibre.init/sys/sweep.h"
#include "../../support/check.h"

#define LISTED_UID 61001
#define OTHER_UID 61002
#define THIRD_UID 61003
#define SWEEPER_UID 61009
#define KILL_ALL_UID SOLIBRE_IDENTITY_DISPLAY_SWEEPER_UID
#define BOUND_SECONDS 20
#define STOPPER_ROUNDS 3
#define LOOP_SECONDS 3
#define LOOP_PROCESSES 4000
#define LOOP_START_ROUNDS 3
#define GONE_TRIES 50
#define NOT_RUN 255
#define PROCESSES "/proc"
#define SETTLE_NS 10000000L
#define LINGER_NS 100000000L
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

/* Reads the status of `pid` into `text`, which is empty; false when it has
 * none. */
static bool read_status(pid_t pid, char *text, size_t size)
{
	char path[PATH_BYTES];
	FILE *file;

	/* Flawfinder: ignore */
	snprintf(path, sizeof(path), PROCESSES "/%d/status", pid);
	file = fopen(path, "r");
	if (!file)
		return false;
	fread(text, 1, size - 1, file);
	fclose(file);
	return true;
}

/* Whether the real uid of `pid` is `uid`, as its status says now. */
static bool has_real_uid(pid_t pid, uid_t uid)
{
	char text[STATE_BYTES * 4] = "";
	unsigned int real = 0;
	const char *line;

	if (!read_status(pid, text, sizeof(text)))
		return false;
	line = strstr(text, "\nUid:");
	return line && sscanf(line, "\nUid:\t%u", &real) == 1 && real == uid;
}

/* Waits until the forked `pid` has taken `uid`: a process still root when a
 * kill-all runs is not one the kill-all reaches, with nothing wrong in the
 * code. */
static void await_user(pid_t pid, uid_t uid)
{
	for (int tries = 0; tries < SETTLE_TRIES && !has_real_uid(pid, uid);
	     tries++)
		sleep_a_little();
	CHECK(has_real_uid(pid, uid));
}

/* Whether the status of `pid` has a `Z` on its `State:` line. */
static bool says_zombie(pid_t pid)
{
	char text[STATE_BYTES] = "";
	const char *state;
	const char *end;

	if (!read_status(pid, text, sizeof(text)))
		return false;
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

	await_user(ours, LISTED_UID);
	await_user(other, OTHER_UID);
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

	await_user(ours, LISTED_UID);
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
	CHECK(sweep_kill_all(&listed, 1));
	CHECK(none_within_a_little(listed));
	end_all_of(listed);
}

static void a_round_of_the_sweep_ends_such_a_loop_too(void)
{
	const uid_t listed = LISTED_UID;

	start_fork_loop(listed);
	CHECK(any_process_of(listed));
	CHECK(sweep_end_uids(&listed, 1) == 0);
	CHECK(none_within_a_little(listed));
	end_all_of(listed);
}

static void the_kill_all_ends_every_listed_user_and_no_other(void)
{
	const uid_t both[] = { OTHER_UID, LISTED_UID };
	const pid_t ours = fork_as(LISTED_UID, false);
	const pid_t theirs = fork_as(OTHER_UID, false);
	const pid_t third = fork_as(THIRD_UID, false);

	await_user(ours, LISTED_UID);
	await_user(theirs, OTHER_UID);
	await_user(third, THIRD_UID);
	CHECK(sweep_kill_all(both, 2));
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
		/* Both are THIRD_UID's from the fork on. */
		/* The child could not take its ids: the round is not done. */
		if (sweep_kill_all(&listed, 1))
			_exit(1);
		sleep_a_little();
		/* It is still alive when the wait finds no change. */
		_exit(waitpid(bystander, NULL, WNOHANG) == 0 ? 0 : 1);
	}
	CHECK(caller > 0 && waitpid(caller, &status, 0) == caller);
	CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
	end_all_of(THIRD_UID);
}

/* Runs `fn` in a process of its own that is ended after BOUND_SECONDS; whether
 * it came back in time and said true. A sweep that waits for ever on a stopped child makes
 * this false, not the test hang. */
static bool returns_within_the_bound(bool (*fn)(void))
{
	int status = 0;
	pid_t runner;

	fflush(NULL);
	runner = fork();
	if (runner == 0) {
		alarm(BOUND_SECONDS);
		_exit(fn() ? 0 : 1);
	}
	CHECK(runner > 0 && waitpid(runner, &status, 0) == runner);
	return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

/* A process of `uid` that stops every process it may signal, as fast as it
 * can, until it is ended. */
static pid_t start_stopper(uid_t uid)
{
	pid_t child = fork();

	if (child == 0) {
		if (setresuid(uid, uid, uid))
			_exit(1);
		for (;;)
			kill(-1, SIGSTOP);
	}
	CHECK(child > 0);
	/* One that is still root when the sweep runs is not reached by it. */
	await_user(child, uid);
	return child;
}

/* The sweep's child, as it is but for a pause before it signals, so that a
 * child the stopper may signal is always stopped in the meantime. */
static void linger_then_kill_everything(void)
{
	struct timespec linger = { .tv_sec = 0, .tv_nsec = LINGER_NS };

	nanosleep(&linger, NULL);
	kill(-1, SIGKILL);
}

static bool kill_all_of_the_listed_user_is_done(void)
{
	const uid_t listed = LISTED_UID;

	return sweep_kill_all_with(&listed, 1, linger_then_kill_everything);
}

/*
 * The kill-all child is not one the swept user may signal: its real and saved
 * ids are the sweeper's. A user's processes that stop everything they can
 * reach, with a fork loop beside them, do not hold the sweep, and it ends them.
 */
static void a_process_that_stops_what_it_can_does_not_hold_the_sweep(void)
{
	const uid_t listed = LISTED_UID;

	for (int round = 0; round < STOPPER_ROUNDS; round++) {
		pid_t stopper;
		bool in_time;

		start_fork_loop(listed);
		/* Another would be stopped by it, which `kill(-1)` skips. */
		stopper = start_stopper(listed);
		in_time = returns_within_the_bound(
			kill_all_of_the_listed_user_is_done);
		CHECK(in_time);
		if (!in_time) {
			/* The stopper would stop the cleanup's own process. */
			kill_as(listed, stopper, SIGKILL);
			break;
		}
		CHECK(none_within_a_little(listed));
	}
	end_all_of(listed);
}

static void stop_in_place(void)
{
	raise(SIGSTOP);
}

static void wait_for_ever(void)
{
	for (;;)
		pause();
}

static void end_in_place(void)
{
	raise(SIGKILL);
}

static int ids_fd = -1;

/* What the child's ids are, for the parent to read. */
static void write_ids(void)
{
	uid_t ids[3];

	CHECK(getresuid(&ids[0], &ids[1], &ids[2]) == 0);
	CHECK(write(ids_fd, ids, sizeof(ids)) == (ssize_t)sizeof(ids));
}

/* Its real and saved ids are the sweeper's, which no process of the swept
 * user can signal, and its effective one is the user's. */
static void the_kill_all_child_is_the_sweepers_by_real_and_saved_id(void)
{
	const uid_t listed = LISTED_UID;
	uid_t ids[3] = { 0, 0, 0 };
	int ends[2] = { -1, -1 };

	CHECK(pipe(ends) == 0);
	ids_fd = ends[1];
	CHECK(sweep_kill_all_with(&listed, 1, write_ids));
	/* With the test's write end closed, a child that wrote nothing gives an
	 * empty read and a failed check, not a wait for ever. */
	close(ends[1]);
	CHECK(read(ends[0], ids, sizeof(ids)) == (ssize_t)sizeof(ids));
	CHECK(ids[0] == KILL_ALL_UID);
	CHECK(ids[1] == LISTED_UID);
	CHECK(ids[2] == KILL_ALL_UID);
	close(ends[0]);
}

static bool round_was_done;
static int round_remaining;

static void a_stopped_child_is_ended_and_the_round_is_not_done(void)
{
	const uid_t listed = LISTED_UID;

	round_was_done = sweep_kill_all_with(&listed, 1, stop_in_place);
}

static void a_late_child_is_ended_and_the_round_is_not_done(void)
{
	const uid_t listed = LISTED_UID;

	round_was_done = sweep_kill_all_with(&listed, 1, wait_for_ever);
}

static void a_child_that_is_killed_is_not_done(void)
{
	const uid_t listed = LISTED_UID;

	round_was_done = sweep_kill_all_with(&listed, 1, end_in_place);
}

/* Stops only the first user's child: the second's is done. */
static void stop_if_the_first_user(void)
{
	if (geteuid() == LISTED_UID)
		raise(SIGSTOP);
}

static void a_first_child_not_done_is_not_forgotten_by_a_later_one_done(void)
{
	const uid_t both[] = { LISTED_UID, OTHER_UID };

	round_was_done = sweep_kill_all_with(both, 2, stop_if_the_first_user);
}

static void a_round_with_a_child_not_done_counts_it(void)
{
	const uid_t listed = LISTED_UID;

	round_remaining = sweep_end_uids_with(&listed, 1, stop_in_place);
}

/* Whether the process has no child, running or not yet reaped. */
static bool none_is_left(void)
{
	return waitpid(-1, NULL, WNOHANG) < 0 && errno == ECHILD;
}

static bool the_round_was_not_done(void)
{
	return !round_was_done;
}

static bool the_round_counted_its_child(void)
{
	return round_remaining == 1;
}

/* The round's result is read in the process that ran it, so it is carried back
 * by the exit status: `result_holds` after the round, and no child left. */
static void expect_round(void (*round)(void), bool (*result_holds)(void))
{
	int status = 0;
	pid_t runner;

	fflush(NULL);
	runner = fork();
	if (runner == 0) {
		alarm(BOUND_SECONDS);
		round_was_done = true;
		round();
		/* The sweep reaped its children itself: none is left, not even
		 * a zombie. */
		_exit(result_holds() && none_is_left() ? 0 : 1);
	}
	CHECK(runner > 0 && waitpid(runner, &status, 0) == runner);
	CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
	CHECK(none_within_a_little(KILL_ALL_UID));
}

static void a_child_that_stops_or_is_late_or_killed_is_ended_and_not_done(void)
{
	expect_round(a_stopped_child_is_ended_and_the_round_is_not_done,
		     the_round_was_not_done);
	expect_round(a_late_child_is_ended_and_the_round_is_not_done,
		     the_round_was_not_done);
	expect_round(a_child_that_is_killed_is_not_done,
		     the_round_was_not_done);
	expect_round(
		a_first_child_not_done_is_not_forgotten_by_a_later_one_done,
		the_round_was_not_done);
}

static void a_round_whose_child_is_not_done_still_remains(void)
{
	expect_round(a_round_with_a_child_not_done_counts_it,
		     the_round_counted_its_child);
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
	a_process_that_stops_what_it_can_does_not_hold_the_sweep();
	the_kill_all_child_is_the_sweepers_by_real_and_saved_id();
	a_child_that_stops_or_is_late_or_killed_is_ended_and_not_done();
	a_round_whose_child_is_not_done_still_remains();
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
