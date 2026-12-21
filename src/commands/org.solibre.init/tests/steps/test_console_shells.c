/* Covers: console-shell R25, R28, R29, R30, R31, R32, R33, R34, R35, R42 */
/* Covers: process-identities R8; desktop R11 */
/* Covers: display-core R1, R13, R32, R33, R34, R35, R36, R37, R59 */
/* Covers: seat-helper-split R22, R23, R24, R25 */
/* Covers: pinned-folders R23 */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/reboot.h>

#include <solibre/paths.h>

#include "../../steps/console-shells.h"
#include "../../../../../tests/support/check.h"
#include "../fakes/fakes.h"
#include "../fakes/user_events.h"

#define BASH_DIR SOLIBRE_PATH_SYSTEM_CURRENT "/commands/" SOLIBRE_BASH_BUNDLE
#define TEMP_DIR SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE "/" SOLIBRE_BASH_BUNDLE
#define SHELL_PATH                                            \
	SOLIBRE_PATH_SYSTEM_CURRENT                           \
	"/commands/org.gnu.bash:" SOLIBRE_PATH_SYSTEM_CURRENT \
	"/commands/net.landley.toybox"

/* The spawn event of a shell on the device of a console, with its TERM. */
#define SPAWN(device, term)                                           \
	"spawn " SOLIBRE_PATH_VIRTUAL_DEVICES "/" device " " BASH_DIR \
	"/bash bash --rcfile " BASH_DIR "/profile | PATH=" SHELL_PATH \
	" SHELL=" BASH_DIR "/bash TERM=" term " TMPDIR=" TEMP_DIR     \
	" HISTFILE= / 022 uid=0 gid=0 terminal\n"

#define SERVICES_DIR \
	SOLIBRE_PATH_SYSTEM_CURRENT "/services/" SOLIBRE_DISPLAY_BUNDLE
#define KMSG SOLIBRE_PATH_VIRTUAL_DEVICES "/kmsg"

/* The spawn event of one of the display's services (R1, R13). */
#define SERVICE(command, uid, gid)                             \
	"spawn " KMSG " " SERVICES_DIR "/" command " " command \
	" |  / 022 uid=" uid " gid=" gid " service\n"

#define DEVICE SERVICE(SOLIBRE_DEVICE_HELPER_COMMAND, "0", "0")
#define PROCESS SERVICE(SOLIBRE_PROCESS_HELPER_COMMAND, "0", "0")
#define CORE SERVICE(SOLIBRE_DISPLAY_CORE_COMMAND, "100", "100")

#define SERVICES_OF(bundle) SOLIBRE_PATH_SYSTEM_CURRENT "/services/" bundle
#define PINNED_DIR \
	SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE "/" SOLIBRE_PINNED_PLACES_BUNDLE
#define CONFIG_DIR \
	SOLIBRE_PATH_SYSTEM_CURRENT "/services/" SOLIBRE_CONFIG_BUNDLE
#define EDITION_ROOT SOLIBRE_PATH_LIBRARY_SETTINGS_EDITIONS "/edition-test"
#define RUNTIME_DIR \
	SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE "/" SOLIBRE_CONFIG_BUNDLE

/* R54's two gives, desktop R3's folders, and the start of the config service: R55's folder, then
 * the program, whose one argument is the edition id (R49). */
#define GIVES                                          \
	"give " EDITION_ROOT " uid=104 gid=104 0755\n" \
	"give " SOLIBRE_PATH_LIBRARY_SETTINGS_MACHINE  \
	" uid=104 gid=104 0755\n" USER_FOLDERS
#define CONFIG_START                                                    \
	"make-folder " RUNTIME_DIR " uid=104 gid=104 0755\n"            \
	"spawn " KMSG " " CONFIG_DIR "/" SOLIBRE_CONFIG_SERVICE_COMMAND \
	" " SOLIBRE_CONFIG_SERVICE_COMMAND                              \
	" edition-test |  / 022 uid=104 gid=104 service\n"

/* The start of the pinned-places service after the config service's: its
 * runtime folder, then the program (pinned-folders R23). */
#define PINNED_START                                                                    \
	"make-folder " PINNED_DIR " uid=106 gid=106 0755\n"                             \
	"spawn " KMSG " " SERVICES_OF(                                                  \
		SOLIBRE_PINNED_PLACES_BUNDLE) "/" SOLIBRE_PINNED_PLACES_SERVICE_COMMAND \
					      " " SOLIBRE_PINNED_PLACES_SERVICE_COMMAND \
					      " |  / 022 uid=106 gid=106 service\n"

