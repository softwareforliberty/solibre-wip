/* Covers: display-core R32, R33, R35, R36, R37, R46; scene-workers R51, R52, R53, R54 */
/* Covers: seat-helper-split R22, R24, R25 */
#include "../../support/check.h"
#include "../../../src/org.solibre.init/core/display.h"

#define DEVICE_PID 100
#define PROCESS_PID 101
#define CORE_PID 102
#define NO_PROCESS 99

static struct display disp;
static enum display_which which;
static long long wait_ms;

static void init(void)
{
	display_init(&disp);
	which = NO_PROCESS;
	wait_ms = 0;
}

static enum display_next next(long long now_ms)
{
	return display_next(&disp, now_ms, &which, &wait_ms);
}

static void start_all(long long now_ms)
{
	display_started(&disp, DISPLAY_DEVICE_HELPER, DEVICE_PID, now_ms);
	display_started(&disp, DISPLAY_PROCESS_HELPER, PROCESS_PID, now_ms);
	display_started(&disp, DISPLAY_CORE, CORE_PID, now_ms);
}

/* Ends 50 ms after @started_ms, a quick end. */
static void end_quickly(long pid, long long started_ms)
{
	CHECK(display_ended(&disp, pid, started_ms + 50) == DISPLAY_ENDED);
}

/* Takes the one round that finds nothing left, as a start that waits needs. */
static void clean_round(long long now_ms)
{
	CHECK(next(now_ms) == DISPLAY_END_LEFTOVERS);
	CHECK(!display_leftovers(&disp, display_end_all(&disp), 0, now_ms));
}

/* The device helper, then the process helper are started, and then the core
 * is asked for. */
static void start_the_helpers_and_ask_for_the_core(void)
{
	CHECK(next(0) == DISPLAY_START);
	CHECK(which == DISPLAY_DEVICE_HELPER);
	display_started(&disp, DISPLAY_DEVICE_HELPER, DEVICE_PID, 0);
	CHECK(next(0) == DISPLAY_START);
	CHECK(which == DISPLAY_PROCESS_HELPER);
	display_started(&disp, DISPLAY_PROCESS_HELPER, PROCESS_PID, 0);
	CHECK(next(0) == DISPLAY_START);
	CHECK(which == DISPLAY_CORE);
}

static void next_starts_the_device_helper_the_process_helper_and_the_core(void)
{
	init();
	start_the_helpers_and_ask_for_the_core();
	display_started(&disp, DISPLAY_CORE, CORE_PID, 0);
	CHECK(next(0) == DISPLAY_WAIT);
	CHECK(wait_ms == -1);
}

static void next_does_not_start_the_core_while_either_helper_is_down(void)
{
	init();
	display_started(&disp, DISPLAY_DEVICE_HELPER, DEVICE_PID, 0);
	display_started(&disp, DISPLAY_CORE, CORE_PID, 0);
	CHECK(next(0) == DISPLAY_START);
	CHECK(which == DISPLAY_PROCESS_HELPER);
	display_started(&disp, DISPLAY_PROCESS_HELPER, PROCESS_PID, 0);
	CHECK(display_ended(&disp, CORE_PID, 20000) == DISPLAY_ENDED);
	CHECK(display_ended(&disp, DEVICE_PID, 20000) == DISPLAY_ENDED);
	/* The device helper is asked for first, and the core waits for it. */
	CHECK(next(20000) == DISPLAY_START);
	CHECK(which == DISPLAY_DEVICE_HELPER);
	display_started(&disp, DISPLAY_DEVICE_HELPER, 103, 20000);
	clean_round(20000);
	CHECK(next(20000) == DISPLAY_START);
	CHECK(which == DISPLAY_CORE);
}

