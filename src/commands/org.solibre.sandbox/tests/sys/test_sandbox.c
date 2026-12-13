/* Covers: process-identities R10, R11, R12, R13, R14; scene-workers R56 */
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include <linux/filter.h>
#include <linux/seccomp.h>

#include "../../sandbox.h"
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/self.h"

#define EXEC_FLAG "--after-exec"
#define X32_BIT 0x40000000L
#define STACK_LIMIT 64 // far more 512-rule filters than the kernel takes
#define SECCOMP_FILTERS "Seccomp_filters:"
#define NO_RULE (-1) // all_but() leaves the call unlisted

/*
 * An errno case in a child that ends with exit() must use a call the exit
 * handlers never make: LeakSanitizer's getppid, for one, would fail and
 * hang the child. These cases use getgid.
 *
 * The children that must write their coverage counters enter with every
 * number below SANDBOX_MAX_RULES allowed, bar the one under test, and end
 * with exit().
 */
struct list {
	struct sandbox_rule rules[SANDBOX_MAX_RULES];
	size_t count;
};

static char self[4096];

/* Everything below SANDBOX_MAX_RULES allowed but @nr: unlisted for NO_RULE,
 * otherwise failing with @err. */
static void all_but(struct list *l, int nr, int err)
{
	l->count = 0;
	for (int i = 0; i < SANDBOX_MAX_RULES; i++) {
		if (i == nr && err == NO_RULE)
			continue;
		l->rules[l->count].syscall = i;
		l->rules[l->count].err = i == nr ? err : 0;
		l->count++;
	}
}

static int enter(const struct list *l)
{
	errno = EINTR; // a stale errno must not turn a success into a failure
	return sandbox_enter(l->rules, l->count);
}

typedef void (*child_fn)(void);

/* Runs @fn in a child, which exits 0 when @fn returns, and returns its wait
 * status. */
static int in_child(child_fn fn)
{
	int status = 0;
	pid_t pid;

	fflush(stdout);
	pid = fork();
	if (pid == 0) {
		fn();
		exit(0);
	}
	CHECK(pid > 0);
	CHECK(waitpid(pid, &status, 0) == pid);
	return status;
}