/* What a start does first: R59's call, R54's gives, then the config service,
 * the pinned-places service, the device helper, the process helper and the core (seat-helper-split
 * R22). */
#define DISPLAY_UP \
	"disable-cad\n" GIVES CONFIG_START PINNED_START DEVICE PROCESS CORE

/* The pids of the config service and the display's processes, which start
 * first, and the shell's. */
#define DEVICE_PID (FAKE_FIRST_PID + 2)
#define PROCESS_PID (FAKE_FIRST_PID + 3)
#define CORE_PID (FAKE_FIRST_PID + 4)
#define SHELL_PID (FAKE_FIRST_PID + 5)

#define KEEPS_FAILING "the display keeps failing; starting a shell on tty1\n"

#define NO_SHELL "no shell could be started on any console"

static struct pid1 pid1;

static void fresh(void)
{
	fake_reset();
	memset(&pid1, 0, sizeof(pid1));
}

/* A start with the consoles init read, in file order. */
static void fresh_with(const char *const *names, size_t n)
{
	fresh();
	for (size_t i = 0; i < n; i++)
		snprintf(pid1.con.names[i], sizeof(pid1.con.names[i]), "%s",
			 names[i]);
	pid1.con.named = n;
}

static void fresh_serial_and_vt(void)
{
	const char *const names[] = { "ttyS0", "tty0" };

	fresh_with(names, 2);
}

static void fresh_serial(void)
{
	const char *const names[] = { "ttyS0" };

	fresh_with(names, 1);
}

static void supervise(void *unused)
{
	(void)unused;
	console_shells_supervise(&pid1, "edition-test");
}

/* Puts an event on the fake clock's script. */
static void at(size_t i, long long ms, enum event_kind kind, int sig)
{
	fake.script[i] = (struct fake_event){ ms, kind, sig };
	fake.script_len = i + 1;
}

static void prepare(void *unused)
{
	(void)unused;
	console_shells_prepare(&pid1);
}

static void makes_the_temp_folder_sets_up_shutdown_then_quiets_the_kernel(void)
{
	fresh();

	CHECK(!fake_boot_fails(prepare, NULL));
	/* The shutdown table's signals, in its order: poweroff, reboot, halt. */
	CHECK_STR(fake.events, "mkdir " TEMP_DIR " 0700\n"
			       "events-setup 12 15 10\n"
			       "console-level 4\n");
	CHECK_STR(fake.message, "");
}

static void says_so_and_goes_on_when_the_console_level_cannot_be_set(void)
{
	fresh();
	fake.level_err = -EPERM;

	CHECK(!fake_boot_fails(prepare, NULL));
	CHECK_STR(fake.said, "cannot lower the console log level: "
			     "Operation not permitted\n");
	CHECK_STR(fake.message, "");
}

static void fails_the_boot_when_the_temp_folder_cannot_be_made(void)
{
	fresh();
	fake.fail_mkdir_at = TEMP_DIR;
	fake.mkdir_err = -EACCES;

	CHECK(fake_boot_fails(prepare, NULL));
	CHECK_STR(fake.message,
		  "cannot create " TEMP_DIR ": Permission denied");
	CHECK(strstr(fake.events, "events-setup") == NULL);
}

static void fails_the_boot_when_shutdown_cannot_be_set_up(void)
{
	fresh();
	fake.events_err = -EPERM;

	CHECK(fake_boot_fails(prepare, NULL));
	CHECK_STR(fake.message,
		  "cannot set up shutdown: Operation not permitted");
	CHECK(strstr(fake.events, "console-level") == NULL);
}

static void starts_a_shell_on_each_console_but_tty1_in_order(void)
{
	const char *const names[] = { "ttyS0", "ttyS1", "tty0" };

	fresh_with(names, 3);

	CHECK(fake_boot_fails(supervise, NULL));
	/* tty0 is the VT tty1, which the display holds (R32, R36). */
	CHECK_STR(fake.events, DISPLAY_UP SPAWN("ttyS0", "vt100") SPAWN(
				       "ttyS1", "vt100") "wait -1\nidle\n");
	CHECK_STR(fake.said, "");
	CHECK_STR(fake.message, "");
}

static void starts_no_shell_on_tty1_while_the_display_runs(void)
{
	fresh_serial_and_vt();

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.events,
		  DISPLAY_UP SPAWN("ttyS0", "vt100") "wait -1\nidle\n");
	CHECK(strstr(fake.events, "linux") == NULL);
}

