/*
 * Events: waiting for a child to end, a shutdown signal, or a time (R25,
 * R31, R34). The signals are blocked and taken with sigtimedwait(2), so no
 * handler runs and no call is interrupted. A thin edge.
 */
#ifndef SYS_EVENTS_H
#define SYS_EVENTS_H

#include <stddef.h>

enum event_kind {
	EVENT_TIMEOUT, // the time passed
	EVENT_CHILD,   // a child ended (SIGCHLD)
	EVENT_SIGNAL,  // one of the signals given to events_setup()
};

/**
 * struct event - What events_wait() found.
 * @kind: Which.
 * @signal: For EVENT_SIGNAL, the signal number, otherwise 0.
 */
struct event {
	enum event_kind kind;
	int signal;
};

/**
 * events_setup() - Block SIGCHLD and the given signals.
 * @signals: The shutdown signals.
 * @n: How many.
 *
 * After this a raised signal or a child's exit stays pending until
 * events_wait() takes it.
 *
 * Return: 0, or a negative errno.
 */
int events_setup(const int *signals, size_t n);

/**
 * events_wait() - Wait for the next event.
 * @timeout_ms: How long, or -1 to wait forever.
 * @ev: Receives the event.
 *
 * Return: 0, or a negative errno.
 */
int events_wait(long long timeout_ms, struct event *ev);

/**
 * events_now_ms() - Read the monotonic clock.
 *
 * Return: Milliseconds from an unspecified start.
 */
long long events_now_ms(void);

#endif /* SYS_EVENTS_H */