static int exited_cleanly(int status)
{
	return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static int killed_by_the_sandbox(int status)
{
	return WIFSIGNALED(status) && WTERMSIG(status) == SIGSYS;
}

/* Runs @fn in a child and checks it was killed by the sandbox or exited 0. */
static void expect(const char *name, child_fn fn, int killed)
{
	int status = in_child(fn);
	int ok =
		killed ? killed_by_the_sandbox(status) : exited_cleanly(status);

	if (!ok)
		printf("%s ended with wait status 0x%x\n", name, status);
	CHECK(ok);
}

#define EXPECT_EXIT(fn) expect(#fn, fn, 0)
#define EXPECT_KILLED(fn) expect(#fn, fn, 1)

/* Reads a number from the "key: value" line of /proc/self/status. */
static int status_field(const char *key)
{
	char line[256];
	int value = -1;
	FILE *f = fopen("/proc/self/status", "r");

	while (f && fgets(line, sizeof(line), f)) {
		if (!strncmp(line, key, strlen(key)))
			sscanf(line + strlen(key), " %d", &value);
	}
	if (f)
		fclose(f);
	return value;
}

static void allowed_call_runs(void)
{
	struct list l;

	all_but(&l, SYS_getuid, NO_RULE);
	if (enter(&l) != 0 || syscall(SYS_getpid) != getpid())
		_exit(1);
}

static void listed_call_fails_with_its_errno(void)
{
	struct list l;
	long got;

	all_but(&l, SYS_getgid, ENOSYS);
	if (enter(&l) != 0)
		_exit(1);
	got = syscall(SYS_getgid);
	if (got != -1 || errno != ENOSYS)
		_exit(1);
}

static void unlisted_call_is_killed(void)
{
	struct list l;

	all_but(&l, SYS_getuid, NO_RULE);
	if (enter(&l) != 0)
		_exit(1);
	syscall(SYS_getuid);
}

static void *call_unlisted(void *arg)
{
	(void)arg;
	syscall(SYS_getuid);
	return NULL;
}

static void thread_started_after_the_drop_is_filtered(void)
{
	struct list l;
	pthread_t thread;

	all_but(&l, SYS_getuid, NO_RULE);
	if (enter(&l) != 0)
		_exit(1);
	if (pthread_create(&thread, NULL, call_unlisted, NULL) != 0)
		_exit(1);
	pthread_join(thread, NULL);
}

static void *wait_for_the_drop(void *arg)
{
	const int *fds = arg;
	char byte;

	if (read(fds[0], &byte, 1) == 1)
		syscall(SYS_getuid);
	return NULL;
}

static void thread_started_before_the_drop_is_filtered(void)
{
	struct list l;
	int fds[2];
	pthread_t thread;
	char byte = 'x';

	all_but(&l, SYS_getuid, NO_RULE);
	if (pipe(fds) < 0 ||
	    pthread_create(&thread, NULL, wait_for_the_drop, fds) != 0)
		_exit(1);
	if (enter(&l) != 0 || write(fds[1], &byte, 1) != 1)
		_exit(1);
	pthread_join(thread, NULL);
}

static void *errno_in_a_thread(void *arg)
{
	long got = syscall(SYS_getgid);

	*(int *)arg = got == -1 && errno == ENOSYS;
	return NULL;
}

static void listed_call_fails_in_another_thread_too(void)
{
	struct list l;
	pthread_t thread;
	int failed_as_listed = 0;

	all_but(&l, SYS_getgid, ENOSYS);
	if (enter(&l) != 0)
		_exit(1);
	if (pthread_create(&thread, NULL, errno_in_a_thread,
			   &failed_as_listed) != 0)
		_exit(1);
	pthread_join(thread, NULL);
	if (!failed_as_listed)
		_exit(1);
}

#if defined(__x86_64__)
static void call_through_int_0x80(void)
{
	long number = SYS_getpid;

	/* The 32-bit entry reads ebx, ecx and edx as arguments and zeroes
	 * r8 to r11. */
	__asm__ volatile("int $0x80"
			 : "+a"(number)
			 : "b"(0L), "c"(0L), "d"(0L)
			 : "r8", "r9", "r10", "r11", "cc", "memory");
}

static void ia32_call_is_killed(void)
{
	struct list l;

	all_but(&l, NO_RULE, NO_RULE);
	if (enter(&l) != 0)
		_exit(1);
	call_through_int_0x80();
}

static void x32_call_is_killed(void)
{
	struct list l;

	all_but(&l, NO_RULE, NO_RULE);
	if (enter(&l) != 0)
		_exit(1);
	syscall(SYS_getpid | X32_BIT);
}
#endif

static void every_bad_list_changes_nothing(void)
{
	static const struct sandbox_rule twice[] = { { 1, 0 }, { 1, 0 } };
	static const struct sandbox_rule high[] = { { 5000, 0 } };
	static struct sandbox_rule many[SANDBOX_MAX_RULES + 1];
	int nnp = prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0);
	int filters = status_field(SECCOMP_FILTERS);

	/* Distinct numbers, so only the count makes the list bad. */
	for (int i = 0; i <= SANDBOX_MAX_RULES; i++)
		many[i].syscall = i;
	CHECK(sandbox_enter(NULL, 1) == -EINVAL);
	CHECK(sandbox_enter(many, SANDBOX_MAX_RULES + 1) == -EINVAL);
	CHECK(sandbox_enter(twice, 2) == -EINVAL);
	CHECK(sandbox_enter(high, 1) == -EINVAL);
	CHECK(prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0) == nnp);
	CHECK(status_field(SECCOMP_FILTERS) == filters);
}

static void empty_list_kills_every_call(void)
{
	if (sandbox_enter(NULL, 0) != 0)
		_exit(1);
	syscall(SYS_getpid);
}

static void a_good_list_sets_no_new_privs_and_adds_one_filter(void)
{
	struct list l;
	int filters = status_field(SECCOMP_FILTERS);

	all_but(&l, SYS_getuid, NO_RULE);
	if (enter(&l) != 0)
		_exit(1);
	if (prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0) != 1 ||
	    status_field(SECCOMP_FILTERS) != filters + 1)
		_exit(1);
}

/* A filter of the thread's own, which the other threads then lack. */
static void *install_own_filter(void *arg)
{
	struct sock_filter allow = BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW);
	struct sock_fprog prog = { .len = 1, .filter = &allow };
	const int *fds = arg;
	char byte;

	prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0);
	syscall(SYS_seccomp, SECCOMP_SET_MODE_FILTER, 0, &prog);
	if (write(fds[1], "x", 1) == 1)
		(void)!read(fds[2], &byte, 1);
	return NULL;
}

static void a_thread_with_its_own_filter_gives_esrch(void)
{
	struct list l;
	int fds[3];
	int up[2];
	int down[2];
	pthread_t thread;
	char byte;

	if (pipe(up) < 0 || pipe(down) < 0)
		_exit(1);
	fds[0] = up[0];
	fds[1] = up[1];
	fds[2] = down[0];
	if (pthread_create(&thread, NULL, install_own_filter, fds) != 0 ||
	    read(up[0], &byte, 1) != 1)
		_exit(1);
	all_but(&l, SYS_getuid, NO_RULE);
	if (enter(&l) != -ESRCH)
		_exit(1);
	/* The calling thread got no filter: getuid still runs. */
	if (syscall(SYS_getuid) < 0)
		_exit(1);
	(void)!write(down[1], "x", 1);
	pthread_join(thread, NULL);
	close(up[0]);
	close(up[1]);
	close(down[0]);
	close(down[1]);
}

