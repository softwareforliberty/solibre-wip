/* Covers: desktop R3, R11; display-core R1, R13, R33, R34, R35, R37, R46; config-service R49, R54, R55, R56, R57; scene-workers R52, R53, R54 */
/* Covers: seat-helper-split R22, R23, R24 */
/* Covers: pinned-folders R23 */
#include <errno.h>
#include <signal.h>
#include <string.h>

#include <solibre/paths.h>

#include "../../steps/services.h"
#include "../../../../../tests/support/check.h"
#include "../fakes/fakes.h"
#include "../fakes/user_events.h"

#define SERVICES_DIR \
	SOLIBRE_PATH_SYSTEM_CURRENT "/services/" SOLIBRE_DISPLAY_BUNDLE
#define KMSG SOLIBRE_PATH_VIRTUAL_DEVICES "/kmsg"

/* The spawn event of a service: no arguments but its name, no environment. */
#define SPAWN(command, uid, gid)                               \
	"spawn " KMSG " " SERVICES_DIR "/" command " " command \
	" |  / 022 uid=" uid " gid=" gid " service\n"

#define DEVICE_SPAWN SPAWN(SOLIBRE_DEVICE_HELPER_COMMAND, "0", "0")
#define PROCESS_SPAWN SPAWN(SOLIBRE_PROCESS_HELPER_COMMAND, "0", "0")
#define CORE_SPAWN SPAWN(SOLIBRE_DISPLAY_CORE_COMMAND, "100", "100")

#define EDITION "edition-test"
#define SERVICES_DIR_OF(bundle) SOLIBRE_PATH_SYSTEM_CURRENT "/services/" bundle

#define KMSG_PATH SOLIBRE_PATH_VIRTUAL_DEVICES "/kmsg"

#define KEEPS_FAILING "the display keeps failing; starting a shell on tty1\n"

#define CONFIG_KEEPS_FAILING "the config service keeps failing\n"
#define EDITION_ROOT SOLIBRE_PATH_LIBRARY_SETTINGS_EDITIONS "/" EDITION
#define MACHINE_ROOT SOLIBRE_PATH_LIBRARY_SETTINGS_MACHINE
#define RUNTIME_DIR \
	SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE "/" SOLIBRE_CONFIG_BUNDLE
#define CONFIG_IDS "uid=104 gid=104 "

/* An event of the fake owners: a folder given or made, to `config` at 0755. */
#define GIVE(path) "give " path " " CONFIG_IDS "0755\n"
#define MAKE_FOLDER(path) "make-folder " path " " CONFIG_IDS "0755\n"

/* The spawn of the config service: the edition id is its one argument. */
#define CONFIG_SPAWN                                                      \
	"spawn " KMSG " " SERVICES_DIR_OF(                                \
		SOLIBRE_CONFIG_BUNDLE) "/" SOLIBRE_CONFIG_SERVICE_COMMAND \
				       " " SOLIBRE_CONFIG_SERVICE_COMMAND \
				       " " EDITION                        \
				       " |  / 022 uid=104 gid=104 service\n"

#define PINNED_RUNTIME_DIR \
	SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE "/" SOLIBRE_PINNED_PLACES_BUNDLE
#define PINNED_IDS "uid=106 gid=106 "
#define PINNED_KEEPS_FAILING "the pinned-places service keeps failing\n"

/* The start of the pinned-places service: its runtime folder, made at 0755 for
 * its user (R23), then the program with no argument but its name. */
#define PINNED_FOLDER "make-folder " PINNED_RUNTIME_DIR " " PINNED_IDS "0755\n"
#define PINNED_SPAWN                                                                    \
	"spawn " KMSG " " SERVICES_DIR_OF(                                              \
		SOLIBRE_PINNED_PLACES_BUNDLE) "/" SOLIBRE_PINNED_PLACES_SERVICE_COMMAND \
					      " " SOLIBRE_PINNED_PLACES_SERVICE_COMMAND \
					      " |  / 022 uid=106 gid=106 service\n"

static struct pid1 pid1;
static struct services svc;

static void fresh(void)
{
	fake_reset();
	memset(&pid1, 0, sizeof(pid1));
	services_step_init(&svc);
}

