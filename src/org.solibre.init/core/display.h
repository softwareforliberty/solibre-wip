/*
 * The display supervisor's decisions (display-core R32 to R37,
 * seat-helper-split R22 to R25): when to start the device helper, the process
 * helper and the display core, when a run of quick ends is a display failure,
 * what follows one, and when to end the leftover processes of the display
 * identities (scene-workers R52 to R54). Pure: no I/O, no clock, no
 * allocation.
 */
#ifndef CORE_DISPLAY_H
#define CORE_DISPLAY_H

#include <stdbool.h>

#define DISPLAY_RESTART_MS 1000 // R33: the least between two starts
#define DISPLAY_QUICK_MS 10000	// an end this soon after a start is quick
#define DISPLAY_QUICK_ENDS 3	// R35: quick ends in a row that fail it
#define DISPLAY_SWEEP_ROUND_MS \
	100		      // R54: between two rounds of ending leftovers
#define DISPLAY_SWEEP_MS 5000 // R54: how long the rounds go on at most

enum display_which {
	DISPLAY_DEVICE_HELPER,
	DISPLAY_PROCESS_HELPER,
	DISPLAY_CORE,
	DISPLAY_COUNT,
};

/**
 * struct display_proc - One of the three processes.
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
 * struct display - The three processes, and where a display failure stands.
 * @procs: The two helpers' and the core's, by enum display_which.
 * @failed: Set by a start failure or by too many quick ends (R35).
 * @released: Set once tty1 was handed back (R35).
 * @stopping: Set by display_stop() (R37).
 * @sweeping: Set once a round of ending leftovers (R52, R53) was recorded.
 * @swept: Set once the leftovers are ended or given up on, so the start or the
 * release of tty1 that waited for them may go on. Cleared by display_started()
 * and by a display failure.
 * @sweep_all: Whether the rounds recorded end all three identities (R53), not
 * the display's alone (R52).
 * @sweep_began_ms: The time of the first round.
 * @sweep_round_ms: The time of the last round.
 */
struct display {
	struct display_proc procs[DISPLAY_COUNT];
	bool failed;
	bool released;
	bool stopping;
	bool sweeping;
	bool swept;
	bool sweep_all;
	long long sweep_began_ms;
	long long sweep_round_ms;
};

enum display_next {
	DISPLAY_START,	       // start *which now
	DISPLAY_SIGNAL,	       // send SIGTERM to *which (R35)
	DISPLAY_END_LEFTOVERS, // one round of ending leftovers (R52, R53)
	DISPLAY_RELEASE_TTY1,  // neither runs after a failure: hand tty1 back
	DISPLAY_WAIT,	       // nothing is due; *wait_ms until the next, or -1
};

enum display_end {
	DISPLAY_NOT_OURS, // the pid is none of the three's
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
 * The device helper starts first, then the process helper, then the core,
 * which starts only while both helpers run (R22), each no sooner than
 * DISPLAY_RESTART_MS after its previous start (R33). After a failure nothing
 * starts: each process running is signalled once, then tty1 is released once
 * none runs (R35).
 *
 * Before a start of the core after its first (R52), and before tty1 is
 * released, it gives DISPLAY_END_LEFTOVERS until display_leftovers() says the
 * leftovers are done; *which is the process whose start waits. A helper's
 * start is preceded by none (R24). Between two rounds it gives DISPLAY_WAIT,
 * with *wait_ms the time to the next.
 *
 * Return: What to do now.
 */
enum display_next display_next(const struct display *d, long long now_ms,
			       enum display_which *which, long long *wait_ms);

/**
 * display_end_all() - Which identities a round of ending leftovers ends.
 * @d: The display.
 *
 * Return: true for the processes of `display`, `display-worker` and `app`
 * (R53: after a display failure, before tty1 is released), false for
 * `display`'s alone (R52).
 */
bool display_end_all(const struct display *d);

/**
 * display_leftovers() - Record a round of ending leftovers (R54).
 * @d: The display.
 * @all: Whether the round ended all three identities, not the display's alone.
 * @remaining: How many processes were still alive after the round.
 * @now_ms: The monotonic time.
 *
 * None remaining, or DISPLAY_SWEEP_MS since the first round, ends the rounds:
 * the start or the release that waited goes on. A round of a wider scope than
 * the ones before begins the five seconds again, which R53's processes have of
 * their own.
 *
 * Return: Whether to print that processes remain: some do, and the time ran
 * out.
 */
bool display_leftovers(struct display *d, bool all, long remaining,
		       long long now_ms);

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
 * display_find() - Find the process with a pid.
 * @d: The display.
 * @pid: The pid.
 * @which: Receives the process, when one has that pid.
 *
 * Return: Whether one of the three has that pid.
 */
bool display_find(const struct display *d, long pid, enum display_which *which);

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
