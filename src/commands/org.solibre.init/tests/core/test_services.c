/* Covers: display-core R32, R33, R35, R36, R37, R46; config-service R56, R57; scene-workers R51, R52, R53, R54 */
/* Covers: seat-helper-split R22, R24, R25 */
#include "../../../../../tests/support/check.h"
#include "../../core/services.h"

/*
 * display-core's cases first, as the supervisor was before it took any table:
 * the device helper, the process helper and the display core are the rows 0 to
 * 2 of a table of one group, and the core must have both helpers running to
 * start. The core's later starts follow a sweep of the leftovers, a helper's
 * none.
 */
enum { DEVICE, PROCESS, CORE };
#define GROUP 0

static const struct service_rule DISPLAY_RULES[] = {
	{ GROUP, 0, SERVICE_FAILS_GROUP, false },
	{ GROUP, 0, SERVICE_FAILS_GROUP, false },
	{ GROUP, SERVICE_NEEDS(DEVICE) | SERVICE_NEEDS(PROCESS),
	  SERVICE_FAILS_GROUP, true },
};

#define DEVICE_PID 100
#define PROCESS_PID 101
#define CORE_PID 102
#define NO_PROCESS 99

static struct services svc;
static size_t which;
static long long wait_ms;

static void init(const struct service_rule *rules, size_t count)
{
	services_init(&svc, rules, count);
	which = NO_PROCESS;
	wait_ms = 0;
}

static void init_display(void)
{
	init(DISPLAY_RULES, 3);
}

static enum services_next next(long long now_ms)
{
	return services_next(&svc, now_ms, &which, &wait_ms);
}

static void start_all(long long now_ms)
{
	services_started(&svc, DEVICE, DEVICE_PID, now_ms);
	services_started(&svc, PROCESS, PROCESS_PID, now_ms);
	services_started(&svc, CORE, CORE_PID, now_ms);
}

/* Whether the end of @pid at @now_ms is one of ours that fails no group. */
static bool ends(long pid, long long now_ms)
{
	struct service_notes notes = services_ended(&svc, pid, now_ms);

	return notes.ours && !notes.group_failed;
}

/* Whether the end of @pid at @now_ms is the failure of its group. */
static bool ends_the_group(long pid, long long now_ms)
{
	struct service_notes notes = services_ended(&svc, pid, now_ms);

	return notes.ours && notes.group_failed;
}

/* Ends 50 ms after @started_ms, a quick end. */
static void end_quickly(long pid, long long started_ms)
{
	CHECK(ends(pid, started_ms + 50));
}

/* The row cannot start, which fails the display. */
static void fail_to_start(size_t row, long long now_ms)
{
	CHECK(services_start_failed(&svc, row, now_ms).group_failed);
}

/* Takes the one round that finds nothing left, as a start that waits needs. */
static void clean_round(long long now_ms)
{
	CHECK(next(now_ms) == SERVICES_END_LEFTOVERS);
	CHECK(!services_leftovers(&svc, services_end_all(&svc), 0, now_ms));
}

/* The device helper, then the process helper are started, and then the core
 * is asked for. */
static void start_the_helpers_and_ask_for_the_core(void)
{
	CHECK(next(0) == SERVICES_START);
	CHECK(which == DEVICE);
	services_started(&svc, DEVICE, DEVICE_PID, 0);
	CHECK(next(0) == SERVICES_START);
	CHECK(which == PROCESS);
	services_started(&svc, PROCESS, PROCESS_PID, 0);
	CHECK(next(0) == SERVICES_START);
	CHECK(which == CORE);
}

static void next_starts_the_device_helper_the_process_helper_and_the_core(void)
{
	init_display();
	start_the_helpers_and_ask_for_the_core();
	services_started(&svc, CORE, CORE_PID, 0);
	CHECK(next(0) == SERVICES_WAIT);
	CHECK(wait_ms == -1);
}

static void next_does_not_start_the_core_while_either_helper_is_down(void)
{
	init_display();
	services_started(&svc, DEVICE, DEVICE_PID, 0);
	services_started(&svc, CORE, CORE_PID, 0);
	CHECK(next(0) == SERVICES_START);
	CHECK(which == PROCESS);
	services_started(&svc, PROCESS, PROCESS_PID, 0);
	CHECK(ends(CORE_PID, 20000));
	CHECK(ends(DEVICE_PID, 20000));
	/* The device helper is asked for first, and the core waits for it. */
	CHECK(next(20000) == SERVICES_START);
	CHECK(which == DEVICE);
	services_started(&svc, DEVICE, 103, 20000);
	clean_round(20000);
	CHECK(next(20000) == SERVICES_START);
	CHECK(which == CORE);
}

