#include <stddef.h>
#include <string.h>

#include "services.h"

void services_init(struct services *s, const struct service_rule *rules,
		   size_t count)
{
	memset(s, 0, sizeof(*s));
	s->count = count < SERVICES_MAX ? count : SERVICES_MAX;
	memcpy(s->rules, rules, s->count * sizeof(rules[0]));
	for (size_t i = 0; i < s->count; i++)
		s->procs[i].wait_ms = SERVICES_RESTART_MS;
}

/* Whether the row's group has failed, which only a row that fails it feels. */
static bool group_failed(const struct services *s, size_t row)
{
	const struct service_rule *rule = &s->rules[row];

	return rule->policy == SERVICE_FAILS_GROUP && s->failed[rule->group];
}

/* A test of a row, for group_any(). */
typedef bool (*row_test)(const struct service_rule *rule,
			 const struct service_proc *proc);

/* Whether any row of the group passes the test. */
static bool group_any(const struct services *s, size_t group, row_test test)
{
	for (size_t i = 0; i < s->count; i++) {
		if ((size_t)s->rules[i].group == group &&
		    test(&s->rules[i], &s->procs[i]))
			return true;
	}
	return false;
}

/* A row that sweeps leftovers before its group's release. */
static bool sweeps_row(const struct service_rule *rule,
		       const struct service_proc *proc)
{
	(void)proc;
	return rule->sweeps;
}

/* A running row that fails its group. */
static bool runs_row(const struct service_rule *rule,
		     const struct service_proc *proc)
{
	return rule->policy == SERVICE_FAILS_GROUP && proc->pid;
}

/* Whether a row of the group sweeps leftovers before the group's release. */
static bool group_sweeps(const struct services *s, size_t group)
{
	return group_any(s, group, sweeps_row);
}

/* The group fails, and its rounds of ending leftovers begin (R53). */
static void fail_group(struct services *s, int group)
{
	s->failed[group] = true;
	if (group_sweeps(s, (size_t)group)) {
		s->sweeping = false;
		s->swept = false;
	}
}

/* Whether every row the row needs runs. */
static bool needs_run(const struct services *s, size_t row)
{
	for (size_t i = 0; i < s->count; i++) {
		if ((s->rules[row].needs & SERVICE_NEEDS(i)) &&
		    !s->procs[i].pid)
			return false;
	}
	return true;
}

/* Whether a row of the group, which fails it, runs. */
static bool group_runs(const struct services *s, size_t group)
{
	return group_any(s, group, runs_row);
}

/* Milliseconds until a row may start, or -1 when it can't (R32, R33, R56). */
static long long wait_for(const struct services *s, size_t row,
			  long long now_ms)
{
	const struct service_proc *p = &s->procs[row];
	long long due = 0;

	if (group_failed(s, row) || s->stopping || p->pid)
		return -1;
	if (!needs_run(s, row))
		return -1;
	if (p->ever_started)
		due = p->started_ms + p->wait_ms;
	return due > now_ms ? due - now_ms : 0;
}

/* The first row of a failed group that runs and was not signalled yet. */
static bool signal_due(const struct services *s, size_t *row)
{
	for (size_t i = 0; i < s->count; i++) {
		if (group_failed(s, i) && s->procs[i].pid &&
		    !s->procs[i].signalled) {
			*row = i;
			return true;
		}
	}
	return false;
}

/* The first failed group with none running, whose release is still due. */
static bool release_due(const struct services *s, size_t *group)
{
	for (size_t g = 0; g < SERVICES_GROUPS; g++) {
		if (s->failed[g] && !s->released[g] && !group_runs(s, g)) {
			*group = g;
			return true;
		}
	}
	return false;
}

/* Folds a wait into the earliest one. */
static void earliest(long long *wait_ms, long long left)
{
	if (*wait_ms < 0 || left < *wait_ms)
		*wait_ms = left;
}

/*
 * Whether the next round of ending leftovers is due; when it is not, the wait
 * to it is folded into @wait_ms.
 */
static bool round_due(const struct services *s, long long now_ms,
		      long long *wait_ms)
{
	long long due = s->sweep_round_ms + SERVICES_SWEEP_ROUND_MS;

	if (s->sweeping && due > now_ms) {
		earliest(wait_ms, due - now_ms);
		return false;
	}
	return true;
}

/* Whether a row whose wait is over waits for a sweep that is not done (R24). */
static bool sweep_first(const struct services *s, size_t row)
{
	return s->rules[row].sweeps && s->procs[row].ever_started && !s->swept;
}

/*
 * The release of a failed group, or the round of ending leftovers it waits
 * for. Return: whether one is due now, in @what.
 */
static bool group_step(const struct services *s, long long now_ms,
		       size_t *which, long long *wait_ms,
		       enum services_next *what)
{
	if (!release_due(s, which))
		return false;
	if (!group_sweeps(s, *which) || s->swept) {
		*what = SERVICES_RELEASE;
		return true;
	}
	if (!round_due(s, now_ms, wait_ms))
		return false;
	*what = SERVICES_END_LEFTOVERS;
	return true;
}

/*
 * The first row whose wait is over, to start, or to sweep for first. Rows
 * still waiting fold their waits into @wait_ms. Return: whether one is due
 * now, in @what.
 */