static void
starts_each_helper_as_root_with_no_groups_and_its_output_on_the_log(void)
{
	fresh();

	services_step_start(&pid1, &svc, SERVICE_DEVICE_HELPER, 500, EDITION);

	CHECK_STR(fake.events, DEVICE_SPAWN);
	CHECK(svc.procs[SERVICE_DEVICE_HELPER].pid == FAKE_FIRST_PID);
	CHECK(svc.procs[SERVICE_DEVICE_HELPER].started_ms == 500);
	CHECK_STR(fake.said, "");

	fresh();

	services_step_start(&pid1, &svc, SERVICE_PROCESS_HELPER, 700, EDITION);

	CHECK_STR(fake.events, PROCESS_SPAWN);
	CHECK(svc.procs[SERVICE_PROCESS_HELPER].pid == FAKE_FIRST_PID);
	CHECK(svc.procs[SERVICE_PROCESS_HELPER].started_ms == 700);
	CHECK_STR(fake.said, "");
}

static void starts_the_core_as_the_display_user(void)
{
	fresh();

	services_step_start(&pid1, &svc, SERVICE_DISPLAY_CORE, 0, EDITION);

	CHECK_STR(fake.events, CORE_SPAWN);
	CHECK(svc.procs[SERVICE_DISPLAY_CORE].pid == FAKE_FIRST_PID);
	CHECK(!svc.failed[SERVICE_GROUP_DISPLAY]);
}

static void says_why_the_device_helper_did_not_start_and_fails_the_display(void)
{
	fresh();
	fake.spawn_err[0] = -ENOENT;

	services_step_start(&pid1, &svc, SERVICE_DEVICE_HELPER, 0, EDITION);

	CHECK_STR(fake.said, "cannot start the device helper: "
			     "No such file or directory\n" KEEPS_FAILING);
	CHECK(svc.failed[SERVICE_GROUP_DISPLAY]);
	CHECK(svc.procs[SERVICE_DEVICE_HELPER].pid == 0);
}

static void
says_why_the_process_helper_did_not_start_and_fails_the_display(void)
{
	fresh();
	fake.spawn_err[0] = -EACCES;

	services_step_start(&pid1, &svc, SERVICE_PROCESS_HELPER, 0, EDITION);

	CHECK_STR(fake.said, "cannot start the process helper: "
			     "Permission denied\n" KEEPS_FAILING);
	CHECK(svc.failed[SERVICE_GROUP_DISPLAY]);
	CHECK(svc.procs[SERVICE_PROCESS_HELPER].pid == 0);
}

static void says_why_the_core_did_not_start_and_fails_the_display(void)
{
	fresh();
	fake.spawn_err[0] = -EACCES;

	services_step_start(&pid1, &svc, SERVICE_DISPLAY_CORE, 0, EDITION);

	CHECK_STR(fake.said, "cannot start the display core: "
			     "Permission denied\n" KEEPS_FAILING);
	CHECK(svc.failed[SERVICE_GROUP_DISPLAY]);
}

static void says_nothing_when_one_ends_and_reports_it_as_the_displays(void)
{
	fresh();
	services_step_start(&pid1, &svc, SERVICE_DISPLAY_CORE, 0, EDITION);

	CHECK(services_step_ended(&pid1, &svc, FAKE_FIRST_PID, 0, 20000));

	CHECK_STR(fake.said, "");
	CHECK(svc.procs[SERVICE_DISPLAY_CORE].pid == 0);
}

static void reports_a_pid_that_is_not_the_displays_as_not_its(void)
{
	fresh();
	services_step_start(&pid1, &svc, SERVICE_DISPLAY_CORE, 0, EDITION);

	CHECK(!services_step_ended(&pid1, &svc, 555, 0, 20000));

	CHECK(svc.procs[SERVICE_DISPLAY_CORE].pid == FAKE_FIRST_PID);
}