static void next_does_not_start_the_core_without_the_process_helper(void)
{
	init_display();
	start_all(0);
	CHECK(ends(CORE_PID, 20000));
	CHECK(ends(PROCESS_PID, 20000));
	CHECK(next(20000) == SERVICES_START);
	CHECK(which == PROCESS);
	services_started(&svc, PROCESS, 103, 20000);
	clean_round(20000);
	CHECK(next(20000) == SERVICES_START);
	CHECK(which == CORE);
}

static void next_restarts_one_that_ended_1000_ms_after_its_start(void)
{
	init_display();
	start_all(5000);
	CHECK(ends(CORE_PID, 20000));
	clean_round(20000);
	CHECK(next(20000) == SERVICES_START);
	CHECK(which == CORE);

	services_started(&svc, CORE, 103, 20000);
	CHECK(ends(103, 20400));
	CHECK(next(20400) == SERVICES_WAIT);
	CHECK(wait_ms == 600);
	CHECK(next(20999) == SERVICES_WAIT);
	CHECK(wait_ms == 1);
	clean_round(21000);
	CHECK(next(21000) == SERVICES_START);
	CHECK(which == CORE);
}

static void next_restarts_a_helper_1000_ms_after_its_start_with_no_sweep(void)
{
	init_display();
	start_all(5000);
	CHECK(ends(DEVICE_PID, 5400));
	CHECK(next(5400) == SERVICES_WAIT);
	CHECK(wait_ms == 600);
	CHECK(next(6000) == SERVICES_START);
	CHECK(which == DEVICE);
	CHECK(ends(PROCESS_PID, 7000));
	CHECK(next(7000) == SERVICES_START);
	CHECK(which == DEVICE);
}

static void a_helper_end_leaves_the_other_helper_and_the_core_running(void)
{
	init_display();
	start_all(0);
	CHECK(ends(DEVICE_PID, 20000));
	CHECK(svc.procs[PROCESS].pid == PROCESS_PID);
	CHECK(svc.procs[CORE].pid == CORE_PID);
	CHECK(next(20000) == SERVICES_START);
	CHECK(which == DEVICE);
	services_started(&svc, DEVICE, 103, 20000);
	CHECK(next(20000) == SERVICES_WAIT);
	CHECK(wait_ms == -1);
}

static void ended_is_not_ours_for_any_other_pid(void)
{
	struct service_notes notes;

	init_display();
	start_all(0);
	notes = services_ended(&svc, 7, 100);
	CHECK(!notes.ours);
	notes = services_ended(&svc, 0, 100);
	CHECK(!notes.ours);
	CHECK(next(100) == SERVICES_WAIT);
	CHECK(ends(DEVICE_PID, 20000));
	notes = services_ended(&svc, DEVICE_PID, 20000);
	CHECK(!notes.ours);
}

static void ended_names_the_row_it_ended(void)
{
	struct service_notes notes;

	init_display();
	start_all(0);
	notes = services_ended(&svc, CORE_PID, 20000);
	CHECK(notes.ours);
	CHECK(notes.row == CORE);
	notes = services_ended(&svc, DEVICE_PID, 20000);
	CHECK(notes.row == DEVICE);
	notes = services_ended(&svc, PROCESS_PID, 20000);
	CHECK(notes.row == PROCESS);
}

static void find_names_the_row_with_a_pid(void)
{
	size_t found = NO_PROCESS;

	init_display();
	start_all(0);

	CHECK(services_find(&svc, DEVICE_PID, &found));
	CHECK(found == DEVICE);
	CHECK(services_find(&svc, PROCESS_PID, &found));
	CHECK(found == PROCESS);
	CHECK(services_find(&svc, CORE_PID, &found));
	CHECK(found == CORE);
	found = NO_PROCESS;
	CHECK(!services_find(&svc, 7, &found));
	CHECK(!services_find(&svc, 0, &found));
	CHECK(found == NO_PROCESS);
}

static void find_finds_nothing_for_a_row_that_ended(void)
{
	size_t found = NO_PROCESS;

	init_display();
	start_all(0);
	CHECK(ends(PROCESS_PID, 20000));

	CHECK(!services_find(&svc, PROCESS_PID, &found));
}

static void three_quick_ends_in_a_row_are_a_group_failure(void)
{
	init_display();
	start_all(0);
	end_quickly(CORE_PID, 0);
	services_started(&svc, CORE, 103, 1000);
	end_quickly(103, 1000);
	services_started(&svc, CORE, 104, 2000);
	CHECK(ends_the_group(104, 2050));
}

