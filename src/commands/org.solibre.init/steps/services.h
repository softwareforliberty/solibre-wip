/*
 * The services init supervises (display-core R1, R13, R33 to R35;
 * seat-helper-split R22, R23; config-service R56, R57): the device helper, the
 * process helper and the display core, from one table. It starts each as a
 * service, ends a group after its failure, ends the leftovers of the display
 * identities and hands tty1 back. It reaches Linux only through sys/.
 */
#ifndef STEPS_SERVICES_H
#define STEPS_SERVICES_H

#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>

#include "../core/services.h"
#include "../core/supervisor.h"
#include "../sys/pid1.h"

/* The rows of the table, which is also the start order. */
enum service_index {
	SERVICE_CONFIG,
	SERVICE_PINNED_PLACES,
	SERVICE_DEVICE_HELPER,
	SERVICE_PROCESS_HELPER,
	SERVICE_DISPLAY_CORE,
	SERVICE_ROWS,
};

/* The group the display's three processes share. */
#define SERVICE_GROUP_DISPLAY 1

/**
 * struct service_row - One service: what to decide by, what to run and say.
 * @rule: The rule the pure supervisor decides by.
 * @bundle: The bundle of its program, under the services folder.
 * @command: Its program, and its first argument.
 * @text: What it is called in a start failure's line.
 * @failing: The line for its group's failure, or its keeping on failing.
 * @uid: The user it runs as.
 * @gid: The group it runs as.
 * @takes_edition: Its second argument is the edition id.
 * @prepare: Run once per boot, before the loop. May be NULL.
 * @before_start: Run before each start, where a failure is a start failure.
 *	May be NULL.
 * @on_release: Run when its group has failed and is being released. May be
 *	NULL.
 */
struct service_row {
	struct service_rule rule;
	const char *bundle;
	const char *command;
	const char *text;
	const char *failing;
	uid_t uid;
	gid_t gid;
	bool takes_edition;
	void (*prepare)(const struct pid1 *p, const char *edition);
	int (*before_start)(const struct service_row *row);
	void (*on_release)(struct supervisor *sup);
};

/**
 * services_step_init() - Start with nothing run and no failure.
 * @s: The services, which receive a copy of the table's rules.
 */
void services_step_init(struct services *s);

/**
 * services_step_prepare() - Run each row's once-per-boot preparation.
 * @p: The process state.
 * @edition: The edition id.
 */
void services_step_prepare(const struct pid1 *p, const char *edition);

/**
 * services_step_program_path() - The path of a row's program.
 * @out: Receives the path.
 * @size: The bytes @out holds.
 * @row: The row.
 *
 * Return: 0, or a negative errno, -ENAMETOOLONG when the path does not fit.
 */
int services_step_program_path(char *out, size_t size,
			       const struct service_row *row);

/**
 * services_step_start() - Start one row as a service.
 * @p: The process state.
 * @s: The services.
 * @which: The row to start.
 * @now_ms: The monotonic time.
 * @edition: The edition id, which a row that takes it is given.
 *
 * A start failure prints what services_start_failed() gives (R23, R34, R35,
 * R56).
 */
void services_step_start(const struct pid1 *p, struct services *s, size_t which,
			 long long now_ms, const char *edition);

/**
 * services_step_ended() - Give an ended child to the services.
 * @p: The process state.
 * @s: The services.
 * @pid: The child that ended.
 * @signal: The signal that ended it, or 0 when it exited.
 * @now_ms: When it was reaped, on the monotonic clock.
 *
 * Prints what the end earns (R35, R56) and nothing else (R33, R56). For an
 * end by a signal it writes `init: <the service> ended by signal <n>` to the
 * kernel log alone (seat-helper-split R22).
 *
 * Return: Whether the child was a service's.
 */
bool services_step_ended(const struct pid1 *p, struct services *s, pid_t pid,
			 int signal, long long now_ms);

/**
 * services_step_signal() - Send SIGTERM to a running row (R35).
 * @s: The services.
 * @which: The row.
 */
void services_step_signal(struct services *s, size_t which);

/**
 * services_step_end_leftovers() - One round of ending leftover processes (R52,
 * R53, R54).
 * @p: The process state.
 * @s: The services.
 * @now_ms: The monotonic time.
 *
 * Ends the processes of `display`, and when services_end_all() says so of
 * `display-worker` and `app` too. Prints R54's line when some remain after 5
 * seconds.
 */
void services_step_end_leftovers(const struct pid1 *p, struct services *s,
				 long long now_ms);

/**
 * services_step_release() - Hand a failed group back (R35).
 * @s: The services.
 * @group: The failed group.
 * @sup: The supervisor, whose tty1 slot is held.
 *
 * Runs the release of each row of the group. The display's, when tty1 is a
 * console, discards the input pending on it, so keys typed into the scene
 * don't reach the shell, and lets the supervisor start a shell there.
 */
void services_step_release(struct services *s, size_t group,
			   struct supervisor *sup);

#endif /* STEPS_SERVICES_H */