static bool row_step(const struct services *s, long long now_ms, size_t *which,
		     long long *wait_ms, enum services_next *what)
{
	for (size_t i = 0; i < s->count; i++) {
		long long left = wait_for(s, i, now_ms);

		if (left > 0)
			earliest(wait_ms, left);
		if (left != 0)
			continue;
		*which = i;
		*what = SERVICES_START;
		if (!sweep_first(s, i))
			return true;
		*what = SERVICES_END_LEFTOVERS;
		if (round_due(s, now_ms, wait_ms))
			return true;
	}
	return false;
}

enum services_next services_next(const struct services *s, long long now_ms,
				 size_t *which, long long *wait_ms)
{
	enum services_next what = SERVICES_WAIT;

	*wait_ms = -1;
	if (!s->stopping && signal_due(s, which))
		return SERVICES_SIGNAL;
	if (!s->stopping && group_step(s, now_ms, which, wait_ms, &what))
		return what;
	if (row_step(s, now_ms, which, wait_ms, &what))
		return what;
	return SERVICES_WAIT;
}

void services_started(struct services *s, size_t which, long pid,
		      long long now_ms)
{
	struct service_proc *p = &s->procs[which];

	p->pid = pid;
	p->started_ms = now_ms;
	p->ever_started = true;
	p->signalled = false;
	if (s->rules[which].sweeps) {
		s->sweeping = false;
		s->swept = false;
	}
}

/*
 * The wait after one more quick end of a row that backs off: 1 second after
 * the first, then double, up to the cap (R56).
 */
static void back_off(struct service_proc *p)
{
	if (p->quick_ends <= 1)
		p->wait_ms = SERVICES_RESTART_MS;
	else if (p->wait_ms * 2 > SERVICES_BACKOFF_CAP_MS)
		p->wait_ms = SERVICES_BACKOFF_CAP_MS;
	else
		p->wait_ms *= 2;
}

/* Counts a quick end or start failure of a row, and notes what it earns. */
static void count_quick_end(struct services *s, size_t row,
			    struct service_notes *notes)
{
	const struct service_rule *rule = &s->rules[row];
	struct service_proc *p = &s->procs[row];

	p->quick_ends++;
	if (rule->policy == SERVICE_BACKS_OFF) {
		back_off(p);
		if (p->quick_ends >= SERVICES_QUICK_ENDS &&
		    !p->keeps_failing_said) {
			p->keeps_failing_said = true;
			notes->keeps_failing = true;
		}
	} else if (p->quick_ends >= SERVICES_QUICK_ENDS) {
		fail_group(s, rule->group);
		notes->group_failed = true;
	}
}

struct service_notes services_start_failed(struct services *s, size_t which,
					   long long now_ms)
{
	struct service_notes notes = { .ours = true, .row = which };
	struct service_proc *p = &s->procs[which];
	const struct service_rule *rule = &s->rules[which];

	p->started_ms = now_ms;
	p->ever_started = true;
	if (!p->cannot_start_said) {
		p->cannot_start_said = true;
		notes.cannot_start = true;
	}
	if (rule->policy == SERVICE_FAILS_GROUP) {
		fail_group(s, rule->group);
		notes.group_failed = true;
		return notes;
	}
	count_quick_end(s, which, &notes);
	return notes;
}

/* A run of more than SERVICES_QUICK_MS starts a new run of quick ends. */
static void begin_new_run(struct service_proc *p)
{
	p->quick_ends = 0;
	p->wait_ms = SERVICES_RESTART_MS;
	p->cannot_start_said = false;
	p->keeps_failing_said = false;
}

struct service_notes services_ended(struct services *s, long pid,
				    long long now_ms)
{
	struct service_notes notes = { 0 };

	for (size_t i = 0; pid != 0 && i < s->count; i++) {
		struct service_proc *p = &s->procs[i];
		bool was_failed = group_failed(s, i);

		if (p->pid != pid)
			continue;
		p->pid = 0;
		notes.ours = true;
		notes.row = i;
		if (was_failed)
			return notes;
		if (now_ms - p->started_ms > SERVICES_QUICK_MS)
			begin_new_run(p);
		else
			count_quick_end(s, i, &notes);
		return notes;
	}
	return notes;
}

bool services_find(const struct services *s, long pid, size_t *row)
{
	for (size_t i = 0; pid != 0 && i < s->count; i++) {
		if (s->procs[i].pid != pid)
			continue;
		*row = i;
		return true;
	}
	return false;
}

bool services_end_all(const struct services *s)
{
	for (size_t g = 0; g < SERVICES_GROUPS; g++) {
		if (s->failed[g] && group_sweeps(s, g))
			return true;
	}
	return false;
}

bool services_leftovers(struct services *s, bool all, long remaining,
			long long now_ms)
{
	if (all && !s->sweep_all)
		s->sweeping = false;
	s->sweep_all = all;
	if (!s->sweeping)
		s->sweep_began_ms = now_ms;
	s->sweeping = true;
	s->sweep_round_ms = now_ms;
	if (remaining <= 0) {
		s->swept = true;
		return false;
	}
	if (now_ms - s->sweep_began_ms < SERVICES_SWEEP_MS)
		return false;
	s->swept = true;
	return true;
}

void services_signalled(struct services *s, size_t which)
{
	s->procs[which].signalled = true;
}

void services_released(struct services *s, size_t group)
{
	s->released[group] = true;
}

void services_stop(struct services *s)
{
	s->stopping = true;
}