static void three_quick_ends_of_either_helper_are_a_group_failure(void)
{
	init_display();
	start_all(0);
	end_quickly(DEVICE_PID, 0);
	services_started(&svc, DEVICE, 103, 1000);
	end_quickly(103, 1000);
	services_started(&svc, DEVICE, 104, 2000);
	CHECK(ends_the_group(104, 2050));

	init_display();
	start_all(0);
	end_quickly(PROCESS_PID, 0);
	services_started(&svc, PROCESS, 103, 1000);
	end_quickly(103, 1000);
	services_started(&svc, PROCESS, 104, 2000);
	CHECK(ends_the_group(104, 2050));
}

static void each_row_has_its_own_count_of_quick_ends(void)
{
	init_display();
	start_all(0);
	end_quickly(CORE_PID, 0);
	services_started(&svc, CORE, 103, 1000);
	end_quickly(103, 1000);
	end_quickly(DEVICE_PID, 0);
	services_started(&svc, DEVICE, 104, 1000);
	end_quickly(104, 1000);
	end_quickly(PROCESS_PID, 0);
	services_started(&svc, PROCESS, 105, 1000);
	end_quickly(105, 1000);
	services_started(&svc, CORE, 106, 2000);
	CHECK(ends_the_group(106, 2050));
}

static void a_run_of_more_than_10_seconds_breaks_the_row(void)
{
	init_display();
	start_all(0);
	end_quickly(CORE_PID, 0);
	services_started(&svc, CORE, 103, 1000);
	CHECK(ends(103, 11001));
	services_started(&svc, CORE, 104, 12001);
	end_quickly(104, 12001);
	services_started(&svc, CORE, 105, 13001);
	CHECK(ends(105, 13051));
	CHECK(next(13051) == SERVICES_WAIT);
}

static void a_run_of_exactly_10_seconds_is_still_quick(void)
{
	init_display();
	services_started(&svc, DEVICE, DEVICE_PID, 0);
	CHECK(ends(DEVICE_PID, 10000));
	services_started(&svc, DEVICE, 103, 11000);
	CHECK(ends(103, 21000));
	services_started(&svc, DEVICE, 104, 22000);
	CHECK(ends_the_group(104, 32000));
}

static void a_start_failure_fails_the_group(void)
{
	init_display();
	fail_to_start(DEVICE, 0);
	clean_round(0);
	CHECK(next(0) == SERVICES_RELEASE);
	CHECK(which == GROUP);
}

static void after_a_failure_next_signals_each_one_running_once(void)
{
	init_display();
	start_all(0);
	fail_to_start(CORE, 0);
	CHECK(next(0) == SERVICES_SIGNAL);
	CHECK(which == DEVICE);
	services_signalled(&svc, DEVICE);
	CHECK(next(0) == SERVICES_SIGNAL);
	CHECK(which == PROCESS);
	services_signalled(&svc, PROCESS);
	CHECK(next(0) == SERVICES_SIGNAL);
	CHECK(which == CORE);
	services_signalled(&svc, CORE);
	CHECK(next(0) == SERVICES_WAIT);
	CHECK(wait_ms == -1);
}

static void after_a_failure_next_signals_only_what_runs(void)
{
	init_display();
	services_started(&svc, CORE, CORE_PID, 0);
	fail_to_start(DEVICE, 0);
	CHECK(next(0) == SERVICES_SIGNAL);
	CHECK(which == CORE);
}

static void the_group_is_released_once_none_of_it_runs(void)
{
	init_display();
	start_all(0);
	fail_to_start(CORE, 0);
	services_signalled(&svc, DEVICE);
	services_signalled(&svc, PROCESS);
	services_signalled(&svc, CORE);
	CHECK(ends(DEVICE_PID, 50));
	CHECK(next(50) == SERVICES_WAIT);
	CHECK(ends(CORE_PID, 60));
	CHECK(next(60) == SERVICES_WAIT);
	CHECK(ends(PROCESS_PID, 70));
	clean_round(70);
	CHECK(next(70) == SERVICES_RELEASE);
	CHECK(which == GROUP);
	services_released(&svc, GROUP);
	CHECK(next(70) == SERVICES_WAIT);
	CHECK(wait_ms == -1);
}

static void nothing_starts_again_after_a_failure(void)
{
	init_display();
	fail_to_start(DEVICE, 0);
	clean_round(0);
	CHECK(next(0) == SERVICES_RELEASE);
	services_released(&svc, GROUP);
	CHECK(next(5000000) == SERVICES_WAIT);
}

static void an_end_after_a_failure_is_not_another_failure(void)
{
	init_display();
	start_all(0);
	fail_to_start(DEVICE, 0);
	CHECK(ends(DEVICE_PID, 10));
	CHECK(ends(PROCESS_PID, 10));
	CHECK(ends(CORE_PID, 10));
}