static void announces_the_failure_when_the_third_quick_end_is_found(void)
{
	fresh();
	services_started(&svc, SERVICE_DISPLAY_CORE, 1, 0);
	CHECK(services_step_ended(&pid1, &svc, 1, 0, 10));
	services_started(&svc, SERVICE_DISPLAY_CORE, 2, 1000);
	CHECK(services_step_ended(&pid1, &svc, 2, 0, 1010));
	CHECK_STR(fake.said, "");
	services_started(&svc, SERVICE_DISPLAY_CORE, 3, 2000);

	CHECK(services_step_ended(&pid1, &svc, 3, 0, 2010));

	CHECK_STR(fake.said, KEEPS_FAILING);
	CHECK(svc.failed[SERVICE_GROUP_DISPLAY]);
}

static void signals_a_running_process_with_sigterm_once(void)
{
	fresh();
	services_started(&svc, SERVICE_DISPLAY_CORE, 77, 0);

	services_step_signal(&svc, SERVICE_DISPLAY_CORE);

	CHECK_STR(fake.events, "signal 77 15\n");
	CHECK(svc.procs[SERVICE_DISPLAY_CORE].signalled);
}

static void a_core_restart_ends_the_display_identity_only(void)
{
	fresh();

	services_step_end_leftovers(&pid1, &svc, 0);

	CHECK_STR(fake.events, "end-uids 100\n");
	CHECK(svc.swept);
	CHECK_STR(fake.said, "");
}

static void a_display_failure_ends_the_four_identities(void)
{
	fresh();
	CHECK(services_start_failed(&svc, SERVICE_DISPLAY_CORE, 0)
		      .group_failed);

	services_step_end_leftovers(&pid1, &svc, 0);

	CHECK_STR(fake.events, "end-uids 100 101 102 105\n");
}

static void the_line_is_said_once_5_seconds_pass_with_some_left(void)
{
	fresh();
	fake.remaining[0] = 1;
	fake.remaining[1] = 1;

	services_step_end_leftovers(&pid1, &svc, 0);
	CHECK(!svc.swept);
	CHECK_STR(fake.said, "");
	services_step_end_leftovers(&pid1, &svc, 5000);

	CHECK(svc.swept);
	CHECK_STR(fake.said, "display processes remain after 5 seconds\n");
}

static void flushes_tty1_and_releases_its_shell_when_tty1_is_a_console(void)
{
	struct supervisor sup;
	const char *const names[] = { "ttyS0", "tty0" };

	fresh();
	supervisor_init(&sup, names, 2);
	supervisor_hold(&sup, "tty1");

	services_step_release(&svc, SERVICE_GROUP_DISPLAY, &sup);

	CHECK_STR(fake.events, "flush-input tty1\n");
	CHECK(svc.released[SERVICE_GROUP_DISPLAY]);
	CHECK(!sup.slots[1].held);
}

static void leaves_tty1_alone_when_it_is_no_console(void)
{
	struct supervisor sup;
	const char *const names[] = { "ttyS0" };

	fresh();
	supervisor_init(&sup, names, 1);

	services_step_release(&svc, SERVICE_GROUP_DISPLAY, &sup);

	CHECK_STR(fake.events, "");
	CHECK(svc.released[SERVICE_GROUP_DISPLAY]);
}

static void
starts_config_then_pinned_places_then_the_helpers_then_the_core(void)
{
	size_t which = SERVICE_ROWS;
	long long wait_ms = 0;

	fresh();

	CHECK(services_next(&svc, 0, &which, &wait_ms) == SERVICES_START);
	CHECK(which == SERVICE_CONFIG);
	services_started(&svc, SERVICE_CONFIG, 66, 0);
	CHECK(services_next(&svc, 0, &which, &wait_ms) == SERVICES_START);
	CHECK(which == SERVICE_PINNED_PLACES);
	services_started(&svc, SERVICE_PINNED_PLACES, 67, 0);
	CHECK(services_next(&svc, 0, &which, &wait_ms) == SERVICES_START);
	CHECK(which == SERVICE_DEVICE_HELPER);
	services_started(&svc, SERVICE_DEVICE_HELPER, 77, 0);
	CHECK(services_next(&svc, 0, &which, &wait_ms) == SERVICES_START);
	CHECK(which == SERVICE_PROCESS_HELPER);
	services_started(&svc, SERVICE_PROCESS_HELPER, 78, 0);
	CHECK(services_next(&svc, 0, &which, &wait_ms) == SERVICES_START);
	CHECK(which == SERVICE_DISPLAY_CORE);
}

