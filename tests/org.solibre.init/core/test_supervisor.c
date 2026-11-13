/* Covers: console-shell R27, R29, R30, R31, R32, R34, Q2; display-core R32, R35, R36, R46 */
#include "../../support/check.h"
#include "../../../src/org.solibre.init/core/supervisor.h"

#define NO_SLOT 99

static struct supervisor sup;
static size_t slot;
static long long wait_ms;

static void init(const char *const *names, size_t n)
{
	supervisor_init(&sup, names, n);
	slot = NO_SLOT;
	wait_ms = 0;
}

static enum supervisor_next next(long long now_ms)
{
	return supervisor_next(&sup, now_ms, &slot, &wait_ms);
}

static void init_maps_tty0_drops_repeats_and_keeps_file_order(void)
{
	const char *const names[] = { "ttyS0", "tty0", "tty1", "ttyS0" };

	init(names, 4);
	CHECK(sup.count == 2);
	CHECK_STR(supervisor_name(&sup, 0), "ttyS0");
	CHECK_STR(supervisor_name(&sup, 1), "tty1");
}

static void init_keeps_eight_names_and_ignores_the_ninth(void)
{
	const char *const names[] = { "a", "b", "c", "d", "e",
				      "f", "g", "h", "i" };

	init(names, 8);
	CHECK(sup.count == 8);
	init(names, 9);
	CHECK(sup.count == 8);
	CHECK_STR(supervisor_name(&sup, 7), "h");
}

static void init_counts_a_repeat_among_the_first_eight(void)
{
	const char *const names[] = { "a", "a", "b", "c", "d",
				      "e", "f", "g", "h" };

	init(names, 9);
	/* Only 8 names are read, one a repeat: "h" is the ninth name. */
	CHECK(sup.count == 7);
	CHECK_STR(supervisor_name(&sup, 6), "g");
}

static void init_skips_a_name_of_32_bytes_or_more(void)
{
	const char *const names[] = { "0123456789012345678901234567890",
				      "01234567890123456789012345678901",
				      "ttyS0" };

	init(names, 3);
	CHECK(sup.count == 2);
	CHECK_STR(supervisor_name(&sup, 0), names[0]);
	CHECK_STR(supervisor_name(&sup, 1), "ttyS0");
}

static void init_keeps_an_empty_name_as_a_name(void)
{
	const char *const names[] = { "" };

	init(names, 1);
	CHECK(sup.count == 1);
}

static void init_with_no_names_leaves_no_slot(void)
{
	init(NULL, 0);
	CHECK(sup.count == 0);
	CHECK(next(0) == SUPERVISOR_NONE_LEFT);
}

static void next_starts_every_slot_in_order_then_waits_for_nothing(void)
{
	const char *const names[] = { "ttyS0", "tty1" };

	init(names, 2);
	CHECK(next(0) == SUPERVISOR_START);
	CHECK(slot == 0);
	supervisor_started(&sup, 0, 100, 0);
	CHECK(next(0) == SUPERVISOR_START);
	CHECK(slot == 1);
	supervisor_started(&sup, 1, 101, 0);
	CHECK(next(0) == SUPERVISOR_WAIT);
	CHECK(wait_ms == -1);
}

static void next_restarts_1000_ms_after_the_last_start(void)
{
	const char *const names[] = { "ttyS0" };

	init(names, 1);
	supervisor_started(&sup, 0, 100, 5000);
	CHECK(supervisor_ended(&sup, 100));
	CHECK(next(5400) == SUPERVISOR_WAIT);
	CHECK(wait_ms == 600);
	CHECK(next(5999) == SUPERVISOR_WAIT);
	CHECK(wait_ms == 1);
	CHECK(next(6000) == SUPERVISOR_START);
	CHECK(slot == 0);
	CHECK(next(9000) == SUPERVISOR_START);
}

static void next_waits_for_the_earliest_due_slot(void)
{
	const char *const names[] = { "ttyS0", "tty1" };

	init(names, 2);
	supervisor_started(&sup, 0, 100, 0);
	supervisor_started(&sup, 1, 101, 300);
	CHECK(supervisor_ended(&sup, 101));
	CHECK(supervisor_ended(&sup, 100));
	CHECK(next(400) == SUPERVISOR_WAIT);
	CHECK(wait_ms == 600);
	supervisor_started(&sup, 1, 102, 400);
	CHECK(next(400) == SUPERVISOR_WAIT);
	CHECK(wait_ms == 600);
}

static void next_ignores_a_slot_given_up_and_reports_none_left(void)
{
	const char *const names[] = { "ttyS0", "tty1" };

	init(names, 2);
	supervisor_failed(&sup, 0);
	CHECK(next(0) == SUPERVISOR_START);
	CHECK(slot == 1);
	supervisor_failed(&sup, 1);
	CHECK(next(0) == SUPERVISOR_NONE_LEFT);
}

static void a_given_up_slot_ends_the_wait_of_the_others_only(void)
{
	const char *const names[] = { "ttyS0", "tty1" };

	init(names, 2);
	supervisor_started(&sup, 0, 100, 0);
	supervisor_failed(&sup, 1);
	CHECK(next(10) == SUPERVISOR_WAIT);
	CHECK(wait_ms == -1);
}

