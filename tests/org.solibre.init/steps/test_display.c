/* Covers: display-core R1, R13, R33, R34, R35, R37, R46; scene-workers R52, R53, R54 */
#include <errno.h>
#include <signal.h>
#include <string.h>

#include <solibre/paths.h>

#include "../../../src/org.solibre.init/steps/display.h"
#include "../../support/check.h"
#include "../fakes/fakes.h"

#define SERVICES_DIR \
	SOLIBRE_PATH_SYSTEM_CURRENT "/services/" SOLIBRE_DISPLAY_BUNDLE
#define KMSG SOLIBRE_PATH_VIRTUAL_DEVICES "/kmsg"

/* The spawn event of a service: no arguments but its name, no environment. */
#define SPAWN(command, uid, gid)                               \
	"spawn " KMSG " " SERVICES_DIR "/" command " " command \
	" |  / 022 uid=" uid " gid=" gid " service\n"

#define HELPER_SPAWN SPAWN(SOLIBRE_SEAT_HELPER_COMMAND, "0", "0")
#define CORE_SPAWN SPAWN(SOLIBRE_DISPLAY_CORE_COMMAND, "100", "100")

#define KEEPS_FAILING "the display keeps failing; starting a shell on tty1\n"

static struct pid1 pid1;
static struct display disp;

static void fresh(void)
{
	fake_reset();
	memset(&pid1, 0, sizeof(pid1));
	display_init(&disp);
}

static void starts_the_helper_as_root_with_its_output_on_the_kernel_log(void)
{
	fresh();

	display_step_start(&pid1, &disp, DISPLAY_HELPER, 500);

	CHECK_STR(fake.events, HELPER_SPAWN);
	CHECK(disp.procs[DISPLAY_HELPER].pid == FAKE_FIRST_PID);
	CHECK(disp.procs[DISPLAY_HELPER].started_ms == 500);
	CHECK_STR(fake.said, "");
}

static void starts_the_core_as_the_display_user(void)
{
	fresh();

	display_step_start(&pid1, &disp, DISPLAY_CORE, 0);

	CHECK_STR(fake.events, CORE_SPAWN);
	CHECK(disp.procs[DISPLAY_CORE].pid == FAKE_FIRST_PID);
	CHECK(!disp.failed);
}

static void says_why_the_helper_did_not_start_and_fails_the_display(void)
{
	fresh();
	fake.spawn_err[0] = -ENOENT;

	display_step_start(&pid1, &disp, DISPLAY_HELPER, 0);

	CHECK_STR(fake.said, "cannot start the seat helper: "
			     "No such file or directory\n" KEEPS_FAILING);
	CHECK(disp.failed);
	CHECK(disp.procs[DISPLAY_HELPER].pid == 0);
}

static void says_why_the_core_did_not_start_and_fails_the_display(void)
{
	fresh();
	fake.spawn_err[0] = -EACCES;

	display_step_start(&pid1, &disp, DISPLAY_CORE, 0);

	CHECK_STR(fake.said, "cannot start the display core: "
			     "Permission denied\n" KEEPS_FAILING);
	CHECK(disp.failed);
}

static void says_nothing_when_one_ends_and_reports_it_as_the_displays(void)
{
	fresh();
	display_step_start(&pid1, &disp, DISPLAY_CORE, 0);

	CHECK(display_step_ended(&pid1, &disp, FAKE_FIRST_PID, 20000));

	CHECK_STR(fake.said, "");
	CHECK(disp.procs[DISPLAY_CORE].pid == 0);
}

static void reports_a_pid_that_is_not_the_displays_as_not_its(void)
{
	fresh();
	display_step_start(&pid1, &disp, DISPLAY_CORE, 0);

	CHECK(!display_step_ended(&pid1, &disp, 555, 20000));

	CHECK(disp.procs[DISPLAY_CORE].pid == FAKE_FIRST_PID);
}