static void next_does_not_start_the_core_without_the_process_helper(void)
{
	init();
	display_started(&disp, DISPLAY_DEVICE_HELPER, DEVICE_PID, 0);
	display_started(&disp, DISPLAY_PROCESS_HELPER, PROCESS_PID, 0);
	display_started(&disp, DISPLAY_CORE, CORE_PID, 0);
	CHECK(display_ended(&disp, CORE_PID, 20000) == DISPLAY_ENDED);
	CHECK(display_ended(&disp, PROCESS_PID, 20000) == DISPLAY_ENDED);
	CHECK(next(20000) == DISPLAY_START);
	CHECK(which == DISPLAY_PROCESS_HELPER);
	display_started(&disp, DISPLAY_PROCESS_HELPER, 103, 20000);
	clean_round(20000);
	CHECK(next(20000) == DISPLAY_START);
	CHECK(which == DISPLAY_CORE);
}

static void next_restarts_one_that_ended_1000_ms_after_its_start(void)
{
	init();
	start_all(5000);
	CHECK(display_ended(&disp, CORE_PID, 20000) == DISPLAY_ENDED);
	clean_round(20000);
	CHECK(next(20000) == DISPLAY_START);
	CHECK(which == DISPLAY_CORE);

	display_started(&disp, DISPLAY_CORE, 103, 20000);
	CHECK(display_ended(&disp, 103, 20400) == DISPLAY_ENDED);
	CHECK(next(20400) == DISPLAY_WAIT);
	CHECK(wait_ms == 600);
	CHECK(next(20999) == DISPLAY_WAIT);
	CHECK(wait_ms == 1);
	clean_round(21000);
	CHECK(next(21000) == DISPLAY_START);
	CHECK(which == DISPLAY_CORE);
}

static void next_restarts_a_helper_1000_ms_after_its_start_with_no_sweep(void)
{
	init();
	start_all(5000);
	CHECK(display_ended(&disp, DEVICE_PID, 5400) == DISPLAY_ENDED);
	CHECK(next(5400) == DISPLAY_WAIT);
	CHECK(wait_ms == 600);
	CHECK(next(6000) == DISPLAY_START);
	CHECK(which == DISPLAY_DEVICE_HELPER);
	CHECK(display_ended(&disp, PROCESS_PID, 7000) == DISPLAY_ENDED);
	CHECK(next(7000) == DISPLAY_START);
	CHECK(which == DISPLAY_DEVICE_HELPER);
}

static void a_helper_end_leaves_the_other_helper_and_the_core_running(void)
{
	init();
	start_all(0);
	CHECK(display_ended(&disp, DEVICE_PID, 20000) == DISPLAY_ENDED);
	CHECK(disp.procs[DISPLAY_PROCESS_HELPER].pid == PROCESS_PID);
	CHECK(disp.procs[DISPLAY_CORE].pid == CORE_PID);
	CHECK(next(20000) == DISPLAY_START);
	CHECK(which == DISPLAY_DEVICE_HELPER);
	display_started(&disp, DISPLAY_DEVICE_HELPER, 103, 20000);
	CHECK(next(20000) == DISPLAY_WAIT);
	CHECK(wait_ms == -1);
}

static void ended_is_not_ours_for_any_other_pid(void)
{
	init();
	start_all(0);
	CHECK(display_ended(&disp, 7, 100) == DISPLAY_NOT_OURS);
	CHECK(display_ended(&disp, 0, 100) == DISPLAY_NOT_OURS);
	CHECK(next(100) == DISPLAY_WAIT);
	CHECK(display_ended(&disp, DEVICE_PID, 20000) == DISPLAY_ENDED);
	CHECK(display_ended(&disp, DEVICE_PID, 20000) == DISPLAY_NOT_OURS);
}

static void find_names_the_process_with_a_pid(void)
{
	enum display_which found = NO_PROCESS;

	init();
	start_all(0);

	CHECK(display_find(&disp, DEVICE_PID, &found));
	CHECK(found == DISPLAY_DEVICE_HELPER);
	CHECK(display_find(&disp, PROCESS_PID, &found));
	CHECK(found == DISPLAY_PROCESS_HELPER);
	CHECK(display_find(&disp, CORE_PID, &found));
	CHECK(found == DISPLAY_CORE);
	found = NO_PROCESS;
	CHECK(!display_find(&disp, 7, &found));
	CHECK(!display_find(&disp, 0, &found));
	CHECK(found == NO_PROCESS);
}