static void starts_a_shell_on_each_of_eight_consoles(void)
{
	const char *const names[] = { "a", "b", "c", "d", "e", "f", "g", "h" };

	fresh_with(names, 8);

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.events,
		  DISPLAY_UP SPAWN("a", "vt100") SPAWN("b", "vt100") SPAWN(
			  "c", "vt100") SPAWN("d", "vt100") SPAWN("e", "vt100")
			  SPAWN("f", "vt100") SPAWN("g", "vt100")
				  SPAWN("h", "vt100") "wait -1\nidle\n");
}

static void gives_up_a_console_on_a_start_failure_and_keeps_the_other(void)
{
	const char *const names[] = { "ttyS0", "ttyS1" };

	fresh_with(names, 2);
	fake.spawn_err[5] = -ENOENT;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.said, "cannot start a shell on ttyS0: "
			     "No such file or directory\n");
	CHECK_STR(fake.events,
		  DISPLAY_UP SPAWN(
			  "ttyS0",
			  "vt100") "say cannot start a shell on ttyS0: "
				   "No such file or directory\n" SPAWN(
					   "ttyS1", "vt100") "wait -1\nidle\n");
}

static void gives_up_a_console_whose_device_cannot_be_named(void)
{
	const char *const names[] = { "ttyS0", "ttyS1" };

	fresh_with(names, 2);
	fake.device_err = -ENAMETOOLONG;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.said, "cannot start a shell on ttyS0: "
			     "File name too long\n"
			     "cannot start a shell on ttyS1: "
			     "File name too long\n");
	CHECK_STR(fake.message, NO_SHELL);
	CHECK(fake.spawns == 5); /* the config and pinned-places services, the
				    two helpers and the core */
}

/* R30 and R34: the boot failure, and nothing waited for or reaped after. */
static void fails_the_boot_when_there_is_no_console(void)
{
	fresh_with(NULL, 0);

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.message, NO_SHELL);
	CHECK_STR(fake.events, DISPLAY_UP);
}

static void fails_the_boot_when_every_start_fails(void)
{
	const char *const names[] = { "ttyS0", "ttyS1" };

	fresh_with(names, 2);
	fake.spawn_err[5] = -EIO;
	fake.spawn_err[6] = -EIO;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.said,
		  "cannot start a shell on ttyS0: Input/output error\n"
		  "cannot start a shell on ttyS1: Input/output error\n");
	CHECK_STR(fake.message, NO_SHELL);
	CHECK_STR(
		fake.events,
		DISPLAY_UP SPAWN("ttyS0", "vt100") "say cannot start a shell on ttyS0: Input/output error\n" SPAWN(
			"ttyS1",
			"vt100") "say cannot start a shell on ttyS1: Input/output error\n");
}

static void goes_on_waiting_after_a_failed_wait(void)
{
	fresh_serial();
	fake.wait_err = -EINVAL;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(
		fake.events,
		DISPLAY_UP SPAWN("ttyS0", "vt100") "wait -1\nwait -1\nidle\n");
}

static void restarts_a_shell_no_sooner_than_a_second_after_its_start(void)
{
	fresh_serial();
	at(0, 400, EVENT_CHILD, 0);
	fake.reaped[0] = SHELL_PID;
	fake.reaped_len = 1;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.events,
		  DISPLAY_UP SPAWN(
			  "ttyS0",
			  "vt100") "wait -1\n"
				   "reap 105\nreap none\nwait 600\n" SPAWN(
					   "ttyS0", "vt100") "wait -1\nidle\n");
	CHECK_STR(fake.said, "");
	CHECK(fake.now_ms == 1000);
}

static void restarts_a_shell_at_once_when_it_ran_for_a_second(void)
{
	fresh_serial();
	at(0, 1500, EVENT_CHILD, 0);
	fake.reaped[0] = SHELL_PID;
	fake.reaped_len = 1;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.events,
		  DISPLAY_UP SPAWN("ttyS0",
				   "vt100") "wait -1\n"
					    "reap 105\nreap none\n" SPAWN(
						    "ttyS0",
						    "vt100") "wait -1\nidle\n");
}

static void changes_nothing_for_a_reaped_stranger(void)
{
	fresh_serial();
	at(0, 400, EVENT_CHILD, 0);
	fake.reaped[0] = 555;
	fake.reaped_len = 1;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.events,
		  DISPLAY_UP SPAWN(
			  "ttyS0",
			  "vt100") "wait -1\n"
				   "reap 555\nreap none\nwait -1\nidle\n");
}