static void an_open_slot_after_a_given_up_one_keeps_the_supervisor_waiting(void)
{
	const char *const names[] = { "ttyS0", "tty1" };

	init(names, 2);
	supervisor_failed(&sup, 0);
	supervisor_started(&sup, 1, 101, 0);
	CHECK(next(10) == SUPERVISOR_WAIT);
}

static void ended_clears_the_pid_of_the_last_slot_once(void)
{
	const char *const names[] = { "a", "b", "c", "d", "e", "f", "g", "h" };

	init(names, 8);
	supervisor_started(&sup, 7, 207, 0);
	CHECK(supervisor_ended(&sup, 207));
	CHECK(!supervisor_ended(&sup, 207));
	CHECK(sup.slots[7].pid == 0);
}

static void ended_changes_nothing_for_a_pid_that_is_no_shells(void)
{
	const char *const names[] = { "ttyS0" };

	init(names, 1);
	supervisor_started(&sup, 0, 100, 0);
	CHECK(!supervisor_ended(&sup, 555));
	CHECK(!supervisor_ended(&sup, 0));
	CHECK(sup.slots[0].pid == 100);
	CHECK(next(5000) == SUPERVISOR_WAIT);
	CHECK(wait_ms == -1);
}

static void ended_ignores_pid_zero_of_a_slot_without_a_shell(void)
{
	const char *const names[] = { "ttyS0" };

	init(names, 1);
	CHECK(!supervisor_ended(&sup, 0));
	CHECK(next(0) == SUPERVISOR_START);
}

static void stop_starts_nothing_more_but_keeps_waiting(void)
{
	const char *const names[] = { "ttyS0" };

	init(names, 1);
	supervisor_stop(&sup);
	CHECK(next(0) == SUPERVISOR_WAIT);
	CHECK(wait_ms == -1);
}

static void stop_keeps_waiting_even_when_every_slot_gave_up(void)
{
	const char *const names[] = { "ttyS0" };

	init(names, 1);
	supervisor_failed(&sup, 0);
	supervisor_stop(&sup);
	CHECK(next(0) == SUPERVISOR_WAIT);
}

static void hold_keeps_one_slot_from_starting_and_starts_the_others(void)
{
	const char *const names[] = { "ttyS0", "tty1", "tty2" };

	init(names, 3);
	supervisor_hold(&sup, "ttyS0");
	CHECK(next(0) == SUPERVISOR_START);
	CHECK(slot == 1);
	supervisor_started(&sup, 1, 100, 0);
	CHECK(next(0) == SUPERVISOR_START);
	CHECK(slot == 2);
	supervisor_started(&sup, 2, 101, 0);
	CHECK(next(0) == SUPERVISOR_WAIT);
	CHECK(wait_ms == -1);
}

static void a_held_slot_is_not_given_up(void)
{
	const char *const names[] = { "tty1" };

	init(names, 1);
	supervisor_hold(&sup, "tty1");
	CHECK(next(0) == SUPERVISOR_WAIT);
	CHECK(wait_ms == -1);
}

static void release_lets_the_slot_start_at_once(void)
{
	const char *const names[] = { "tty1" };

	init(names, 1);
	supervisor_hold(&sup, "tty1");
	CHECK(supervisor_release(&sup, "tty1"));
	CHECK(next(0) == SUPERVISOR_START);
	CHECK(slot == 0);
}

static void hold_and_release_ignore_a_name_with_no_slot(void)
{
	const char *const names[] = { "ttyS0" };

	init(names, 1);
	supervisor_hold(&sup, "tty1");
	CHECK(!supervisor_release(&sup, "tty1"));
	CHECK(next(0) == SUPERVISOR_START);
	CHECK(slot == 0);
}

static void hold_names_the_console_a_name_maps_to(void)
{
	const char *const names[] = { "tty0", "ttyS0" };

	init(names, 2);
	supervisor_hold(&sup, "tty1");
	CHECK(next(0) == SUPERVISOR_START);
	CHECK(slot == 1);
}

int main(void)
{
	init_maps_tty0_drops_repeats_and_keeps_file_order();
	init_keeps_eight_names_and_ignores_the_ninth();
	init_counts_a_repeat_among_the_first_eight();
	init_skips_a_name_of_32_bytes_or_more();
	init_keeps_an_empty_name_as_a_name();
	init_with_no_names_leaves_no_slot();
	next_starts_every_slot_in_order_then_waits_for_nothing();
	next_restarts_1000_ms_after_the_last_start();
	next_waits_for_the_earliest_due_slot();
	next_ignores_a_slot_given_up_and_reports_none_left();
	a_given_up_slot_ends_the_wait_of_the_others_only();
	an_open_slot_after_a_given_up_one_keeps_the_supervisor_waiting();
	ended_clears_the_pid_of_the_last_slot_once();
	ended_changes_nothing_for_a_pid_that_is_no_shells();
	ended_ignores_pid_zero_of_a_slot_without_a_shell();
	stop_starts_nothing_more_but_keeps_waiting();
	stop_keeps_waiting_even_when_every_slot_gave_up();
	hold_keeps_one_slot_from_starting_and_starts_the_others();
	a_held_slot_is_not_given_up();
	release_lets_the_slot_start_at_once();
	hold_and_release_ignore_a_name_with_no_slot();
	hold_names_the_console_a_name_maps_to();
	return check_status();
}
