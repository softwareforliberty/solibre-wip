#include <stddef.h>
#include <string.h>

#include "display.h"

void display_init(struct display *d)
{
	memset(d, 0, sizeof(*d));
}

static bool running(const struct display *d)
{
	return d->procs[DISPLAY_HELPER].pid || d->procs[DISPLAY_CORE].pid;
}

/* Milliseconds until a process may start, or -1 when it can't (R32, R33). */
static long long wait_for(const struct display *d, enum display_which which,
			  long long now_ms)
{
	const struct display_proc *p = &d->procs[which];
	long long due = 0;

	if (d->failed || d->stopping || p->pid)
		return -1;
	if (which == DISPLAY_CORE && !d->procs[DISPLAY_HELPER].pid)
		return -1;
	if (p->ever_started)
		due = p->started_ms + DISPLAY_RESTART_MS;
	return due > now_ms ? due - now_ms : 0;
}

/* What follows a display failure: signal what runs, then hand tty1 back. */
static enum display_next after_failure(const struct display *d,
				       enum display_which *which)
{
	for (int i = 0; i < DISPLAY_COUNT; i++) {
		if (d->procs[i].pid && !d->procs[i].signalled) {
			*which = (enum display_which)i;
			return DISPLAY_SIGNAL;
		}
	}
	if (!running(d) && !d->released)
		return DISPLAY_RELEASE_TTY1;
	return DISPLAY_WAIT;
}

enum display_next display_next(const struct display *d, long long now_ms,
			       enum display_which *which, long long *wait_ms)
{
	*wait_ms = -1;
	if (d->failed && !d->stopping)
		return after_failure(d, which);
	for (int i = 0; i < DISPLAY_COUNT; i++) {
		long long left = wait_for(d, (enum display_which)i, now_ms);

		if (left == 0) {
			*which = (enum display_which)i;
			return DISPLAY_START;
		}
		if (left > 0 && (*wait_ms < 0 || left < *wait_ms))
			*wait_ms = left;
	}
	return DISPLAY_WAIT;
}

void display_started(struct display *d, enum display_which which, long pid,
		     long long now_ms)
{
	struct display_proc *p = &d->procs[which];

	p->pid = pid;
	p->started_ms = now_ms;
	p->ever_started = true;
	p->signalled = false;
}

void display_start_failed(struct display *d)
{
	d->failed = true;
}

/* Counts an end of @p, and says whether it makes the display fail. */
static bool is_failing_end(struct display_proc *p, long long now_ms)
{
	if (now_ms - p->started_ms <= DISPLAY_QUICK_MS)
		p->quick_ends++;
	else
		p->quick_ends = 0;
	return p->quick_ends >= DISPLAY_QUICK_ENDS;
}

enum display_end display_ended(struct display *d, long pid, long long now_ms)
{
	for (int i = 0; pid != 0 && i < DISPLAY_COUNT; i++) {
		struct display_proc *p = &d->procs[i];
		bool was_failed = d->failed;

		if (p->pid != pid)
			continue;
		p->pid = 0;
		if (was_failed || !is_failing_end(p, now_ms))
			return DISPLAY_ENDED;
		d->failed = true;
		return DISPLAY_FAILED;
	}
	return DISPLAY_NOT_OURS;
}

void display_signalled(struct display *d, enum display_which which)
{
	d->procs[which].signalled = true;
}

void display_released(struct display *d)
{
	d->released = true;
}

void display_stop(struct display *d)
{
	d->stopping = true;
}