static void reaps_every_child_that_ended_on_one_event(void)
{
	fresh_serial();
	at(0, 400, EVENT_CHILD, 0);
	fake.reaped[0] = 555;
	fake.reaped[1] = 556;
	fake.reaped_len = 2;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(
		fake.events,
		DISPLAY_UP SPAWN(
			"ttyS0",
			"vt100") "wait -1\n"
				 "reap 555\nreap 556\nreap none\nwait -1\nidle\n");
}

/* The spec's Shutdown table. */
static const struct {
	int signal;
	const char *message;
	unsigned int command;
} ROWS[] = {
	{ SIGUSR2, "powering off", RB_POWER_OFF },
	{ SIGTERM, "rebooting", RB_AUTOBOOT },
	{ SIGUSR1, "halting", RB_HALT_SYSTEM },
};

#define TERM_THEN_HUP "signal-others 15\nsignal-others 1\n"
#define KILL "signal-others 9\n"

/* The events of a started shell and a request at 50 ms, the rest scripted. */
static void request(size_t row)
{
	fresh_serial();
	at(0, 50, EVENT_SIGNAL, ROWS[row].signal);
}

static void carries_out_each_shutdown_request_in_order(void)
{
	char want[2048];

	for (size_t i = 0; i < sizeof(ROWS) / sizeof(ROWS[0]); i++) {
		request(i);
		fake.reap_echild = true;

		CHECK(fake_boot_fails(supervise, NULL));
		/* The format is built from literals. */
		/* Flawfinder: ignore */
		snprintf(want, sizeof(want),
			 DISPLAY_UP SPAWN("ttyS0",
					  "vt100") "wait -1\n"
						   "say %s\n" TERM_THEN_HUP
						   "reap echild\n" KILL
						   "power %#x\nidle\n",
			 ROWS[i].message, ROWS[i].command);
		CHECK_STR(fake.events, want);
	}
}

static void waits_three_seconds_for_the_others_then_kills(void)
{
	request(0);

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.events,
		  DISPLAY_UP SPAWN(
			  "ttyS0",
			  "vt100") "wait -1\n"
				   "say powering off\n" TERM_THEN_HUP
				   "reap none\nwait 3000\nreap none\n" KILL
				   "power 0x4321fedc\nidle\n");
	CHECK(fake.now_ms == 3050);
}

static void reaps_the_others_that_ended_and_stops_at_no_child_left(void)
{
	request(0);
	fake.reaped[0] = 777;
	fake.reaped_len = 1;
	fake.reap_echild = true;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.events,
		  DISPLAY_UP SPAWN("ttyS0",
				   "vt100") "wait -1\n"
					    "say powering off\n" TERM_THEN_HUP
					    "reap 777\nreap echild\n" KILL
					    "power 0x4321fedc\nidle\n");
	CHECK(fake.now_ms == 50);
}

static void takes_a_second_request_without_acting_on_it(void)
{
	request(0);
	at(1, 60, EVENT_SIGNAL, SIGTERM);

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.events,
		  DISPLAY_UP SPAWN(
			  "ttyS0",
			  "vt100") "wait -1\n"
				   "say powering off\n" TERM_THEN_HUP
				   "reap none\nwait 3000\n"
				   "reap none\nwait 2990\nreap none\n" KILL
				   "power 0x4321fedc\nidle\n");
}

static void restarts_no_shell_that_ends_during_shutdown(void)
{
	request(0);
	at(1, 70, EVENT_CHILD, 0);
	fake.reaped[0] = SHELL_PID;
	fake.reaped_len = 1;
	fake.reap_echild = true;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK(fake.spawns == 6);
	CHECK(strstr(fake.events, "reap 105\n") != NULL);
	CHECK(strstr(fake.events, "power 0x4321fedc\nidle\n") != NULL);
}

static void idles_when_the_machine_does_not_stop(void)
{
	request(2);
	fake.reap_echild = true;
	fake.power_err = -EPERM;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(
		fake.events,
		DISPLAY_UP SPAWN("ttyS0", "vt100") "wait -1\n"
						   "say halting\n" TERM_THEN_HUP
						   "reap echild\n" KILL
						   "power 0xcdef0123\nidle\n");
}

static void ignores_a_signal_that_is_no_shutdown_request(void)
{
	fresh_serial();
	at(0, 50, EVENT_SIGNAL, SIGHUP);

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(
		fake.events,
		DISPLAY_UP SPAWN("ttyS0", "vt100") "wait -1\nwait -1\nidle\n");
}

