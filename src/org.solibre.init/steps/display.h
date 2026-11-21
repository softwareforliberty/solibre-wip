/*
 * The display's processes (display-core R1, R13, R33 to R35; seat-helper-split
 * R22, R23): starting the device helper, the process helper and the display
 * core as services, ending them after a display failure, and handing tty1
 * back. It reaches Linux only through sys/.
 */
#ifndef STEPS_DISPLAY_H
#define STEPS_DISPLAY_H

#include <stdbool.h>
#include <sys/types.h>

#include "../core/display.h"
#include "../core/supervisor.h"
#include "../sys/pid1.h"

/**
 * display_step_start() - Start a helper or the core as a service.
 * @p: The process state.
 * @d: The display.
 * @which: The process to start.
 * @now_ms: The monotonic time.
 *
 * A start failure prints R23's line (R34's for the core), then R35's, since
 * it is a display failure.
 */
void display_step_start(const struct pid1 *p, struct display *d,
			enum display_which which, long long now_ms);

/**
 * display_step_ended() - Give an ended child to the display.
 * @p: The process state.
 * @d: The display.
 * @pid: The child that ended.
 * @signal: The signal that ended it, or 0 when it exited.
 * @now_ms: When it was reaped, on the monotonic clock.
 *
 * Prints R35's line when this end is the display failure. For an end by a
 * signal it writes `init: <the process> ended by signal <n>` to the kernel
 * log alone (R22). The display prints nothing else when one of its processes
 * ends (R33).
 *
 * Return: Whether the child was one of the three.
 */
bool display_step_ended(const struct pid1 *p, struct display *d, pid_t pid,
			int signal, long long now_ms);

/**
 * display_step_signal() - Send SIGTERM to a running process (R35).
 * @d: The display.
 * @which: The process.
 */
void display_step_signal(struct display *d, enum display_which which);

/**
 * display_step_end_leftovers() - One round of ending leftover processes (R52,
 * R53, R54).
 * @p: The process state.
 * @d: The display.
 * @now_ms: The monotonic time.
 *
 * Ends the processes of `display`, and when display_end_all() says so of
 * `display-worker` and `app` too. Prints R54's line when some remain after 5
 * seconds.
 */
void display_step_end_leftovers(const struct pid1 *p, struct display *d,
				long long now_ms);

/**
 * display_step_release() - Hand tty1 back after a display failure (R35).
 * @d: The display.
 * @sup: The supervisor, whose tty1 slot is held.
 *
 * When tty1 is a console, discards the input pending on it, so keys typed
 * into the scene don't reach the shell, and lets the supervisor start a shell
 * there.
 */
void display_step_release(struct display *d, struct supervisor *sup);

#endif /* STEPS_DISPLAY_H */
