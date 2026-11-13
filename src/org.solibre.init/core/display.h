/*
 * The display supervisor's decisions (display-core R32 to R37): when to start
 * the seat helper and the display core, when a run of quick ends is a display
 * failure, and what follows one. Pure: no I/O, no clock, no allocation.
 */
#ifndef CORE_DISPLAY_H
#define CORE_DISPLAY_H

#include <stdbool.h>

#define DISPLAY_RESTART_MS 1000 // R33: the least between two starts
#define DISPLAY_QUICK_MS 10000	// an end this soon after a start is quick
#define DISPLAY_QUICK_ENDS 3	// R35: quick ends in a row that fail it

enum display_which {
	DISPLAY_HELPER,
	DISPLAY_CORE,
	DISPLAY_COUNT,
};

/**
 * struct display_proc - One of the two processes.
 * @pid: Its pid, or 0 when none runs.
 * @ever_started: Set once a start was recorded.
 * @started_ms: The monotonic time of the last start.
 * @quick_ends: The ends in a row within DISPLAY_QUICK_MS of their start.
 * @signalled: Set once it was told to end after a display failure.
 */
struct display_proc {
	long pid;
	bool ever_started;
	long long started_ms;
	int quick_ends;
	bool signalled;
};

/**
 * struct display - Both processes, and where a display failure stands.
 * @procs: The helper's and the core's, by enum display_which.
 * @failed: Set by a start failure or by too many quick ends (R35).
 * @released: Set once tty1 was handed back (R35).
 * @stopping: Set by display_stop() (R37).
 */
struct display {
	struct display_proc procs[DISPLAY_COUNT];
	bool failed;
	bool released;
	bool stopping;
};

enum display_next {
	DISPLAY_START,	      // start *which now
	DISPLAY_SIGNAL,	      // send SIGTERM to *which (R35)
	DISPLAY_RELEASE_TTY1, // neither runs after a failure: hand tty1 back
	DISPLAY_WAIT,	      // nothing is due; *wait_ms until the next, or -1
};

enum display_end {
	DISPLAY_NOT_OURS, // the pid is neither the helper's nor the core's
	DISPLAY_ENDED,	  // it ended, and it is restarted in due time
	DISPLAY_FAILED,	  // this end is the display failure (R35)
};

/**
 * display_init() - Start with nothing run and no failure.
 * @d: The display.
 */
void display_init(struct display *d);

/**
 * display_next() - Decide the next action.
 * @d: The display.
 * @now_ms: The monotonic time.
 * @which: Receives the process to start or to signal.
 * @wait_ms: Receives the wait until the earliest due start, or -1.
 *
 * The helper starts before the core (R32), each no sooner than
 * DISPLAY_RESTART_MS after its previous start (R33). After a failure nothing
 * starts: each process running is signalled once, then tty1 is released once
 * neither runs (R35).
 *
 * Return: What to do now.
 */
enum display_next display_next(const struct display *d, long long now_ms,
			       enum display_which *which, long long *wait_ms);

/**
 * display_started() - Record that a process runs.
 * @d: The display.
 * @which: The process.
 * @pid: Its pid.
 * @now_ms: The monotonic time.
 */
void display_started(struct display *d, enum display_which which, long pid,
		     long long now_ms);

/**
 * display_start_failed() - Record a start failure, which is a display failure.
 * @d: The display.
 */
void display_start_failed(struct display *d);

/**
 * display_ended() - Record that a child ended.
 * @d: The display.
 * @pid: The child.
 * @now_ms: The monotonic time.
 *
 * Return: DISPLAY_NOT_OURS, changing nothing, when no process has that pid.
 * DISPLAY_FAILED when this end makes the third quick one in a row of its
 * process. DISPLAY_ENDED otherwise, including every end after a failure.
 */
enum display_end display_ended(struct display *d, long pid, long long now_ms);

/**
 * display_signalled() - Record that a process was told to end (R35).
 * @d: The display.
 * @which: The process.
 */
void display_signalled(struct display *d, enum display_which which);

/**
 * display_released() - Record that tty1 was handed back (R35).
 * @d: The display.
 */
void display_released(struct display *d);

/**
 * display_stop() - Start and signal no more (R37).
 * @d: The display.
 */
void display_stop(struct display *d);

#endif /* CORE_DISPLAY_H */
