/*
 * The supervisor's decisions (R27, R29 to R32, R34): which console's shell
 * to start and when. Pure: no I/O, no clock, no allocation.
 */
#ifndef CORE_SUPERVISOR_H
#define CORE_SUPERVISOR_H

#include <stdbool.h>
#include <stddef.h>

#define SUPERVISOR_MAX 8
#define SUPERVISOR_NAME_BYTES 32
#define SUPERVISOR_RESTART_MS 1000

struct supervisor_slot {
	char name[SUPERVISOR_NAME_BYTES]; // the console a shell runs on
	long pid;			  // 0 when no shell runs
	bool given_up;
	bool ever_started;
	long long started_ms;
};

struct supervisor {
	struct supervisor_slot slots[SUPERVISOR_MAX];
	size_t count;
	bool stopping;
};

enum supervisor_next {
	SUPERVISOR_START,     // start the shell of *slot now
	SUPERVISOR_WAIT,      // nothing is due; *wait_ms until the next, or -1
	SUPERVISOR_NONE_LEFT, // every console is given up (R30)
};

/**
 * supervisor_init() - Fill the slots from console names (R27).
 * @sup: The supervisor.
 * @names: The names, in file order.
 * @n: How many.
 *
 * Maps each name to its shell's console, drops repeats, and reads only the
 * first SUPERVISOR_MAX names. A name of SUPERVISOR_NAME_BYTES or more gets
 * no slot.
 */
void supervisor_init(struct supervisor *sup, const char *const *names,
		     size_t n);

/**
 * supervisor_next() - Decide the next action.
 * @sup: The supervisor.
 * @now_ms: The monotonic time.
 * @slot: Receives the slot to start.
 * @wait_ms: Receives the wait until the earliest due start, or -1.
 */
enum supervisor_next supervisor_next(const struct supervisor *sup,
				     long long now_ms, size_t *slot,
				     long long *wait_ms);

/** supervisor_started() - Record that the shell of @slot runs as @pid. */
void supervisor_started(struct supervisor *sup, size_t slot, long pid,
			long long now_ms);

/** supervisor_failed() - Give @slot up (R29). */
void supervisor_failed(struct supervisor *sup, size_t slot);

/**
 * supervisor_ended() - Record that a child ended.
 * @sup: The supervisor.
 * @pid: The child.
 *
 * Return: false, changing nothing, when no shell has that pid (R32).
 */
bool supervisor_ended(struct supervisor *sup, long pid);

/** supervisor_stop() - Start no more shells (R34). */
void supervisor_stop(struct supervisor *sup);

/** supervisor_name() - The console of a slot. */
const char *supervisor_name(const struct supervisor *sup, size_t slot);

#endif /* CORE_SUPERVISOR_H */