/* An end by a signal, which init wrote to the kernel log (R22). */
static void
writes_the_line_of_a_helper_ended_by_a_signal_to_the_kernel_log(void)
{
	fresh();
	services_started(&svc, SERVICE_DEVICE_HELPER, 41, 0);
	services_started(&svc, SERVICE_PROCESS_HELPER, 42, 0);

	CHECK(services_step_ended(&pid1, &svc, 41, SIGKILL, 20000));
	CHECK(services_step_ended(&pid1, &svc, 42, SIGSEGV, 20000));

	CHECK_STR(fake.logged,
		  KMSG_PATH " the device helper ended by signal 9\n" KMSG_PATH
			    " the process helper ended by signal 11\n");
	CHECK_STR(fake.said, "");
}

static void writes_the_line_of_a_core_ended_by_a_signal_to_the_kernel_log(void)
{
	fresh();
	services_started(&svc, SERVICE_DISPLAY_CORE, 43, 0);

	CHECK(services_step_ended(&pid1, &svc, 43, SIGABRT, 20000));

	CHECK_STR(fake.logged,
		  KMSG_PATH " the display core ended by signal 6\n");
	CHECK_STR(fake.said, "");
}

static void writes_no_line_for_an_exit_whatever_its_status(void)
{
	fresh();
	services_started(&svc, SERVICE_DEVICE_HELPER, 41, 0);
	services_started(&svc, SERVICE_PROCESS_HELPER, 42, 0);
	services_started(&svc, SERVICE_DISPLAY_CORE, 43, 0);

	CHECK(services_step_ended(&pid1, &svc, 41, 0, 20000));
	CHECK(services_step_ended(&pid1, &svc, 42, 0, 20000));
	CHECK(services_step_ended(&pid1, &svc, 43, 0, 20000));

	CHECK_STR(fake.logged, "");
}

static void writes_no_line_for_a_signal_that_ended_no_service(void)
{
	fresh();
	services_started(&svc, SERVICE_DISPLAY_CORE, 43, 0);

	CHECK(!services_step_ended(&pid1, &svc, 555, SIGKILL, 20000));

	CHECK_STR(fake.logged, "");
}

static void
writes_the_line_of_an_end_by_a_signal_before_the_failure_says_so(void)
{
	fresh();
	services_started(&svc, SERVICE_DISPLAY_CORE, 1, 0);
	CHECK(services_step_ended(&pid1, &svc, 1, SIGKILL, 10));
	services_started(&svc, SERVICE_DISPLAY_CORE, 2, 1000);
	CHECK(services_step_ended(&pid1, &svc, 2, SIGKILL, 1010));
	services_started(&svc, SERVICE_DISPLAY_CORE, 3, 2000);

	CHECK(services_step_ended(&pid1, &svc, 3, SIGKILL, 2010));

	CHECK_STR(fake.said, KEEPS_FAILING);
	CHECK_STR(fake.logged,
		  KMSG_PATH " the display core ended by signal 9\n" KMSG_PATH
			    " the display core ended by signal 9\n" KMSG_PATH
			    " the display core ended by signal 9\n");
}

/* The longest path of a program that the real table needs, plus its NUL. */
static size_t path_bytes(const struct service_row *row)
{
	char path[512];

	CHECK(services_step_program_path(path, sizeof(path), row) == 0);
	return strlen(path) + 1;
}

static void a_program_path_fits_exactly_its_length_and_its_nul(void)
{
	const struct service_row row = { .bundle = "org.example",
					 .command = "serve" };
	size_t bytes = path_bytes(&row);
	char path[512];

	CHECK(services_step_program_path(path, bytes, &row) == 0);
	CHECK_STR(path, SERVICES_DIR_OF("org.example") "/serve");
	CHECK(services_step_program_path(path, bytes - 1, &row) ==
	      -ENAMETOOLONG);
}

static void a_bundle_that_does_not_fit_its_folder_is_a_failure(void)
{
	char bundle[400];
	struct service_row row = { .bundle = bundle, .command = "serve" };
	char path[1024];

	memset(bundle, 'b', sizeof(bundle) - 1);
	bundle[sizeof(bundle) - 1] = '\0';

	CHECK(services_step_program_path(path, sizeof(path), &row) ==
	      -ENAMETOOLONG);
}

