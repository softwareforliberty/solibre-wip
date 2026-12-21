/*
 * The services supervisor's decisions (display-core R32 to R37,
 * seat-helper-split R22 to R25, config-service R56 and R57): when to start
 * each service of a table, when a run of quick ends is the failure of a
 * group, what follows one, when to end the leftover processes of the display
 * identities (scene-workers R52 to R54), and how a service that only backs
 * off is started again. Pure: no I/O, no clock, no allocation.
 */
#ifndef CORE_SERVICES_H
#define CORE_SERVICES_H

#include <stdbool.h>
#include <stddef.h>

#define SERVICES_MAX 5		      // rows of a table
#define SERVICES_GROUPS 4	      // groups of a table
#define SERVICES_RESTART_MS 1000      // R33, R56: the least between two starts
#define SERVICES_BACKOFF_CAP_MS 60000 // R56: the longest wait it doubles to
#define SERVICES_QUICK_MS 10000	      // an end this soon after a start is quick
#define SERVICES_QUICK_ENDS 3 // R35, R56: quick ends in a row that fail it
#define SERVICES_SWEEP_ROUND_MS \
	100		       // R54: between two rounds of ending leftovers
#define SERVICES_SWEEP_MS 5000 // R54: how long the rounds go on at most

/** SERVICE_NEEDS() - The bit of a row in a rule's @needs. */
#define SERVICE_NEEDS(row) (1U << (row))

/**
 * enum service_policy - What quick ends do to a service.
 * @SERVICE_FAILS_GROUP: 3 quick ends in a row, or a start failure, fail the
 *	service's group (display-core R35).
 * @SERVICE_BACKS_OFF: it is started again after a wait that doubles from 1 to
 *	60 seconds while it keeps ending quickly, and fails nothing (R56).
 */
enum service_policy {
	SERVICE_FAILS_GROUP,
	SERVICE_BACKS_OFF,
};

/**
 * struct service_rule - One row of the table.
 * @group: The group a row that fails its group belongs to, below
 *	SERVICES_GROUPS.
 * @needs: The rows that must all be running first, by SERVICE_NEEDS(), or 0.
 * @policy: What quick ends do to it.
 * @sweeps: Its later starts, and the release of its group after a failure,
 *	follow rounds of ending the leftover processes (R52, R53).
 */
struct service_rule {
	int group;
	unsigned int needs;
	enum service_policy policy;
	bool sweeps;
};

/**
 * struct service_proc - The state of one row.
 * @pid: Its pid, or 0 when none runs.
 * @ever_started: Set once a start or a start failure was recorded.
 * @started_ms: The monotonic time of the last start, or start failure.
 * @wait_ms: The wait after that start before the next.
 * @quick_ends: The ends and start failures in a row within SERVICES_QUICK_MS.
 * @signalled: Set once it was told to end after its group's failure.
 * @cannot_start_said: A start failure of this run was already reported.
 * @keeps_failing_said: The keeps-failing note was already given in this run.
 */
struct service_proc {
	long pid;
	bool ever_started;
	long long started_ms;
	long long wait_ms;
	int quick_ends;
	bool signalled;
	bool cannot_start_said;
	bool keeps_failing_said;
};

/**
 * struct services - A table, its rows' state, and where each group stands.
 * @rules: A copy of the table, whose order is the start order.
 * @count: How many rows.
 * @procs: The state of each row.
 * @failed: Per group, set by a start failure or too many quick ends.
 * @released: Per group, set once its terminal was handed back.
 * @stopping: Set by services_stop() (display-core R37).
 * @sweeping: Set once a round of ending leftovers (R52, R53) was recorded.
 * @swept: Set once the leftovers are ended or given up on, so the start or the
 *	release that waited for them may go on. Cleared by the start of a row
 *	that sweeps and by the failure of its group.
 * @sweep_all: Whether the rounds recorded end all three identities (R53), not
 *	the display's alone (R52).
 * @sweep_began_ms: The time of the first round.
 * @sweep_round_ms: The time of the last round.
 */
struct services {
	struct service_rule rules[SERVICES_MAX];
	size_t count;
	struct service_proc procs[SERVICES_MAX];
	bool failed[SERVICES_GROUPS];
	bool released[SERVICES_GROUPS];
	bool stopping;
	bool sweeping;
	bool swept;
	bool sweep_all;
	long long sweep_began_ms;
	long long sweep_round_ms;
};

/**
 * struct service_notes - What an end or a start failure earns, and what the
 *	steps are to print for it, in this order.
 * @ours: The child was a row's. When it is not, nothing else is set.
 * @row: The row it is about.
 * @cannot_start: The first start failure of a run of quick ends.
 * @keeps_failing: The third quick end in a row of a backing-off service,
 *	once until it next runs for more than 10 seconds.
 * @group_failed: This end or start failure fails the row's group.
 */