static void disables_ctrl_alt_del_before_it_starts_the_device_helper(void)
{
	fresh_serial();

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK(strstr(fake.events,
		     "disable-cad\n" GIVES CONFIG_START PINNED_START DEVICE) ==
	      fake.events);
	CHECK_STR(fake.said, "");
}

static void says_so_and_carries_on_when_ctrl_alt_del_cannot_be_disabled(void)
{
	fresh_serial();
	fake.cad_err = -EPERM;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.said, "cannot disable Ctrl-Alt-Del: "
			     "Operation not permitted\n");
	CHECK_STR(fake.events,
		  "disable-cad\nsay cannot disable Ctrl-Alt-Del: "
		  "Operation not permitted\n" GIVES CONFIG_START PINNED_START
			  DEVICE PROCESS CORE SPAWN("ttyS0",
						    "vt100") "wait -1\nidle\n");
}

/* The rounds that end leftovers, as the fake's end-uids lines record them. */
#define END_ALL "end-uids 100 101 102 105\n"
#define END_DISPLAY "end-uids 100\n"

static void
restarts_the_device_helper_with_no_sweep_a_second_after_its_start(void)
{
	fresh_serial();
	at(0, 400, EVENT_CHILD, 0);
	fake.reaped[0] = DEVICE_PID;
	fake.reaped_len = 1;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.events,
		  DISPLAY_UP SPAWN(
			  "ttyS0",
			  "vt100") "wait -1\n"
				   "reap 102\nreap none\nwait 600\n" DEVICE
				   "wait -1\nidle\n");
	CHECK_STR(fake.said, "");
	CHECK(fake.now_ms == 1000);
}

static void
restarts_the_process_helper_with_no_sweep_a_second_after_its_start(void)
{
	fresh_serial();
	at(0, 400, EVENT_CHILD, 0);
	fake.reaped[0] = PROCESS_PID;
	fake.reaped_len = 1;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.events,
		  DISPLAY_UP SPAWN(
			  "ttyS0",
			  "vt100") "wait -1\n"
				   "reap 103\nreap none\nwait 600\n" PROCESS
				   "wait -1\nidle\n");
	CHECK_STR(fake.said, "");
	CHECK(fake.now_ms == 1000);
}

static void restarts_the_core_no_sooner_than_a_second_after_its_start(void)
{
	fresh_serial();
	at(0, 400, EVENT_CHILD, 0);
	fake.reaped[0] = CORE_PID;
	fake.reaped_len = 1;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(
		fake.events,
		DISPLAY_UP SPAWN(
			"ttyS0",
			"vt100") "wait -1\n"
				 "reap 104\nreap none\nwait 600\n" END_DISPLAY CORE
				 "wait -1\nidle\n");
	CHECK_STR(fake.said, "");
}

static void logs_a_display_process_that_a_signal_ended_and_restarts_it(void)
{
	fresh_serial();
	at(0, 400, EVENT_CHILD, 0);
	fake.reaped[0] = PROCESS_PID;
	fake.reaped_signal[0] = SIGKILL;
	fake.reaped_len = 1;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.logged, KMSG " the process helper ended by signal 9\n");
	CHECK_STR(fake.said, "");
	CHECK(fake.spawns == 7);
}

static void falls_back_to_a_shell_on_tty1_after_three_quick_core_ends(void)
{
	fresh_serial_and_vt();
	at(0, 100, EVENT_CHILD, 0);
	at(1, 1100, EVENT_CHILD, 0);
	at(2, 2100, EVENT_CHILD, 0);
	at(3, 2200, EVENT_CHILD, 0);
	fake.reaped[0] = CORE_PID;
	fake.reaped[1] = 106;
	fake.reaped_at_ms[1] = 1100;
	fake.reaped[2] = 107;
	fake.reaped_at_ms[2] = 2100;
	fake.reaped[3] = DEVICE_PID;
	fake.reaped_at_ms[3] = 2200;
	fake.reaped[4] = PROCESS_PID;
	fake.reaped_at_ms[4] = 2200;
	fake.reaped_len = 5;

	CHECK(fake_boot_fails(supervise, NULL));
	/* R35's line when the third end is found, then SIGTERM to each helper
	 * still running, then the shell once none runs. */
	CHECK_STR(
		fake.events,
		DISPLAY_UP SPAWN(
			"ttyS0",
			"vt100") "wait -1\n"
				 "reap 104\nreap none\nwait 900\n" END_DISPLAY CORE
				 "wait -1\n"
				 "reap 106\nreap none\nwait 900\n" END_DISPLAY CORE
				 "wait -1\n"
				 "reap 107\nsay " KEEPS_FAILING "reap none\n"
				 "signal 102 15\nsignal 103 15\nwait -1\n"
				 "reap 102\nreap 103\nreap none\n" END_ALL
				 "flush-input tty1\n" SPAWN(
					 "tty1", "linux") "wait -1\nidle\n");
	CHECK_STR(fake.said, KEEPS_FAILING);
}

