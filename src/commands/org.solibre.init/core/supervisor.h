/*
 * The supervisor's decisions (R27, R29 to R32, R34): which console's shell
 * to start and when. Pure: no I/O, no clock, no allocation.
 */
#ifndef CORE_SUPERVISOR_H
#define CORE_SUPERVISOR_H

#include <stdbool.h>
#include <stddef.h>

#define SUPERVISOR_MAX 8	   // as many as the console file's words (R27)
#define SUPERVISOR_NAME_BYTES 32   // a console name such as ttyS0, with room
#define SUPERVISOR_RESTART_MS 1000 // R31: the least between two starts

/**
 * struct supervisor_slot - The state of one console's shell.
 * @name: The console a shell runs on.
 * @pid: The shell's pid, or 0 when none runs.
 * @given_up: Set once its start failed (R29).
 * @ever_started: Set once a start was recorded.
 * @held: Set while the display holds the console (display-core R32, R36): a
 *   held slot isn't started, and isn't given up.
 * @started_ms: The monotonic time of the last start.
 */
struct supervisor_slot {
	char name[SUPERVISOR_NAME_BYTES]; // the console a shell runs on
	long pid;			  // 0 when no shell runs
	bool given_up;
	bool ever_started;
	bool held;
	long long started_ms;
};

/**
 * struct supervisor - Every slot, and whether starts have stopped.
 * @slots: The slots, in console-file order.
 * @count: How many slots are in use.
 * @stopping: Set by supervisor_stop() (R34).
 */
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
 *
 * Return: SUPERVISOR_START for the slot to start now, SUPERVISOR_WAIT when
 * nothing is due, or SUPERVISOR_NONE_LEFT when every console is given up.
 */
enum supervisor_next supervisor_next(const struct supervisor *sup,
				     long long now_ms, size_t *slot,
				     long long *wait_ms);

/**
 * supervisor_started() - Record that the shell of @slot runs.
 * @sup: The supervisor.
 * @slot: The slot.
 * @pid: The shell's pid.
 * @now_ms: The monotonic time.
 */
void supervisor_started(struct supervisor *sup, size_t slot, long pid,
			long long now_ms);

/**
 * supervisor_failed() - Give @slot up (R29).
 * @sup: The supervisor.
 * @slot: The slot.
 */
void supervisor_failed(struct supervisor *sup, size_t slot);

/**
 * supervisor_ended() - Record that a child ended.
 * @sup: The supervisor.
 * @pid: The child.
 *
 * Return: false, changing nothing, when no shell has that pid (R32).
 */
bool supervisor_ended(struct supervisor *sup, long pid);

/**
 * supervisor_stop() - Start no more shells (R34).
 * @sup: The supervisor.
 */
void supervisor_stop(struct supervisor *sup);

/**
 * supervisor_hold() - Keep the shell of a console from starting (R32, R36).
 * @sup: The supervisor.
 * @name: The console, such as "tty1". A name with no slot is ignored.
 */
void supervisor_hold(struct supervisor *sup, const char *name);

/**
 * supervisor_release() - Let the shell of a held console start (R35).
 * @sup: The supervisor.
 * @name: The console.
 *
 * Return: false when no slot has that name.
 */
bool supervisor_release(struct supervisor *sup, const char *name);

/**
 * supervisor_name() - The console of a slot.
 * @sup: The supervisor.
 * @slot: The slot.
 *
 * Return: The console's name.
 */
const char *supervisor_name(const struct supervisor *sup, size_t slot);

#endif /* CORE_SUPERVISOR_H */