static void the_kernels_refusal_is_returned(void)
{
	struct list l;
	int rc = 0;
	int stacked = 0;

	all_but(&l, NO_RULE, NO_RULE);
	for (; stacked < STACK_LIMIT && rc == 0; stacked++)
		rc = enter(&l);
	/* The refused call left the process as it was: it still runs. */
	if (rc != -ENOMEM || stacked == STACK_LIMIT || syscall(SYS_getpid) < 0)
		_exit(1);
}

static void a_second_call_only_narrows(void)
{
	struct list wide;
	struct list narrow;

	all_but(&wide, SYS_getuid, NO_RULE);
	all_but(&narrow, SYS_getpid, NO_RULE);
	if (enter(&wide) != 0 || syscall(SYS_getpid) < 0)
		_exit(1);
	if (enter(&narrow) != 0)
		_exit(1);
	/* getppid is allowed by both; getpid by only the first. */
	if (syscall(SYS_getppid) < 0)
		_exit(1);
	syscall(SYS_getpid);
}

static void a_second_call_keeps_the_first_lists_kills(void)
{
	struct list wide;
	struct list narrow;

	all_but(&wide, SYS_getuid, NO_RULE);
	all_but(&narrow, SYS_getpid, NO_RULE);
	if (enter(&wide) != 0 || enter(&narrow) != 0)
		_exit(1);
	/* getuid is allowed by the second list but killed by the first. */
	syscall(SYS_getuid);
	_exit(1);
}

static void the_first_lists_errno_survives_a_second_list(void)
{
	struct list first;
	struct list second;
	long got;

	all_but(&first, SYS_getgid, ENOSYS);
	all_but(&second, SYS_getuid, NO_RULE);
	if (enter(&first) != 0 || enter(&second) != 0)
		_exit(1);
	got = syscall(SYS_getgid);
	if (got != -1 || errno != ENOSYS)
		_exit(1);
}

static void the_latest_errno_wins(void)
{
	struct list first;
	struct list second;
	long got;

	all_but(&first, SYS_getgid, EPERM);
	all_but(&second, SYS_getgid, EACCES);
	if (enter(&first) != 0 || enter(&second) != 0)
		_exit(1);
	got = syscall(SYS_getgid);
	if (got != -1 || errno != EACCES)
		_exit(1);
}

static void an_errno_does_not_beat_a_kill(void)
{
	struct list first;
	struct list second;

	all_but(&first, SYS_getgid, NO_RULE);
	all_but(&second, SYS_getgid, ENOSYS);
	if (enter(&first) != 0 || enter(&second) != 0)
		_exit(1);
	syscall(SYS_getgid);
	_exit(1);
}

/* The kernel refuses no_new_privs: a raw filter, installed first, fails
 * prctl with EPERM and allows everything else. */
static void the_no_new_privs_refusal_is_returned(void)
{
	struct sock_filter insns[] = {
		BPF_STMT(BPF_LD | BPF_W | BPF_ABS,
			 offsetof(struct seccomp_data, nr)),
		BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_prctl, 0, 1),
		BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | EPERM),
		BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
	};
	struct sock_fprog prog = { .len = sizeof(insns) / sizeof(insns[0]),
				   .filter = insns };
	struct list l;
	int filters;

	all_but(&l, SYS_getuid, NO_RULE);
	if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0 ||
	    syscall(SYS_seccomp, SECCOMP_SET_MODE_FILTER, 0, &prog) != 0)
		_exit(1);
	filters = status_field(SECCOMP_FILTERS);
	if (enter(&l) != -EPERM || status_field(SECCOMP_FILTERS) != filters)
		_exit(1);
}

static void filters_are_kept_across_fork(void)
{
	struct list l;
	int status;
	pid_t pid;

	all_but(&l, SYS_getuid, NO_RULE);
	if (enter(&l) != 0)
		_exit(1);
	pid = fork();
	if (pid == 0) {
		syscall(SYS_getuid);
		exit(0);
	}
	if (pid < 0 || waitpid(pid, &status, 0) != pid)
		_exit(1);
	/* Pass the grandchild's fate up: exit 0 when the sandbox killed it. */
	_exit(killed_by_the_sandbox(status) ? 0 : 1);
}