static void announces_the_failure_when_the_third_quick_end_is_found(void)
{
	fresh();
	display_started(&disp, DISPLAY_CORE, 1, 0);
	CHECK(display_step_ended(&pid1, &disp, 1, 10));
	display_started(&disp, DISPLAY_CORE, 2, 1000);
	CHECK(display_step_ended(&pid1, &disp, 2, 1010));
	CHECK_STR(fake.said, "");
	display_started(&disp, DISPLAY_CORE, 3, 2000);

	CHECK(display_step_ended(&pid1, &disp, 3, 2010));

	CHECK_STR(fake.said, KEEPS_FAILING);
	CHECK(disp.failed);
}

static void signals_a_running_process_with_sigterm_once(void)
{
	fresh();
	display_started(&disp, DISPLAY_CORE, 77, 0);

	display_step_signal(&disp, DISPLAY_CORE);

	CHECK_STR(fake.events, "signal 77 15\n");
	CHECK(disp.procs[DISPLAY_CORE].signalled);
}

static void a_core_restart_ends_the_display_identity_only(void)
{
	fresh();

	display_step_end_leftovers(&pid1, &disp, DISPLAY_CORE, 0);

	CHECK_STR(fake.events, "end-uids 100\n");
	CHECK(disp.swept);
	CHECK_STR(fake.said, "");
}

static void a_helper_restart_ends_the_three_identities(void)
{
	fresh();

	display_step_end_leftovers(&pid1, &disp, DISPLAY_HELPER, 0);

	CHECK_STR(fake.events, "end-uids 100 101 102\n");
}

static void a_display_failure_ends_the_three_identities(void)
{
	fresh();
	display_start_failed(&disp);

	display_step_end_leftovers(&pid1, &disp, DISPLAY_CORE, 0);

	CHECK_STR(fake.events, "end-uids 100 101 102\n");
}

static void the_line_is_said_once_5_seconds_pass_with_some_left(void)
{
	fresh();
	fake.remaining[0] = 1;
	fake.remaining[1] = 1;

	display_step_end_leftovers(&pid1, &disp, DISPLAY_CORE, 0);
	CHECK(!disp.swept);
	CHECK_STR(fake.said, "");
	display_step_end_leftovers(&pid1, &disp, DISPLAY_CORE, 5000);

	CHECK(disp.swept);
	CHECK_STR(fake.said, "display processes remain after 5 seconds\n");
}

static void flushes_tty1_and_releases_its_shell_when_tty1_is_a_console(void)
{
	struct supervisor sup;
	const char *const names[] = { "ttyS0", "tty0" };

	fresh();
	supervisor_init(&sup, names, 2);
	supervisor_hold(&sup, "tty1");

	display_step_release(&disp, &sup);

	CHECK_STR(fake.events, "flush-input tty1\n");
	CHECK(disp.released);
	CHECK(!sup.slots[1].held);
}

static void leaves_tty1_alone_when_it_is_no_console(void)
{
	struct supervisor sup;
	const char *const names[] = { "ttyS0" };

	fresh();
	supervisor_init(&sup, names, 1);

	display_step_release(&disp, &sup);

	CHECK_STR(fake.events, "");
	CHECK(disp.released);
}

int main(void)
{
	starts_the_helper_as_root_with_its_output_on_the_kernel_log();
	starts_the_core_as_the_display_user();
	says_why_the_helper_did_not_start_and_fails_the_display();
	says_why_the_core_did_not_start_and_fails_the_display();
	says_nothing_when_one_ends_and_reports_it_as_the_displays();
	reports_a_pid_that_is_not_the_displays_as_not_its();
	announces_the_failure_when_the_third_quick_end_is_found();
	signals_a_running_process_with_sigterm_once();
	a_core_restart_ends_the_display_identity_only();
	a_helper_restart_ends_the_three_identities();
	a_display_failure_ends_the_three_identities();
	the_line_is_said_once_5_seconds_pass_with_some_left();
	flushes_tty1_and_releases_its_shell_when_tty1_is_a_console();
	leaves_tty1_alone_when_it_is_no_console();
	return check_status();
}