static void find_finds_nothing_for_a_process_that_ended(void)
{
	enum display_which found = NO_PROCESS;

	init();
	start_all(0);
	CHECK(display_ended(&disp, PROCESS_PID, 20000) == DISPLAY_ENDED);

	CHECK(!display_find(&disp, PROCESS_PID, &found));
}

static void three_quick_ends_in_a_row_are_a_display_failure(void)
{
	init();
	start_all(0);
	end_quickly(CORE_PID, 0);
	display_started(&disp, DISPLAY_CORE, 103, 1000);
	end_quickly(103, 1000);
	display_started(&disp, DISPLAY_CORE, 104, 2000);
	CHECK(display_ended(&disp, 104, 2050) == DISPLAY_FAILED);
}

static void three_quick_ends_of_either_helper_are_a_display_failure(void)
{
	init();
	start_all(0);
	end_quickly(DEVICE_PID, 0);
	display_started(&disp, DISPLAY_DEVICE_HELPER, 103, 1000);
	end_quickly(103, 1000);
	display_started(&disp, DISPLAY_DEVICE_HELPER, 104, 2000);
	CHECK(display_ended(&disp, 104, 2050) == DISPLAY_FAILED);

	init();
	start_all(0);
	end_quickly(PROCESS_PID, 0);
	display_started(&disp, DISPLAY_PROCESS_HELPER, 103, 1000);
	end_quickly(103, 1000);
	display_started(&disp, DISPLAY_PROCESS_HELPER, 104, 2000);
	CHECK(display_ended(&disp, 104, 2050) == DISPLAY_FAILED);
}

static void each_process_has_its_own_count_of_quick_ends(void)
{
	init();
	start_all(0);
	end_quickly(CORE_PID, 0);
	display_started(&disp, DISPLAY_CORE, 103, 1000);
	end_quickly(103, 1000);
	end_quickly(DEVICE_PID, 0);
	display_started(&disp, DISPLAY_DEVICE_HELPER, 104, 1000);
	end_quickly(104, 1000);
	end_quickly(PROCESS_PID, 0);
	display_started(&disp, DISPLAY_PROCESS_HELPER, 105, 1000);
	end_quickly(105, 1000);
	display_started(&disp, DISPLAY_CORE, 106, 2000);
	CHECK(display_ended(&disp, 106, 2050) == DISPLAY_FAILED);
}

static void a_run_of_more_than_10_seconds_breaks_the_row(void)
{
	init();
	start_all(0);
	end_quickly(CORE_PID, 0);
	display_started(&disp, DISPLAY_CORE, 103, 1000);
	CHECK(display_ended(&disp, 103, 11001) == DISPLAY_ENDED);
	display_started(&disp, DISPLAY_CORE, 104, 12001);
	end_quickly(104, 12001);
	display_started(&disp, DISPLAY_CORE, 105, 13001);
	CHECK(display_ended(&disp, 105, 13051) == DISPLAY_ENDED);
	CHECK(next(13051) == DISPLAY_WAIT);
}

static void a_run_of_exactly_10_seconds_is_still_quick(void)
{
	init();
	display_started(&disp, DISPLAY_DEVICE_HELPER, DEVICE_PID, 0);
	CHECK(display_ended(&disp, DEVICE_PID, 10000) == DISPLAY_ENDED);
	display_started(&disp, DISPLAY_DEVICE_HELPER, 103, 11000);
	CHECK(display_ended(&disp, 103, 21000) == DISPLAY_ENDED);
	display_started(&disp, DISPLAY_DEVICE_HELPER, 104, 22000);
	CHECK(display_ended(&disp, 104, 32000) == DISPLAY_FAILED);
}

static void a_start_failure_is_a_display_failure(void)
{
	init();
	display_start_failed(&disp);
	clean_round(0);
	CHECK(next(0) == DISPLAY_RELEASE_TTY1);
}