static void copies_the_tables_rules_into_the_services(void)
{
	fresh();

	CHECK(svc.count == SERVICE_ROWS);
	/* R23: the table's size is 5. */
	CHECK(SERVICE_ROWS == 5);
	CHECK(SERVICES_MAX >= SERVICE_ROWS);
	CHECK(svc.rules[SERVICE_CONFIG].policy == SERVICE_BACKS_OFF);
	CHECK(!svc.rules[SERVICE_CONFIG].sweeps);
	/* R23: it starts only while the config service runs, backs off, and the
	 * leftover sweep doesn't end it. */
	CHECK(svc.rules[SERVICE_PINNED_PLACES].group == 0);
	CHECK(svc.rules[SERVICE_PINNED_PLACES].needs ==
	      SERVICE_NEEDS(SERVICE_CONFIG));
	CHECK(svc.rules[SERVICE_PINNED_PLACES].policy == SERVICE_BACKS_OFF);
	CHECK(!svc.rules[SERVICE_PINNED_PLACES].sweeps);
	for (size_t row = SERVICE_DEVICE_HELPER; row < SERVICE_DISPLAY_CORE;
	     row++) {
		CHECK(svc.rules[row].group == SERVICE_GROUP_DISPLAY);
		CHECK(svc.rules[row].needs == 0);
		CHECK(svc.rules[row].policy == SERVICE_FAILS_GROUP);
		CHECK(!svc.rules[row].sweeps);
	}
	CHECK(svc.rules[SERVICE_DISPLAY_CORE].group == SERVICE_GROUP_DISPLAY);
	CHECK(svc.rules[SERVICE_DISPLAY_CORE].needs ==
	      (SERVICE_NEEDS(SERVICE_DEVICE_HELPER) |
	       SERVICE_NEEDS(SERVICE_PROCESS_HELPER)));
	CHECK(svc.rules[SERVICE_DISPLAY_CORE].policy == SERVICE_FAILS_GROUP);
	CHECK(svc.rules[SERVICE_DISPLAY_CORE].sweeps);
}

static void gives_both_settings_roots_to_config(void)
{
	fresh();

	services_step_prepare(&pid1, EDITION);

	CHECK_STR(fake.events,
		  GIVE(EDITION_ROOT) GIVE(MACHINE_ROOT) USER_FOLDERS);
	CHECK_STR(fake.said, "");
}

static void says_which_root_it_could_not_give_and_gives_the_other(void)
{
	fresh();
	fake.fail_give_at = EDITION_ROOT;
	fake.give_err = -EIO;

	services_step_prepare(&pid1, EDITION);

	CHECK_STR(fake.calls,
		  GIVE(EDITION_ROOT) GIVE(MACHINE_ROOT) USER_FOLDERS);
	CHECK_STR(fake.said, "cannot give " EDITION_ROOT
			     " to the config service: Input/output error\n");
}

static void says_a_root_that_is_no_folder_is_not_one(void)
{
	fresh();
	fake.fail_give_at = MACHINE_ROOT;
	fake.give_err = -ENOTDIR;

	services_step_prepare(&pid1, EDITION);

	CHECK_STR(fake.said, "cannot give " MACHINE_ROOT
			     " to the config service: Not a directory\n");
}

static void says_a_root_that_does_not_fit_with_the_path_it_could_hold(void)
{
	char edition[400];

	fresh();
	memset(edition, 'e', sizeof(edition) - 1);
	edition[sizeof(edition) - 1] = '\0';

	services_step_prepare(&pid1, edition);

	/* The machine's root is still given, the edition's never tried. */
	CHECK_STR(fake.calls, GIVE(MACHINE_ROOT) USER_FOLDERS);
	CHECK(strstr(fake.said,
		     "cannot give " SOLIBRE_PATH_LIBRARY_SETTINGS_EDITIONS
		     "/eeee") == fake.said);
	CHECK(strstr(fake.said,
		     " to the config service: File name too long\n") != NULL);
}

