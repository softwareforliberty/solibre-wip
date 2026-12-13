#include <string.h>

#include "supervisor.h"
#include "ttys.h"

static struct supervisor_slot *find_slot(struct supervisor *sup,
					 const char *name)
{
	for (size_t i = 0; i < sup->count; i++) {
		if (!strcmp(sup->slots[i].name, name))
			return &sup->slots[i];
	}
	return NULL;
}

void supervisor_init(struct supervisor *sup, const char *const *names, size_t n)
{
	memset(sup, 0, sizeof(*sup));
	for (size_t i = 0; i < n && i < SUPERVISOR_MAX; i++) {
		const char *name = ttys_shell_name(names[i]);
		size_t bytes = strlen(name) + 1;

		if (bytes > SUPERVISOR_NAME_BYTES || find_slot(sup, name))
			continue;
		memcpy(sup->slots[sup->count++].name, name, bytes);
	}
}

/* Milliseconds until a slot may start, or -1 when it can't (R31, R34). */
static long long wait_for(const struct supervisor *sup,
			  const struct supervisor_slot *s, long long now_ms)
{
	long long due = 0;

	if (s->given_up || s->held || s->pid || sup->stopping)
		return -1;
	if (s->ever_started)
		due = s->started_ms + SUPERVISOR_RESTART_MS;
	return due > now_ms ? due - now_ms : 0;
}

static bool any_open(const struct supervisor *sup)
{
	for (size_t i = 0; i < sup->count; i++) {
		if (!sup->slots[i].given_up)
			return true;
	}
	return false;
}

enum supervisor_next supervisor_next(const struct supervisor *sup,
				     long long now_ms, size_t *slot,
				     long long *wait_ms)
{
	*wait_ms = -1;
	for (size_t i = 0; i < sup->count; i++) {
		long long left = wait_for(sup, &sup->slots[i], now_ms);

		if (left == 0) {
			*slot = i;
			return SUPERVISOR_START;
		}
		if (left > 0 && (*wait_ms < 0 || left < *wait_ms))
			*wait_ms = left;
	}
	return any_open(sup) || sup->stopping ? SUPERVISOR_WAIT :
						SUPERVISOR_NONE_LEFT;
}

void supervisor_started(struct supervisor *sup, size_t slot, long pid,
			long long now_ms)
{
	sup->slots[slot].pid = pid;
	sup->slots[slot].started_ms = now_ms;
	sup->slots[slot].ever_started = true;
}

void supervisor_failed(struct supervisor *sup, size_t slot)
{
	sup->slots[slot].given_up = true;
}

bool supervisor_ended(struct supervisor *sup, long pid)
{
	for (size_t i = 0; pid != 0 && i < sup->count; i++) {
		if (sup->slots[i].pid == pid) {
			sup->slots[i].pid = 0;
			return true;
		}
	}
	return false;
}

void supervisor_stop(struct supervisor *sup)
{
	sup->stopping = true;
}

const char *supervisor_name(const struct supervisor *sup, size_t slot)
{
	return sup->slots[slot].name;
}

void supervisor_hold(struct supervisor *sup, const char *name)
{
	struct supervisor_slot *s = find_slot(sup, name);

	if (s)
		s->held = true;
}

bool supervisor_release(struct supervisor *sup, const char *name)
{
	struct supervisor_slot *s = find_slot(sup, name);

	if (!s)
		return false;
	s->held = false;
	return true;
}