static void after_a_failure_next_signals_each_one_running_once(void)
{
	init();
	start_all(0);
	display_start_failed(&disp);
	CHECK(next(0) == DISPLAY_SIGNAL);
	CHECK(which == DISPLAY_DEVICE_HELPER);
	display_signalled(&disp, DISPLAY_DEVICE_HELPER);
	CHECK(next(0) == DISPLAY_SIGNAL);
	CHECK(which == DISPLAY_PROCESS_HELPER);
	display_signalled(&disp, DISPLAY_PROCESS_HELPER);
	CHECK(next(0) == DISPLAY_SIGNAL);
	CHECK(which == DISPLAY_CORE);
	display_signalled(&disp, DISPLAY_CORE);
	CHECK(next(0) == DISPLAY_WAIT);
	CHECK(wait_ms == -1);
}

static void after_a_failure_next_signals_only_what_runs(void)
{
	init();
	display_started(&disp, DISPLAY_CORE, CORE_PID, 0);
	display_start_failed(&disp);
	CHECK(next(0) == DISPLAY_SIGNAL);
	CHECK(which == DISPLAY_CORE);
}

static void the_tty1_is_released_once_none_runs(void)
{
	init();
	start_all(0);
	display_start_failed(&disp);
	display_signalled(&disp, DISPLAY_DEVICE_HELPER);
	display_signalled(&disp, DISPLAY_PROCESS_HELPER);
	display_signalled(&disp, DISPLAY_CORE);
	CHECK(display_ended(&disp, DEVICE_PID, 50) == DISPLAY_ENDED);
	CHECK(next(50) == DISPLAY_WAIT);
	CHECK(display_ended(&disp, CORE_PID, 60) == DISPLAY_ENDED);
	CHECK(next(60) == DISPLAY_WAIT);
	CHECK(display_ended(&disp, PROCESS_PID, 70) == DISPLAY_ENDED);
	clean_round(70);
	CHECK(next(70) == DISPLAY_RELEASE_TTY1);
	display_released(&disp);
	CHECK(next(70) == DISPLAY_WAIT);
	CHECK(wait_ms == -1);
}

static void nothing_starts_again_after_a_failure(void)
{
	init();
	display_start_failed(&disp);
	clean_round(0);
	CHECK(next(0) == DISPLAY_RELEASE_TTY1);
	display_released(&disp);
	CHECK(next(5000000) == DISPLAY_WAIT);
}

static void an_end_after_a_failure_is_not_another_failure(void)
{
	init();
	start_all(0);
	display_start_failed(&disp);
	CHECK(display_ended(&disp, DEVICE_PID, 10) == DISPLAY_ENDED);
	CHECK(display_ended(&disp, PROCESS_PID, 10) == DISPLAY_ENDED);
	CHECK(display_ended(&disp, CORE_PID, 10) == DISPLAY_ENDED);
}

static void a_failure_is_reported_by_one_end_only(void)
{
	init();
	display_started(&disp, DISPLAY_CORE, 1, 0);
	CHECK(display_ended(&disp, 1, 10) == DISPLAY_ENDED);
	display_started(&disp, DISPLAY_CORE, 2, 1000);
	CHECK(display_ended(&disp, 2, 1010) == DISPLAY_ENDED);
	display_started(&disp, DISPLAY_CORE, 3, 2000);
	CHECK(display_ended(&disp, 3, 2010) == DISPLAY_FAILED);
	display_started(&disp, DISPLAY_DEVICE_HELPER, 4, 2000);
	CHECK(display_ended(&disp, 4, 2010) == DISPLAY_ENDED);
}

static void stop_starts_and_signals_nothing_and_keeps_waiting(void)
{
	init();
	start_all(0);
	display_stop(&disp);
	CHECK(next(0) == DISPLAY_WAIT);
	CHECK(display_ended(&disp, CORE_PID, 20000) == DISPLAY_ENDED);
	CHECK(next(30000) == DISPLAY_WAIT);
	CHECK(wait_ms == -1);
}

