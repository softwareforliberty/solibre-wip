/* Covers: console-shell R25, R34 */
#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "../../../src/org.solibre.init/sys/events.h"
#include "../../support/check.h"

#define WAIT_MS 2000
#define SHORT_MS 60
#define SLACK_MS 40
#define BIG_SLACK_MS 600

static const int shutdown_signals[] = { SIGUSR1, SIGUSR2 };

static void setup(void)
{
	CHECK(events_setup(shutdown_signals, 2) == 0);
}

/* Forks a child that ends at once and returns its pid. */
static pid_t child_that_ends(void)
{
	pid_t pid = fork();

	if (pid == 0)
		_exit(0);
	CHECK(pid > 0);
	return pid;
}

static bool is_pending(int sig)
{
	sigset_t set;

	sigemptyset(&set);
	CHECK(!sigpending(&set));
	return sigismember(&set, sig) == 1;
}

/* A clock reading by clock_gettime, in milliseconds. */
static long long clock_ms(void)
{
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static void setup_reports_success_whatever_errno_held(void)
{
	errno = EPERM;
	CHECK(events_setup(shutdown_signals, 2) == 0);
	CHECK(events_setup(NULL, 0) == 0);
	setup();
}

static void waits_for_a_raised_shutdown_signal(void)
{
	struct event ev = { EVENT_TIMEOUT, 0 };

	setup();
	raise(SIGUSR2);
	CHECK(events_wait(WAIT_MS, &ev) == 0);
	CHECK(ev.kind == EVENT_SIGNAL);
	CHECK(ev.signal == SIGUSR2);
	raise(SIGUSR1);
	CHECK(events_wait(WAIT_MS, &ev) == 0);
	CHECK(ev.kind == EVENT_SIGNAL);
	CHECK(ev.signal == SIGUSR1);
}

static void waits_for_a_child_to_end(void)
{
	struct event ev = { EVENT_TIMEOUT, 5 };
	pid_t pid;

	setup();
	pid = child_that_ends();
	CHECK(events_wait(WAIT_MS, &ev) == 0);
	CHECK(ev.kind == EVENT_CHILD);
	CHECK(ev.signal == 0);
	CHECK(waitpid(pid, NULL, 0) == pid);
}

static void times_out_after_the_time_given(void)
{
	struct event ev = { EVENT_CHILD, 5 };
	long long start;
	long long took;

	setup();
	start = clock_ms();
	CHECK(events_wait(SHORT_MS, &ev) == 0);
	took = clock_ms() - start;
	CHECK(ev.kind == EVENT_TIMEOUT);
	CHECK(ev.signal == 0);
	CHECK(took >= SHORT_MS - 5);
	CHECK(took < SHORT_MS + BIG_SLACK_MS);
}

static void times_out_after_seconds_and_milliseconds(void)
{
	struct event ev;
	long long start;
	long long took;

	setup();
	start = clock_ms();
	CHECK(events_wait(1250, &ev) == 0);
	took = clock_ms() - start;
	CHECK(ev.kind == EVENT_TIMEOUT);
	CHECK(took >= 1245);
	CHECK(took < 1250 + BIG_SLACK_MS);
}

static void a_zero_timeout_polls(void)
{
	struct event ev = { EVENT_CHILD, 5 };
	long long start;

	setup();
	start = clock_ms();
	CHECK(events_wait(0, &ev) == 0);
	CHECK(ev.kind == EVENT_TIMEOUT);
	CHECK(clock_ms() - start < BIG_SLACK_MS);
}

static void minus_one_waits_without_a_limit(void)
{
	struct event ev = { EVENT_TIMEOUT, 0 };

	setup();
	raise(SIGUSR1);
	CHECK(events_wait(-1, &ev) == 0);
	CHECK(ev.kind == EVENT_SIGNAL);
	CHECK(ev.signal == SIGUSR1);
}

static void ignore_the_alarm(int sig)
{
	(void)sig;
}

static void goes_on_waiting_after_a_signal_with_a_handler(void)
{
	struct event ev = { EVENT_CHILD, 5 };
	struct sigaction act = { .sa_handler = ignore_the_alarm };
	struct itimerval timer = { .it_value = { .tv_usec = SHORT_MS * 1000 } };

	setup();
	sigemptyset(&act.sa_mask);
	CHECK(!sigaction(SIGALRM, &act, NULL));
	CHECK(!setitimer(ITIMER_REAL, &timer, NULL));
	CHECK(events_wait(3 * SHORT_MS, &ev) == 0);
	CHECK(ev.kind == EVENT_TIMEOUT);
}

/*
 * R34: after events_setup with no wait, a raised shutdown signal and a
 * child's exit stay pending, and the child stays a zombie, so nothing is
 * handled, reaped or killed.
 */
static void signals_and_children_stay_pending_until_waited_for(void)
{
	struct event ev;
	siginfo_t info = { 0 };
	pid_t pid;

	setup();
	raise(SIGUSR1);
	pid = child_that_ends();
	CHECK(waitid(P_PID, (id_t)pid, &info, WEXITED | WNOWAIT) == 0);
	CHECK(info.si_pid == pid);
	CHECK(is_pending(SIGUSR1));
	CHECK(is_pending(SIGCHLD));
	CHECK(events_wait(WAIT_MS, &ev) == 0);
	CHECK(events_wait(WAIT_MS, &ev) == 0);
	CHECK(!is_pending(SIGUSR1));
	CHECK(!is_pending(SIGCHLD));
	CHECK(waitpid(pid, NULL, 0) == pid);
}

static void now_follows_the_monotonic_clock(void)
{
	long long before = clock_ms();
	long long a = events_now_ms();
	long long after = clock_ms();

	CHECK(a >= before);
	CHECK(a <= after);
	usleep(SHORT_MS * 1000);
	CHECK(events_now_ms() - a >= SHORT_MS - 5);
	CHECK(events_now_ms() - a < SHORT_MS + BIG_SLACK_MS);
}

int main(void)
{
	setup_reports_success_whatever_errno_held();
	waits_for_a_raised_shutdown_signal();
	waits_for_a_child_to_end();
	times_out_after_the_time_given();
	times_out_after_seconds_and_milliseconds();
	a_zero_timeout_polls();
	minus_one_waits_without_a_limit();
	goes_on_waiting_after_a_signal_with_a_handler();
	signals_and_children_stay_pending_until_waited_for();
	now_follows_the_monotonic_clock();
	return check_status();
}