struct service_notes {
	bool ours;
	size_t row;
	bool cannot_start;
	bool keeps_failing;
	bool group_failed;
};

enum services_next {
	SERVICES_START,		// start row *which now
	SERVICES_SIGNAL,	// send SIGTERM to row *which (R35)
	SERVICES_END_LEFTOVERS, // one round of ending leftovers (R52, R53)
	SERVICES_RELEASE, // the failed group *which has none running: release it
	SERVICES_WAIT,	  // nothing is due; *wait_ms until the next, or -1
};

/**
 * services_init() - Start with nothing run and no failure.
 * @s: The services.
 * @rules: The table, which @s copies.
 * @count: Its rows, up to SERVICES_MAX.
 */
void services_init(struct services *s, const struct service_rule *rules,
		   size_t count);

/**
 * services_next() - Decide the next action.
 * @s: The services.
 * @now_ms: The monotonic time.
 * @which: Receives the row to start or signal, or the group to release.
 * @wait_ms: Receives the wait until the earliest due start, or -1.
 *
 * After a group's failure each of its rows running is signalled once, then
 * the group is released once none runs, and none of its rows starts again.
 * The other rows start in table order, each after the rows it needs run and no
 * sooner than its wait after its previous start.
 *
 * Before a start of a row that sweeps after its first (R52), and before the
 * release of a group that has such a row, it gives SERVICES_END_LEFTOVERS
 * until services_leftovers() says the leftovers are done. A start of a row
 * that does not sweep is preceded by none (R24). Between two rounds the wait
 * is the time to the next, and the other rows go on.
 *
 * Return: What to do now.
 */
enum services_next services_next(const struct services *s, long long now_ms,
				 size_t *which, long long *wait_ms);

/**
 * services_started() - Record that a row runs.
 * @s: The services.
 * @which: The row.
 * @pid: Its pid.
 * @now_ms: The monotonic time.
 */
void services_started(struct services *s, size_t which, long pid,
		      long long now_ms);

/**
 * services_start_failed() - Record that a row could not start.
 * @s: The services.
 * @which: The row.
 * @now_ms: The monotonic time.
 *
 * A start failure fails the group of a row that fails its group, and counts
 * as a quick end of one that backs off.
 *
 * Return: What to print.
 */
struct service_notes services_start_failed(struct services *s, size_t which,
					   long long now_ms);

/**
 * services_ended() - Record that a child ended.
 * @s: The services.
 * @pid: The child.
 * @now_ms: The monotonic time.
 *
 * Return: What to print. Not ours, changing nothing, when no row has that pid.
 * Nothing but ours after a group's failure: every end after one is just an
 * end.
 */
struct service_notes services_ended(struct services *s, long pid,
				    long long now_ms);

/**
 * services_find() - Find the row with a pid.
 * @s: The services.
 * @pid: The pid.
 * @row: Receives the row, when one has that pid.
 *
 * Return: Whether a row has that pid.
 */
bool services_find(const struct services *s, long pid, size_t *row);

/**
 * services_end_all() - Which identities a round of ending leftovers ends.
 * @s: The services.
 *
 * Return: true for the processes of `display`, `display-worker` and `app`
 * (R53: after the failure of a group that sweeps, before its release), false
 * for `display`'s alone (R52).
 */
bool services_end_all(const struct services *s);

/**
 * services_leftovers() - Record a round of ending leftovers (R54).
 * @s: The services.
 * @all: Whether the round ended all three identities, not the display's alone.
 * @remaining: How many processes were still alive after the round.
 * @now_ms: The monotonic time.
 *
 * None remaining, or SERVICES_SWEEP_MS since the first round, ends the rounds:
 * the start or the release that waited goes on. A round of a wider scope than
 * the ones before begins the five seconds again, which R53's processes have of
 * their own.
 *
 * Return: Whether to print that processes remain: some do, and the time ran
 * out.
 */
bool services_leftovers(struct services *s, bool all, long remaining,
			long long now_ms);

/**
 * services_signalled() - Record that a row was told to end (R35).
 * @s: The services.
 * @which: The row.
 */
void services_signalled(struct services *s, size_t which);

/**
 * services_released() - Record that a group's terminal was handed back (R35).
 * @s: The services.
 * @group: The group.
 */
void services_released(struct services *s, size_t group);

/**
 * services_stop() - Start and signal no more (display-core R37, R56).
 * @s: The services.
 */
void services_stop(struct services *s);

#endif /* CORE_SERVICES_H */