static void a_failure_is_reported_by_one_end_only(void)
{
	init_display();
	services_started(&svc, CORE, 1, 0);
	CHECK(ends(1, 10));
	services_started(&svc, CORE, 2, 1000);
	CHECK(ends(2, 1010));
	services_started(&svc, CORE, 3, 2000);
	CHECK(ends_the_group(3, 2010));
	services_started(&svc, DEVICE, 4, 2000);
	CHECK(ends(4, 2010));
}

static void stop_starts_and_signals_nothing_and_keeps_waiting(void)
{
	init_display();
	start_all(0);
	services_stop(&svc);
	CHECK(next(0) == SERVICES_WAIT);
	CHECK(ends(CORE_PID, 20000));
	CHECK(next(30000) == SERVICES_WAIT);
	CHECK(wait_ms == -1);
}

static void stop_after_a_failure_releases_nothing(void)
{
	init_display();
	fail_to_start(DEVICE, 0);
	services_stop(&svc);
	CHECK(next(0) == SERVICES_WAIT);
}

static void a_start_in_the_boot_finds_no_leftovers_to_end(void)
{
	init_display();
	start_the_helpers_and_ask_for_the_core();
}

/* All run, and the core ends at 20,000 ms: the leftovers are due. */
static void the_core_ends_and_its_leftovers_are_due(void)
{
	init_display();
	start_all(0);
	CHECK(ends(CORE_PID, 20000));
	CHECK(next(20000) == SERVICES_END_LEFTOVERS);
}

static void a_core_restart_ends_the_display_identity_alone(void)
{
	the_core_ends_and_its_leftovers_are_due();
	CHECK(which == CORE);
	CHECK(!services_end_all(&svc));
}

static void a_helper_start_is_preceded_by_no_sweep(void)
{
	init_display();
	start_all(0);
	CHECK(ends(DEVICE_PID, 20000));
	CHECK(next(20000) == SERVICES_START);
	CHECK(which == DEVICE);
	services_started(&svc, DEVICE, 103, 20000);
	CHECK(ends(PROCESS_PID, 20000));
	CHECK(next(21000) == SERVICES_START);
	CHECK(which == PROCESS);
}

static void a_helper_start_does_not_end_the_cores_wait_for_its_sweep(void)
{
	init_display();
	start_all(0);
	CHECK(ends(CORE_PID, 20000));
	CHECK(ends(DEVICE_PID, 20000));
	CHECK(next(20000) == SERVICES_START);
	CHECK(which == DEVICE);
	services_started(&svc, DEVICE, 103, 20000);
	/* The core still waits for its round of ending leftovers (R24). */
	CHECK(next(20000) == SERVICES_END_LEFTOVERS);
	CHECK(which == CORE);
	CHECK(!services_end_all(&svc));
}

static void a_failure_ends_all_three_before_the_group_is_released(void)
{
	init_display();
	services_started(&svc, CORE, CORE_PID, 0);
	CHECK(ends(CORE_PID, 10));
	fail_to_start(DEVICE, 10);
	CHECK(next(10) == SERVICES_END_LEFTOVERS);
	CHECK(services_end_all(&svc));
	CHECK(!services_leftovers(&svc, true, 0, 10));
	CHECK(next(10) == SERVICES_RELEASE);
}

static void rounds_come_100_ms_apart_while_some_remain(void)
{
	the_core_ends_and_its_leftovers_are_due();
	CHECK(!services_leftovers(&svc, false, 2, 20000));
	CHECK(next(20030) == SERVICES_WAIT);
	CHECK(wait_ms == 70);
	CHECK(next(20100) == SERVICES_END_LEFTOVERS);
	CHECK(!services_leftovers(&svc, false, 1, 20100));
	CHECK(next(20200) == SERVICES_END_LEFTOVERS);
	CHECK(!services_leftovers(&svc, false, 0, 20200));
	CHECK(next(20200) == SERVICES_START);
}

static void the_line_comes_at_5_seconds_and_the_start_carries_on(void)
{
	the_core_ends_and_its_leftovers_are_due();
	CHECK(!services_leftovers(&svc, false, 1, 20000));
	CHECK(next(24900) == SERVICES_END_LEFTOVERS);
	CHECK(!services_leftovers(&svc, false, 1, 24900));
	CHECK(next(25000) == SERVICES_END_LEFTOVERS);
	CHECK(services_leftovers(&svc, false, 1, 25000));
	CHECK(next(25000) == SERVICES_START);
	services_started(&svc, CORE, 103, 25000);
	/* A later restart begins its own five seconds. */
	CHECK(ends(103, 40000));
	CHECK(next(41000) == SERVICES_END_LEFTOVERS);
	CHECK(!services_leftovers(&svc, false, 1, 41000));
}