static void stop_after_a_failure_releases_nothing(void)
{
	init();
	display_start_failed(&disp);
	display_stop(&disp);
	CHECK(next(0) == DISPLAY_WAIT);
}

static void a_start_in_the_boot_finds_no_leftovers_to_end(void)
{
	init();
	start_the_helpers_and_ask_for_the_core();
}

/* All run, and the core ends at 20,000 ms: the leftovers are due. */
static void the_core_ends_and_its_leftovers_are_due(void)
{
	init();
	start_all(0);
	CHECK(display_ended(&disp, CORE_PID, 20000) == DISPLAY_ENDED);
	CHECK(next(20000) == DISPLAY_END_LEFTOVERS);
}

static void a_core_restart_ends_the_display_identity_alone(void)
{
	the_core_ends_and_its_leftovers_are_due();
	CHECK(which == DISPLAY_CORE);
	CHECK(!display_end_all(&disp));
}

static void a_helper_start_is_preceded_by_no_sweep(void)
{
	init();
	start_all(0);
	CHECK(display_ended(&disp, DEVICE_PID, 20000) == DISPLAY_ENDED);
	CHECK(next(20000) == DISPLAY_START);
	CHECK(which == DISPLAY_DEVICE_HELPER);
	display_started(&disp, DISPLAY_DEVICE_HELPER, 103, 20000);
	CHECK(display_ended(&disp, PROCESS_PID, 20000) == DISPLAY_ENDED);
	CHECK(next(21000) == DISPLAY_START);
	CHECK(which == DISPLAY_PROCESS_HELPER);
}

static void a_helper_start_does_not_end_the_cores_wait_for_its_sweep(void)
{
	init();
	start_all(0);
	CHECK(display_ended(&disp, CORE_PID, 20000) == DISPLAY_ENDED);
	CHECK(display_ended(&disp, DEVICE_PID, 20000) == DISPLAY_ENDED);
	CHECK(next(20000) == DISPLAY_START);
	CHECK(which == DISPLAY_DEVICE_HELPER);
	display_started(&disp, DISPLAY_DEVICE_HELPER, 103, 20000);
	/* The core still waits for its round of ending leftovers (R24). */
	CHECK(next(20000) == DISPLAY_END_LEFTOVERS);
	CHECK(which == DISPLAY_CORE);
	CHECK(!display_end_all(&disp));
}

static void a_failure_ends_all_three_before_tty1_is_released(void)
{
	init();
	display_started(&disp, DISPLAY_CORE, CORE_PID, 0);
	CHECK(display_ended(&disp, CORE_PID, 10) == DISPLAY_ENDED);
	display_start_failed(&disp);
	CHECK(next(10) == DISPLAY_END_LEFTOVERS);
	CHECK(display_end_all(&disp));
	CHECK(!display_leftovers(&disp, true, 0, 10));
	CHECK(next(10) == DISPLAY_RELEASE_TTY1);
}

static void rounds_come_100_ms_apart_while_some_remain(void)
{
	the_core_ends_and_its_leftovers_are_due();
	CHECK(!display_leftovers(&disp, false, 2, 20000));
	CHECK(next(20030) == DISPLAY_WAIT);
	CHECK(wait_ms == 70);
	CHECK(next(20100) == DISPLAY_END_LEFTOVERS);
	CHECK(!display_leftovers(&disp, false, 1, 20100));
	CHECK(next(20200) == DISPLAY_END_LEFTOVERS);
	CHECK(!display_leftovers(&disp, false, 0, 20200));
	CHECK(next(20200) == DISPLAY_START);
}

static void the_line_comes_at_5_seconds_and_the_start_carries_on(void)
{
	the_core_ends_and_its_leftovers_are_due();
	CHECK(!display_leftovers(&disp, false, 1, 20000));
	CHECK(next(24900) == DISPLAY_END_LEFTOVERS);
	CHECK(!display_leftovers(&disp, false, 1, 24900));
	CHECK(next(25000) == DISPLAY_END_LEFTOVERS);
	CHECK(display_leftovers(&disp, false, 1, 25000));
	CHECK(next(25000) == DISPLAY_START);
	display_started(&disp, DISPLAY_CORE, 103, 25000);
	/* A later restart begins its own five seconds. */
	CHECK(display_ended(&disp, 103, 40000) == DISPLAY_ENDED);
	CHECK(next(41000) == DISPLAY_END_LEFTOVERS);
	CHECK(!display_leftovers(&disp, false, 1, 41000));
}