/* The edition's root with this many characters of edition id, prepared. */
static void prepare_with_an_edition_of(size_t length)
{
	char edition[512];

	fresh();
	memset(edition, 'e', length);
	edition[length] = '\0';
	services_step_prepare(&pid1, edition);
}

static void a_root_of_exactly_the_buffers_size_is_cut_and_refused(void)
{
	/* The root is "<editions folder>/<id>" in 256 bytes with a NUL. */
	const size_t room =
		255 - strlen(SOLIBRE_PATH_LIBRARY_SETTINGS_EDITIONS "/");

	prepare_with_an_edition_of(room);
	CHECK(strstr(fake.said, "File name too long") == NULL);
	prepare_with_an_edition_of(room + 1);
	CHECK(strstr(fake.said, "File name too long") != NULL);
}

static void makes_the_runtime_folder_then_starts_the_config_service(void)
{
	fresh();

	services_step_start(&pid1, &svc, SERVICE_CONFIG, 500, EDITION);

	CHECK_STR(fake.events, MAKE_FOLDER(RUNTIME_DIR) CONFIG_SPAWN);
	CHECK(svc.procs[SERVICE_CONFIG].pid == FAKE_FIRST_PID);
	CHECK_STR(fake.said, "");
}

static void makes_the_runtime_folder_then_starts_the_pinned_places_service(void)
{
	fresh();

	services_step_start(&pid1, &svc, SERVICE_PINNED_PLACES, 500, EDITION);

	CHECK_STR(fake.events, PINNED_FOLDER PINNED_SPAWN);
	CHECK(svc.procs[SERVICE_PINNED_PLACES].pid == FAKE_FIRST_PID);
	CHECK_STR(fake.said, "");
}

static void
a_pinned_places_runtime_folder_that_cannot_be_made_is_a_start_failure(void)
{
	fresh();
	fake.folder_err = -EACCES;

	services_step_start(&pid1, &svc, SERVICE_PINNED_PLACES, 0, EDITION);

	CHECK_STR(fake.calls, PINNED_FOLDER);
	CHECK_STR(
		fake.said,
		"cannot start the pinned-places service: Permission denied\n");
	CHECK(svc.procs[SERVICE_PINNED_PLACES].pid == 0);
}

static void
says_the_pinned_places_service_keeps_failing_at_the_third_quick_end(void)
{
	fresh();
	services_started(&svc, SERVICE_PINNED_PLACES, 1, 0);
	CHECK(services_step_ended(&pid1, &svc, 1, 0, 10));
	services_started(&svc, SERVICE_PINNED_PLACES, 2, 1000);
	CHECK(services_step_ended(&pid1, &svc, 2, 0, 1010));
	CHECK_STR(fake.said, "");
	services_started(&svc, SERVICE_PINNED_PLACES, 3, 3000);

	CHECK(services_step_ended(&pid1, &svc, 3, 0, 3010));

	CHECK_STR(fake.said, PINNED_KEEPS_FAILING);
	CHECK(!svc.failed[0]);
}

static void a_runtime_folder_that_cannot_be_made_is_a_start_failure(void)
{
	fresh();
	fake.folder_err = -EACCES;

	services_step_start(&pid1, &svc, SERVICE_CONFIG, 0, EDITION);

	CHECK_STR(fake.calls, MAKE_FOLDER(RUNTIME_DIR));
	CHECK_STR(fake.said,
		  "cannot start the config service: Permission denied\n");
	CHECK(svc.procs[SERVICE_CONFIG].pid == 0);
	CHECK(svc.procs[SERVICE_CONFIG].quick_ends == 1);
	CHECK(!svc.failed[0]);
}

static void says_why_the_config_service_did_not_start_once_per_run(void)
{
	fresh();
	fake.spawn_err[0] = -ENOENT;
	fake.spawn_err[1] = -ENOENT;

	services_step_start(&pid1, &svc, SERVICE_CONFIG, 0, EDITION);
	services_step_start(&pid1, &svc, SERVICE_CONFIG, 1000, EDITION);

	CHECK_STR(fake.said, "cannot start the config service: "
			     "No such file or directory\n");
}