static void a_failure_after_a_core_sweep_begins_its_five_seconds_again(void)
{
	init_display();
	start_all(0);
	/* The core ends: the rounds end the display's processes alone. */
	CHECK(ends(CORE_PID, 20000));
	CHECK(next(20000) == SERVICES_END_LEFTOVERS);
	CHECK(!services_end_all(&svc));
	CHECK(!services_leftovers(&svc, false, 1, 20000));
	/* A start failure at 4.9 seconds: its rounds end all three identities. */
	fail_to_start(DEVICE, 24900);
	CHECK(next(24900) == SERVICES_SIGNAL);
	services_signalled(&svc, DEVICE);
	services_signalled(&svc, PROCESS);
	CHECK(ends(DEVICE_PID, 24900));
	CHECK(ends(PROCESS_PID, 24900));
	CHECK(next(24900) == SERVICES_END_LEFTOVERS);
	CHECK(services_end_all(&svc));
	CHECK(!services_leftovers(&svc, true, 1, 24900));
	/* Not given up at 5 seconds from the first round, but at 5 from its own. */
	CHECK(next(25000) == SERVICES_END_LEFTOVERS);
	CHECK(!services_leftovers(&svc, true, 1, 25000));
	CHECK(next(29800) == SERVICES_END_LEFTOVERS);
	CHECK(!services_leftovers(&svc, true, 1, 29800));
	CHECK(next(29900) == SERVICES_END_LEFTOVERS);
	CHECK(services_leftovers(&svc, true, 1, 29900));
}

/*
 * A table of the config service, which backs off (R56), and the display's two,
 * which fail their group.
 */
enum { SERVICE, HELPER, SHOW };
#define SERVICE_GROUP 0
#define SCREEN_GROUP 1
#define SERVICE_PID 200

static const struct service_rule MIXED_RULES[] = {
	{ SERVICE_GROUP, 0, SERVICE_BACKS_OFF, false },
	{ SCREEN_GROUP, 0, SERVICE_FAILS_GROUP, false },
	{ SCREEN_GROUP, SERVICE_NEEDS(HELPER), SERVICE_FAILS_GROUP, false },
};

static void init_service(void)
{
	init(MIXED_RULES, 1);
}

/*
 * The service runs from @started_ms and ends at @ended_ms. Return: the notes of
 * its end.
 */
static struct service_notes run_service(long long started_ms,
					long long ended_ms)
{
	services_started(&svc, SERVICE, SERVICE_PID, started_ms);
	return services_ended(&svc, SERVICE_PID, ended_ms);
}

/* Ends the service quickly, @start_ms after its start and that start's wait
 * later, and gives the wait that follows. */
static long long wait_after_a_quick_end(long long started_ms)
{
	CHECK(run_service(started_ms, started_ms + 50).ours);
	CHECK(next(started_ms + 50) == SERVICES_WAIT);
	return wait_ms + 50;
}

static void the_service_starts_before_the_display_rows(void)
{
	init(MIXED_RULES, 3);
	CHECK(next(0) == SERVICES_START);
	CHECK(which == SERVICE);
	services_started(&svc, SERVICE, SERVICE_PID, 0);
	CHECK(next(0) == SERVICES_START);
	CHECK(which == HELPER);
}

static void the_wait_after_quick_ends_doubles_from_1_second_to_60_seconds(void)
{
	static const long long WAITS[] = { 1000,  2000,	 4000,	8000,
					   16000, 32000, 60000, 60000 };
	long long now = 0;

	init_service();
	for (size_t i = 0; i < sizeof(WAITS) / sizeof(WAITS[0]); i++) {
		CHECK(wait_after_a_quick_end(now) == WAITS[i]);
		now += WAITS[i];
		CHECK(next(now) == SERVICES_START);
		CHECK(which == SERVICE);
	}
}

static void a_restart_waits_from_the_previous_start_not_the_end(void)
{
	init_service();
	CHECK(run_service(5000, 5400).ours);
	CHECK(next(5400) == SERVICES_WAIT);
	CHECK(wait_ms == 600);
	CHECK(next(5999) == SERVICES_WAIT);
	CHECK(wait_ms == 1);
	CHECK(next(6000) == SERVICES_START);
}

static void
a_run_of_exactly_10_seconds_is_still_a_quick_end_for_the_service(void)
{
	init_service();
	CHECK(!run_service(0, 10000).keeps_failing);
	CHECK(!run_service(11000, 21000).keeps_failing);
	CHECK(run_service(22000, 32000).keeps_failing);
}