static void filters_are_kept_across_execve(void)
{
	struct list l;
	char *argv[] = { self, (char *)EXEC_FLAG, NULL };

	all_but(&l, SYS_getuid, NO_RULE);
	if (enter(&l) != 0)
		_exit(1);
	execv(self, argv); // Flawfinder: ignore
	_exit(1);
}

/* The program the execve case starts: the filter must still be there. */
static int after_exec(void)
{
	syscall(SYS_getuid);
	return 0;
}

#define LISTED_ARG 5ul
#define HIGH_HALF (1ul << 32)

/* Enters with getgid ruled to take LISTED_ARG as its argument 0. */
static int enter_with_getgid_ruled(void)
{
	static const unsigned long values[] = { LISTED_ARG };
	const struct sandbox_arg_rule rule = { SYS_getgid, 0, 1, values };
	struct list l;

	all_but(&l, SYS_getuid, NO_RULE);
	return sandbox_enter_args(l.rules, l.count, &rule, 1);
}

static void a_listed_argument_value_runs(void)
{
	if (enter_with_getgid_ruled() != 0)
		_exit(1);
	if (syscall(SYS_getgid, LISTED_ARG) < 0 || syscall(SYS_getpid) < 0)
		_exit(1);
}

static void an_unlisted_argument_value_is_killed(void)
{
	if (enter_with_getgid_ruled() != 0)
		_exit(1);
	syscall(SYS_getgid, LISTED_ARG + 1);
}

#if defined(__LP64__)
static void the_high_half_of_an_argument_counts(void)
{
	if (enter_with_getgid_ruled() != 0)
		_exit(1);
	syscall(SYS_getgid, LISTED_ARG | HIGH_HALF);
}
#endif

static void every_bad_argument_rule_changes_nothing(void)
{
	static const unsigned long values[] = { 1 };
	static const struct sandbox_arg_rule unlisted[] = { { SYS_getuid, 0, 1,
							      values } };
	static const struct sandbox_arg_rule no_values[] = { { SYS_getgid, 0, 1,
							       NULL } };
	struct list l;
	int nnp = prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0);
	int filters = status_field(SECCOMP_FILTERS);

	all_but(&l, SYS_getuid, NO_RULE);
	CHECK(sandbox_enter_args(l.rules, l.count, unlisted, 1) == -EINVAL);
	CHECK(sandbox_enter_args(l.rules, l.count, no_values, 1) == -EINVAL);
	CHECK(sandbox_enter_args(l.rules, l.count, NULL, 1) == -EINVAL);
	CHECK(sandbox_enter_args(NULL, 1, NULL, 0) == -EINVAL);
	CHECK(prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0) == nnp);
	CHECK(status_field(SECCOMP_FILTERS) == filters);
}

int main(int argc, char **argv)
{
	if (argc > 1 && !strcmp(argv[1], EXEC_FLAG))
		return after_exec();
	self_path(self, sizeof(self));

	EXPECT_EXIT(allowed_call_runs);
	EXPECT_EXIT(listed_call_fails_with_its_errno);
	EXPECT_KILLED(unlisted_call_is_killed);
	EXPECT_KILLED(thread_started_after_the_drop_is_filtered);
	EXPECT_KILLED(thread_started_before_the_drop_is_filtered);
	EXPECT_EXIT(listed_call_fails_in_another_thread_too);
#if defined(__x86_64__)
	EXPECT_KILLED(ia32_call_is_killed);
	EXPECT_KILLED(x32_call_is_killed);
#endif
	every_bad_list_changes_nothing();
	EXPECT_KILLED(empty_list_kills_every_call);
	EXPECT_EXIT(a_good_list_sets_no_new_privs_and_adds_one_filter);
	EXPECT_EXIT(a_thread_with_its_own_filter_gives_esrch);
	EXPECT_EXIT(the_kernels_refusal_is_returned);
	EXPECT_KILLED(a_second_call_only_narrows);
	EXPECT_KILLED(a_second_call_keeps_the_first_lists_kills);
	EXPECT_EXIT(the_first_lists_errno_survives_a_second_list);
	EXPECT_EXIT(the_no_new_privs_refusal_is_returned);
	EXPECT_EXIT(the_latest_errno_wins);
	EXPECT_KILLED(an_errno_does_not_beat_a_kill);
	EXPECT_EXIT(a_listed_argument_value_runs);
	EXPECT_KILLED(an_unlisted_argument_value_is_killed);
#if defined(__LP64__)
	EXPECT_KILLED(the_high_half_of_an_argument_counts);
#endif
	every_bad_argument_rule_changes_nothing();
	EXPECT_EXIT(filters_are_kept_across_fork);
	EXPECT_KILLED(filters_are_kept_across_execve);
	return check_status();
}