static void says_the_config_service_keeps_failing_at_the_third_quick_end(void)
{
	fresh();
	services_started(&svc, SERVICE_CONFIG, 1, 0);
	CHECK(services_step_ended(&pid1, &svc, 1, 0, 10));
	services_started(&svc, SERVICE_CONFIG, 2, 1000);
	CHECK(services_step_ended(&pid1, &svc, 2, 0, 1010));
	CHECK_STR(fake.said, "");
	services_started(&svc, SERVICE_CONFIG, 3, 3000);

	CHECK(services_step_ended(&pid1, &svc, 3, 0, 3010));

	CHECK_STR(fake.said, CONFIG_KEEPS_FAILING);
	/* It fails no group: it is started again, after a longer wait. */
	CHECK(!svc.failed[0]);
	CHECK(!svc.failed[SERVICE_GROUP_DISPLAY]);
}

/* The program path of a row whose bundle has this many characters. */
static int path_of_a_bundle_of(size_t length, char *path, size_t size)
{
	char bundle[512];
	struct service_row row = { .bundle = bundle, .command = "serve" };

	memset(bundle, 'b', length);
	bundle[length] = '\0';
	return services_step_program_path(path, size, &row);
}

static void a_bundle_folder_of_exactly_the_buffers_size_is_cut_and_refused(void)
{
	/* The folder is "<services folder>/<bundle>" in 256 bytes with a NUL. */
	const size_t room = 255 - strlen(SERVICES_DIR_OF(""));
	char path[1024];

	CHECK(path_of_a_bundle_of(room, path, sizeof(path)) == 0);
	CHECK(path_of_a_bundle_of(room + 1, path, sizeof(path)) ==
	      -ENAMETOOLONG);
}

int main(void)
{
	starts_each_helper_as_root_with_no_groups_and_its_output_on_the_log();
	starts_the_core_as_the_display_user();
	says_why_the_device_helper_did_not_start_and_fails_the_display();
	says_why_the_process_helper_did_not_start_and_fails_the_display();
	says_why_the_core_did_not_start_and_fails_the_display();
	says_nothing_when_one_ends_and_reports_it_as_the_displays();
	reports_a_pid_that_is_not_the_displays_as_not_its();
	announces_the_failure_when_the_third_quick_end_is_found();
	signals_a_running_process_with_sigterm_once();
	a_core_restart_ends_the_display_identity_only();
	a_display_failure_ends_the_four_identities();
	the_line_is_said_once_5_seconds_pass_with_some_left();
	flushes_tty1_and_releases_its_shell_when_tty1_is_a_console();
	leaves_tty1_alone_when_it_is_no_console();
	starts_config_then_pinned_places_then_the_helpers_then_the_core();
	writes_the_line_of_a_helper_ended_by_a_signal_to_the_kernel_log();
	writes_the_line_of_a_core_ended_by_a_signal_to_the_kernel_log();
	writes_no_line_for_an_exit_whatever_its_status();
	writes_no_line_for_a_signal_that_ended_no_service();
	writes_the_line_of_an_end_by_a_signal_before_the_failure_says_so();
	a_program_path_fits_exactly_its_length_and_its_nul();
	a_bundle_that_does_not_fit_its_folder_is_a_failure();
	copies_the_tables_rules_into_the_services();
	gives_both_settings_roots_to_config();
	says_which_root_it_could_not_give_and_gives_the_other();
	says_a_root_that_is_no_folder_is_not_one();
	says_a_root_that_does_not_fit_with_the_path_it_could_hold();
	a_root_of_exactly_the_buffers_size_is_cut_and_refused();
	makes_the_runtime_folder_then_starts_the_config_service();
	a_runtime_folder_that_cannot_be_made_is_a_start_failure();
	says_why_the_config_service_did_not_start_once_per_run();
	says_the_config_service_keeps_failing_at_the_third_quick_end();
	makes_the_runtime_folder_then_starts_the_pinned_places_service();
	a_pinned_places_runtime_folder_that_cannot_be_made_is_a_start_failure();
	says_the_pinned_places_service_keeps_failing_at_the_third_quick_end();
	a_bundle_folder_of_exactly_the_buffers_size_is_cut_and_refused();
	return check_status();
}