static void a_run_of_more_than_10_seconds_brings_the_wait_back_to_1_second(void)
{
	init_service();
	CHECK(run_service(0, 50).ours);
	CHECK(run_service(1000, 1050).ours);
	CHECK(run_service(3000, 3050).ours);
	CHECK(run_service(7000, 17001).ours);
	CHECK(next(17001) == SERVICES_START);
	CHECK(run_service(17001, 17051).ours);
	CHECK(next(17051) == SERVICES_WAIT);
	CHECK(wait_ms == 950);
}

static void the_third_quick_end_says_the_service_keeps_failing_once(void)
{
	struct service_notes notes;

	init_service();
	notes = run_service(0, 50);
	CHECK(!notes.keeps_failing);
	notes = run_service(1000, 1050);
	CHECK(!notes.keeps_failing);
	notes = run_service(3000, 3050);
	CHECK(notes.keeps_failing);
	CHECK(!notes.group_failed);
	CHECK(!notes.cannot_start);
	notes = run_service(7000, 7050);
	CHECK(!notes.keeps_failing);
	notes = run_service(15000, 15050);
	CHECK(!notes.keeps_failing);
}

static void a_run_of_more_than_10_seconds_lets_it_say_so_again(void)
{
	struct service_notes notes;

	init_service();
	CHECK(!run_service(0, 50).keeps_failing);
	CHECK(!run_service(1000, 1050).keeps_failing);
	CHECK(run_service(3000, 3050).keeps_failing);
	CHECK(!run_service(7000, 18000).keeps_failing);
	CHECK(!run_service(19000, 19050).keeps_failing);
	CHECK(!run_service(20000, 20050).keeps_failing);
	notes = run_service(22000, 22050);
	CHECK(notes.keeps_failing);
}

static void a_run_of_exactly_10_seconds_does_not_let_it_say_so_again(void)
{
	init_service();
	CHECK(!run_service(0, 50).keeps_failing);
	CHECK(!run_service(1000, 1050).keeps_failing);
	CHECK(run_service(3000, 3050).keeps_failing);
	CHECK(!run_service(7000, 17000).keeps_failing);
	CHECK(!run_service(25000, 25050).keeps_failing);
}

static void the_first_start_failure_of_a_run_says_it_cannot_start(void)
{
	struct service_notes notes;

	init_service();
	notes = services_start_failed(&svc, SERVICE, 0);
	CHECK(notes.cannot_start);
	CHECK(!notes.keeps_failing);
	CHECK(!notes.group_failed);
	CHECK(notes.row == SERVICE);
	notes = services_start_failed(&svc, SERVICE, 1000);
	CHECK(!notes.cannot_start);
	CHECK(!notes.keeps_failing);
}

static void a_start_failure_counts_as_a_quick_end_and_sets_the_wait(void)
{
	init_service();
	services_start_failed(&svc, SERVICE, 5000);
	CHECK(next(5000) == SERVICES_WAIT);
	CHECK(wait_ms == 1000);
	services_start_failed(&svc, SERVICE, 6000);
	CHECK(next(6000) == SERVICES_WAIT);
	CHECK(wait_ms == 2000);
	CHECK(next(8000) == SERVICES_START);
	CHECK(which == SERVICE);
}

static void the_third_start_failure_says_it_keeps_failing(void)
{
	struct service_notes notes;

	init_service();
	services_start_failed(&svc, SERVICE, 0);
	services_start_failed(&svc, SERVICE, 1000);
	notes = services_start_failed(&svc, SERVICE, 3000);
	CHECK(notes.keeps_failing);
	CHECK(!notes.cannot_start);
}

static void
a_run_of_more_than_10_seconds_lets_it_say_it_cannot_start_again(void)
{
	init_service();
	CHECK(services_start_failed(&svc, SERVICE, 0).cannot_start);
	services_started(&svc, SERVICE, SERVICE_PID, 1000);
	CHECK(ends(SERVICE_PID, 11001));
	CHECK(services_start_failed(&svc, SERVICE, 12001).cannot_start);
}

static void the_notes_come_together(void)
{
	struct service_notes notes;

	init_service();
	CHECK(run_service(0, 50).ours);
	CHECK(run_service(1000, 1050).ours);
	notes = services_start_failed(&svc, SERVICE, 3000);
	CHECK(notes.cannot_start);
	CHECK(notes.keeps_failing);
	CHECK(!notes.group_failed);
}

static void a_start_failure_of_a_display_row_says_it_and_fails_the_group(void)
{
	struct service_notes notes;

	init(MIXED_RULES, 3);
	notes = services_start_failed(&svc, HELPER, 0);
	CHECK(notes.cannot_start);
	CHECK(notes.group_failed);
	CHECK(!notes.keeps_failing);
	CHECK(notes.row == HELPER);
}

