/* Covers: process-identities R18 */
#define _GNU_SOURCE
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <unistd.h>

#include "../../../src/org.solibre.sandbox/sys/check.h"
#include "../../support/check.h"

#define TEXT_SIZE 4096
#define TIMER_US 2000
#define PAUSE_US 50000

static pid_t test_pid;

/* A case must run in the runner's child: in the test's own process it would
 * end the whole test with the case's status. */
static void leave_unless_child(void)
{
	if (getpid() == test_pid) {
		printf("%s:%d: a case ran in the test's own process\n",
		       __FILE__, __LINE__);
		exit(1);
	}
}

static void exits_zero(void)
{
	leave_unless_child();
	exit(0);
}

static void exits_three(void)
{
	leave_unless_child();
	exit(3);
}

static void is_killed_by_sigsys(void)
{
	leave_unless_child();
	raise(SIGSYS);
}

static void is_killed_by_sigterm(void)
{
	leave_unless_child();
	raise(SIGTERM);
}

static void returns(void)
{
	leave_unless_child();
}

/* Lasts long enough for the parent's timer to interrupt its wait. */
static void exits_zero_after_a_pause(void)
{
	leave_unless_child();
	usleep(PAUSE_US);
	exit(0);
}

/* Passes only when the child's core file limit is 0, both soft and hard. */
static void exits_zero_without_core(void)
{
	struct rlimit limit;

	leave_unless_child();
	if (getrlimit(RLIMIT_CORE, &limit) != 0)
		exit(2);
	exit(limit.rlim_cur == 0 && limit.rlim_max == 0 ? 0 : 1);
}

/* Runs the cases to a temporary stream; fills @text, returns the result. */
static int run(const struct check_case *cases, size_t count, char *text,
	       size_t size)
{
	FILE *out = tmpfile();
	size_t got;
	int result;

	fflush(stdout); // a buffered line must not be repeated by each child
	CHECK(out != NULL);
	if (out == NULL) {
		text[0] = '\0';
		return -1;
	}
	result = check_run(cases, count, out);
	rewind(out);
	got = fread(text, 1, size - 1, out);
	text[got] = '\0';
	fclose(out);
	return result;
}

static void passing_cases_give_ok_lines(void)
{
	const struct check_case cases[] = {
		{ "exits", exits_zero, CHECK_EXPECT_EXIT },
		{ "killed", is_killed_by_sigsys, CHECK_EXPECT_KILLED },
	};
	char text[TEXT_SIZE];

	CHECK(run(cases, 2, text, sizeof(text)) == 0);
	CHECK_STR(text, "sandbox-check: exits: ok\n"
			"sandbox-check: killed: ok\n");
}

static void wrong_ends_fail_with_their_reason(void)
{
	const struct check_case cases[] = {
		{ "three", exits_three, CHECK_EXPECT_EXIT },
		{ "alive", exits_zero, CHECK_EXPECT_KILLED },
		{ "term", is_killed_by_sigterm, CHECK_EXPECT_KILLED },
		{ "term-exit", is_killed_by_sigterm, CHECK_EXPECT_EXIT },
		{ "returns", returns, CHECK_EXPECT_EXIT },
	};
	char text[TEXT_SIZE];

	CHECK(run(cases, 5, text, sizeof(text)) == 1);
	CHECK_STR(text,
		  "sandbox-check: three: failed (exited 3)\n"
		  "sandbox-check: alive: failed (exited 0)\n"
		  "sandbox-check: term: failed (killed by signal 15)\n"
		  "sandbox-check: term-exit: failed (killed by signal 15)\n"
		  "sandbox-check: returns: failed (exited 1)\n");
}

static void one_failure_does_not_stop_the_rest(void)
{
	const struct check_case cases[] = {
		{ "bad", exits_three, CHECK_EXPECT_EXIT },
		{ "good", exits_zero, CHECK_EXPECT_EXIT },
	};
	char text[TEXT_SIZE];

	CHECK(run(cases, 2, text, sizeof(text)) == 1);
	CHECK_STR(text, "sandbox-check: bad: failed (exited 3)\n"
			"sandbox-check: good: ok\n");
}

static void the_child_has_a_core_file_limit_of_zero(void)
{
	const struct check_case cases[] = {
		{ "no core", exits_zero_without_core, CHECK_EXPECT_EXIT },
	};
	char text[TEXT_SIZE];

	CHECK(run(cases, 1, text, sizeof(text)) == 0);
	CHECK_STR(text, "sandbox-check: no core: ok\n");
}

static void no_cases_pass(void)
{
	char text[TEXT_SIZE];

	CHECK(run(NULL, 0, text, sizeof(text)) == 0);
	CHECK_STR(text, "");
}

/* A parent that ignores SIGCHLD can't wait for its child: the case ran, but
 * its end is unknown, so the line says it could not be started. */
static void a_child_that_cannot_be_waited_for_fails_to_start(void)
{
	const struct check_case cases[] = {
		{ "ignored", exits_zero, CHECK_EXPECT_EXIT },
	};
	char text[TEXT_SIZE];
	void (*before)(int) = signal(SIGCHLD, SIG_IGN);

	CHECK(before != SIG_ERR);
	CHECK(run(cases, 1, text, sizeof(text)) == 1);
	CHECK(signal(SIGCHLD, before) == SIG_IGN);
	CHECK_STR(text, "sandbox-check: ignored: failed (cannot start: No "
			"child processes)\n");
}

static void ignore_the_timer(int sig)
{
	(void)sig;
}

/* Fires SIGALRM every @us microseconds; 0 stops it. */
static void set_the_timer(long us)
{
	struct itimerval t;

	memset(&t, 0, sizeof(t));
	t.it_interval.tv_usec = us;
	t.it_value.tv_usec = us;
	CHECK(setitimer(ITIMER_REAL, &t, NULL) == 0);
}

static void a_signal_during_the_wait_does_not_fail_the_case(void)
{
	const struct check_case cases[] = {
		{ "slow", exits_zero_after_a_pause, CHECK_EXPECT_EXIT },
	};
	struct sigaction act = { .sa_handler = ignore_the_timer };
	char text[TEXT_SIZE];

	sigemptyset(&act.sa_mask); // no SA_RESTART: the wait must be retried
	CHECK(sigaction(SIGALRM, &act, NULL) == 0);
	set_the_timer(TIMER_US);
	CHECK(run(cases, 1, text, sizeof(text)) == 0);
	set_the_timer(0);
	signal(SIGALRM, SIG_DFL);
	CHECK_STR(text, "sandbox-check: slow: ok\n");
}

/* Gives the cases a core limit to lower, when the hard limit allows one. */
static void raise_the_soft_core_limit(void)
{
	struct rlimit limit;

	if (getrlimit(RLIMIT_CORE, &limit) == 0 && limit.rlim_max > 0) {
		limit.rlim_cur = 1;
		setrlimit(RLIMIT_CORE, &limit);
		return;
	}
	printf("note: the hard core limit is 0 here, so the core limit test "
	       "proves nothing\n");
}

int main(void)
{
	test_pid = getpid();
	raise_the_soft_core_limit();
	passing_cases_give_ok_lines();
	wrong_ends_fail_with_their_reason();
	one_failure_does_not_stop_the_rest();
	the_child_has_a_core_file_limit_of_zero();
	no_cases_pass();
	a_signal_during_the_wait_does_not_fail_the_case();
	a_child_that_cannot_be_waited_for_fails_to_start();
	return check_status();
}