static void a_failure_after_a_core_sweep_begins_its_five_seconds_again(void)
{
	init();
	start_all(0);
	/* The core ends: the rounds end the display's processes alone. */
	CHECK(display_ended(&disp, CORE_PID, 20000) == DISPLAY_ENDED);
	CHECK(next(20000) == DISPLAY_END_LEFTOVERS);
	CHECK(!display_end_all(&disp));
	CHECK(!display_leftovers(&disp, false, 1, 20000));
	/* A start failure at 4.9 seconds: its rounds end all three identities. */
	display_start_failed(&disp);
	CHECK(next(24900) == DISPLAY_SIGNAL);
	display_signalled(&disp, DISPLAY_DEVICE_HELPER);
	display_signalled(&disp, DISPLAY_PROCESS_HELPER);
	CHECK(display_ended(&disp, DEVICE_PID, 24900) == DISPLAY_ENDED);
	CHECK(display_ended(&disp, PROCESS_PID, 24900) == DISPLAY_ENDED);
	CHECK(next(24900) == DISPLAY_END_LEFTOVERS);
	CHECK(display_end_all(&disp));
	CHECK(!display_leftovers(&disp, true, 1, 24900));
	/* Not given up at 5 seconds from the first round, but at 5 from its own. */
	CHECK(next(25000) == DISPLAY_END_LEFTOVERS);
	CHECK(!display_leftovers(&disp, true, 1, 25000));
	CHECK(next(29800) == DISPLAY_END_LEFTOVERS);
	CHECK(!display_leftovers(&disp, true, 1, 29800));
	CHECK(next(29900) == DISPLAY_END_LEFTOVERS);
	CHECK(display_leftovers(&disp, true, 1, 29900));
}

int main(void)
{
	a_failure_after_a_core_sweep_begins_its_five_seconds_again();
	a_start_in_the_boot_finds_no_leftovers_to_end();
	a_core_restart_ends_the_display_identity_alone();
	a_helper_start_is_preceded_by_no_sweep();
	a_helper_start_does_not_end_the_cores_wait_for_its_sweep();
	a_failure_ends_all_three_before_tty1_is_released();
	rounds_come_100_ms_apart_while_some_remain();
	the_line_comes_at_5_seconds_and_the_start_carries_on();
	next_starts_the_device_helper_the_process_helper_and_the_core();
	next_does_not_start_the_core_while_either_helper_is_down();
	next_does_not_start_the_core_without_the_process_helper();
	next_restarts_one_that_ended_1000_ms_after_its_start();
	next_restarts_a_helper_1000_ms_after_its_start_with_no_sweep();
	a_helper_end_leaves_the_other_helper_and_the_core_running();
	ended_is_not_ours_for_any_other_pid();
	find_names_the_process_with_a_pid();
	find_finds_nothing_for_a_process_that_ended();
	three_quick_ends_in_a_row_are_a_display_failure();
	three_quick_ends_of_either_helper_are_a_display_failure();
	each_process_has_its_own_count_of_quick_ends();
	a_run_of_more_than_10_seconds_breaks_the_row();
	a_run_of_exactly_10_seconds_is_still_quick();
	a_start_failure_is_a_display_failure();
	after_a_failure_next_signals_each_one_running_once();
	after_a_failure_next_signals_only_what_runs();
	the_tty1_is_released_once_none_runs();
	nothing_starts_again_after_a_failure();
	an_end_after_a_failure_is_not_another_failure();
	a_failure_is_reported_by_one_end_only();
	stop_starts_and_signals_nothing_and_keeps_waiting();
	stop_after_a_failure_releases_nothing();
	return check_status();
}