static void
the_service_is_never_signalled_or_released_and_keeps_restarting(void)
{
	init(MIXED_RULES, 3);
	services_started(&svc, SERVICE, SERVICE_PID, 0);
	services_start_failed(&svc, HELPER, 0);
	CHECK(next(0) == SERVICES_RELEASE);
	CHECK(which == SCREEN_GROUP);
	services_released(&svc, SCREEN_GROUP);
	CHECK(ends(SERVICE_PID, 50));
	CHECK(next(50) == SERVICES_WAIT);
	CHECK(wait_ms == 950);
	CHECK(next(1000) == SERVICES_START);
	CHECK(which == SERVICE);
}

static void a_group_failure_signals_its_rows_and_not_the_service(void)
{
	init(MIXED_RULES, 3);
	services_started(&svc, SERVICE, SERVICE_PID, 0);
	services_started(&svc, HELPER, 201, 0);
	services_started(&svc, SHOW, 202, 0);
	services_start_failed(&svc, HELPER, 0);
	CHECK(next(0) == SERVICES_SIGNAL);
	CHECK(which == HELPER);
	services_signalled(&svc, HELPER);
	CHECK(next(0) == SERVICES_SIGNAL);
	CHECK(which == SHOW);
	services_signalled(&svc, SHOW);
	CHECK(next(0) == SERVICES_WAIT);
}

static void stop_ends_the_services_restarts_too(void)
{
	init_service();
	CHECK(run_service(0, 50).ours);
	services_stop(&svc);
	CHECK(next(5000) == SERVICES_WAIT);
	CHECK(wait_ms == -1);
}

static void the_earliest_wait_among_the_rows_is_given(void)
{
	init(MIXED_RULES, 3);
	services_started(&svc, SERVICE, SERVICE_PID, 0);
	services_started(&svc, HELPER, 201, 0);
	services_started(&svc, SHOW, 202, 0);
	CHECK(ends(202, 100));
	CHECK(ends(SERVICE_PID, 100));
	CHECK(next(100) == SERVICES_WAIT);
	CHECK(wait_ms == 900);
	CHECK(next(1000) == SERVICES_START);
	CHECK(which == SERVICE);
}

static void the_core_waits_for_the_process_helper_as_well(void)
{
	init_display();
	services_started(&svc, DEVICE, DEVICE_PID, 0);
	services_started(&svc, PROCESS, PROCESS_PID, 19500);
	services_started(&svc, CORE, CORE_PID, 0);
	CHECK(ends(PROCESS_PID, 19600));
	CHECK(ends(CORE_PID, 19600));
	CHECK(next(19600) == SERVICES_WAIT);
	CHECK(wait_ms == 900);
}

static void end_all_sees_a_failed_group_other_than_the_first(void)
{
	static const struct service_rule RULES[] = {
		{ 0, 0, SERVICE_BACKS_OFF, false },
		{ 1, 0, SERVICE_FAILS_GROUP, true },
	};

	init(RULES, 2);
	CHECK(!services_end_all(&svc));
	CHECK(services_start_failed(&svc, 1, 0).group_failed);
	CHECK(services_end_all(&svc));
}

static void the_core_waits_for_the_helpers_restart_whatever_its_own_wait(void)
{
	init_display();
	services_started(&svc, PROCESS, PROCESS_PID, 0);
	services_started(&svc, CORE, CORE_PID, 0);
	services_started(&svc, DEVICE, DEVICE_PID, 5000);
	CHECK(ends(CORE_PID, 5000));
	CHECK(ends(DEVICE_PID, 5050));
	CHECK(next(5050) == SERVICES_WAIT);
	CHECK(wait_ms == 950);
	CHECK(next(6000) == SERVICES_START);
	CHECK(which == DEVICE);
}

/* A table of the most rows, none needing another, all in one group. */
static void init_the_most_rows(size_t count)
{
	static const struct service_rule RULES[SERVICES_MAX + 1] = {
		{ GROUP, 0, SERVICE_FAILS_GROUP, false },
		{ GROUP, 0, SERVICE_FAILS_GROUP, false },
		{ GROUP, 0, SERVICE_FAILS_GROUP, false },
		{ GROUP, 0, SERVICE_FAILS_GROUP, false },
		{ GROUP, 0, SERVICE_FAILS_GROUP, false },
	};

	init(RULES, count);
}

static void a_table_of_the_most_rows_is_kept_whole(void)
{
	init_the_most_rows(SERVICES_MAX);
	for (size_t row = 0; row < SERVICES_MAX; row++) {
		CHECK(next(0) == SERVICES_START);
		CHECK(which == row);
		services_started(&svc, row, 300 + (long)row, 0);
	}
	CHECK(next(0) == SERVICES_WAIT);
	CHECK(svc.count == SERVICES_MAX);
}

