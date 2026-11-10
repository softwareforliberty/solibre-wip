#include <errno.h>
#include <signal.h>
#include <time.h>

#include "events.h"

#define MS_PER_S 1000LL
#define NS_PER_MS 1000000LL

static sigset_t waited; // SIGCHLD and the shutdown signals

int events_setup(const int *signals, size_t n)
{
	sigemptyset(&waited);
	sigaddset(&waited, SIGCHLD);
	for (size_t i = 0; i < n; i++)
		sigaddset(&waited, signals[i]);
	if (sigprocmask(SIG_BLOCK, &waited, NULL) < 0)
		return -errno;
	return 0;
}

/* Waits for a signal, again after one that ran a handler. */
static int take_signal(long long timeout_ms, siginfo_t *info)
{
	struct timespec limit = {
		.tv_sec = (time_t)(timeout_ms / MS_PER_S),
		.tv_nsec = (long)(timeout_ms % MS_PER_S * NS_PER_MS),
	};
	int sig;

	do {
		sig = sigtimedwait(&waited, info,
				   timeout_ms < 0 ? NULL : &limit);
	} while (sig < 0 && errno == EINTR);
	return sig;
}

int events_wait(long long timeout_ms, struct event *ev)
{
	siginfo_t info;
	int sig = take_signal(timeout_ms, &info);

	ev->kind = EVENT_TIMEOUT;
	ev->signal = 0;
	if (sig < 0)
		return errno == EAGAIN ? 0 : -errno;
	if (sig == SIGCHLD) {
		ev->kind = EVENT_CHILD;
	} else {
		ev->kind = EVENT_SIGNAL;
		ev->signal = sig;
	}
	return 0;
}

long long events_now_ms(void)
{
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return (long long)now.tv_sec * MS_PER_S + now.tv_nsec / NS_PER_MS;
}