static void falls_back_to_tty1_when_the_device_helper_cannot_be_started(void)
{
	fresh_serial_and_vt();
	fake.spawn_err[2] = -ENOENT;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.said, "cannot start the device helper: "
			     "No such file or directory\n" KEEPS_FAILING);
	CHECK_STR(fake.events,
		  "disable-cad\n" GIVES CONFIG_START PINNED_START DEVICE
		  "say cannot start the device helper: "
		  "No such file or directory\nsay " KEEPS_FAILING END_ALL
		  "flush-input tty1\n" SPAWN("ttyS0", "vt100")
			  SPAWN("tty1", "linux") "wait -1\nidle\n");
}

static void falls_back_to_tty1_when_the_process_helper_cannot_be_started(void)
{
	fresh_serial_and_vt();
	fake.spawn_err[3] = -EACCES;
	at(0, 100, EVENT_CHILD, 0);
	fake.reaped[0] = DEVICE_PID;
	fake.reaped_len = 1;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.said, "cannot start the process helper: "
			     "Permission denied\n" KEEPS_FAILING);
	CHECK(strstr(fake.events, "signal 102 15\n") != NULL);
	CHECK(strstr(fake.events, "flush-input tty1\n") != NULL);
}

static void starts_no_display_process_that_ends_during_shutdown(void)
{
	request(0);
	at(1, 70, EVENT_CHILD, 0);
	fake.reaped[0] = CORE_PID;
	fake.reaped_len = 1;
	fake.reap_echild = true;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK(fake.spawns == 6);
	CHECK(strstr(fake.events, "reap 104\n") != NULL);
	CHECK(strstr(fake.events, "power 0x4321fedc\nidle\n") != NULL);
}

int main(void)
{
	makes_the_temp_folder_sets_up_shutdown_then_quiets_the_kernel();
	says_so_and_goes_on_when_the_console_level_cannot_be_set();
	fails_the_boot_when_the_temp_folder_cannot_be_made();
	fails_the_boot_when_shutdown_cannot_be_set_up();
	starts_a_shell_on_each_console_but_tty1_in_order();
	starts_no_shell_on_tty1_while_the_display_runs();
	starts_a_shell_on_each_of_eight_consoles();
	gives_up_a_console_on_a_start_failure_and_keeps_the_other();
	gives_up_a_console_whose_device_cannot_be_named();
	fails_the_boot_when_there_is_no_console();
	fails_the_boot_when_every_start_fails();
	goes_on_waiting_after_a_failed_wait();
	restarts_a_shell_no_sooner_than_a_second_after_its_start();
	restarts_a_shell_at_once_when_it_ran_for_a_second();
	changes_nothing_for_a_reaped_stranger();
	reaps_every_child_that_ended_on_one_event();
	carries_out_each_shutdown_request_in_order();
	waits_three_seconds_for_the_others_then_kills();
	reaps_the_others_that_ended_and_stops_at_no_child_left();
	takes_a_second_request_without_acting_on_it();
	restarts_no_shell_that_ends_during_shutdown();
	idles_when_the_machine_does_not_stop();
	ignores_a_signal_that_is_no_shutdown_request();
	disables_ctrl_alt_del_before_it_starts_the_device_helper();
	says_so_and_carries_on_when_ctrl_alt_del_cannot_be_disabled();
	restarts_the_device_helper_with_no_sweep_a_second_after_its_start();
	restarts_the_process_helper_with_no_sweep_a_second_after_its_start();
	restarts_the_core_no_sooner_than_a_second_after_its_start();
	logs_a_display_process_that_a_signal_ended_and_restarts_it();
	falls_back_to_a_shell_on_tty1_after_three_quick_core_ends();
	falls_back_to_tty1_when_the_device_helper_cannot_be_started();
	falls_back_to_tty1_when_the_process_helper_cannot_be_started();
	starts_no_display_process_that_ends_during_shutdown();
	return check_status();
}