static void a_table_of_more_than_the_most_rows_keeps_the_first_ones(void)
{
	init_the_most_rows(SERVICES_MAX + 1);
	for (size_t row = 0; row < SERVICES_MAX; row++)
		services_started(&svc, row, 300 + (long)row, 0);
	CHECK(svc.count == SERVICES_MAX);
	CHECK(next(0) == SERVICES_WAIT);
}

static void the_waits_of_two_rows_give_the_earlier(void)
{
	init(MIXED_RULES, 3);
	services_started(&svc, SERVICE, SERVICE_PID, 0);
	services_started(&svc, HELPER, 201, 50);
	services_started(&svc, SHOW, 202, 80);
	CHECK(ends(202, 100));
	CHECK(ends(201, 100));
	CHECK(ends(SERVICE_PID, 100));
	CHECK(next(100) == SERVICES_WAIT);
	CHECK(wait_ms == 900);
}

int main(void)
{
	next_starts_the_device_helper_the_process_helper_and_the_core();
	next_does_not_start_the_core_while_either_helper_is_down();
	next_does_not_start_the_core_without_the_process_helper();
	next_restarts_one_that_ended_1000_ms_after_its_start();
	next_restarts_a_helper_1000_ms_after_its_start_with_no_sweep();
	a_helper_end_leaves_the_other_helper_and_the_core_running();
	ended_is_not_ours_for_any_other_pid();
	ended_names_the_row_it_ended();
	find_names_the_row_with_a_pid();
	find_finds_nothing_for_a_row_that_ended();
	three_quick_ends_in_a_row_are_a_group_failure();
	three_quick_ends_of_either_helper_are_a_group_failure();
	each_row_has_its_own_count_of_quick_ends();
	a_run_of_more_than_10_seconds_breaks_the_row();
	a_run_of_exactly_10_seconds_is_still_quick();
	a_start_failure_fails_the_group();
	after_a_failure_next_signals_each_one_running_once();
	after_a_failure_next_signals_only_what_runs();
	the_group_is_released_once_none_of_it_runs();
	nothing_starts_again_after_a_failure();
	an_end_after_a_failure_is_not_another_failure();
	a_failure_is_reported_by_one_end_only();
	stop_starts_and_signals_nothing_and_keeps_waiting();
	stop_after_a_failure_releases_nothing();
	a_start_in_the_boot_finds_no_leftovers_to_end();
	a_core_restart_ends_the_display_identity_alone();
	a_helper_start_is_preceded_by_no_sweep();
	a_helper_start_does_not_end_the_cores_wait_for_its_sweep();
	a_failure_ends_all_three_before_the_group_is_released();
	rounds_come_100_ms_apart_while_some_remain();
	the_line_comes_at_5_seconds_and_the_start_carries_on();
	a_failure_after_a_core_sweep_begins_its_five_seconds_again();
	the_service_starts_before_the_display_rows();
	the_wait_after_quick_ends_doubles_from_1_second_to_60_seconds();
	a_restart_waits_from_the_previous_start_not_the_end();
	a_run_of_exactly_10_seconds_is_still_a_quick_end_for_the_service();
	a_run_of_more_than_10_seconds_brings_the_wait_back_to_1_second();
	the_third_quick_end_says_the_service_keeps_failing_once();
	a_run_of_more_than_10_seconds_lets_it_say_so_again();
	a_run_of_exactly_10_seconds_does_not_let_it_say_so_again();
	the_first_start_failure_of_a_run_says_it_cannot_start();
	a_start_failure_counts_as_a_quick_end_and_sets_the_wait();
	the_third_start_failure_says_it_keeps_failing();
	a_run_of_more_than_10_seconds_lets_it_say_it_cannot_start_again();
	the_notes_come_together();
	a_start_failure_of_a_display_row_says_it_and_fails_the_group();
	the_service_is_never_signalled_or_released_and_keeps_restarting();
	a_group_failure_signals_its_rows_and_not_the_service();
	stop_ends_the_services_restarts_too();
	the_earliest_wait_among_the_rows_is_given();
	the_core_waits_for_the_process_helper_as_well();
	end_all_sees_a_failed_group_other_than_the_first();
	the_core_waits_for_the_helpers_restart_whatever_its_own_wait();
	a_table_of_the_most_rows_is_kept_whole();
	a_table_of_more_than_the_most_rows_keeps_the_first_ones();
	the_waits_of_two_rows_give_the_earlier();
	return check_status();
}
