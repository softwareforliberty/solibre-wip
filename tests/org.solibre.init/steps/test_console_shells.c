/* Covers: console-shell R25, R28, R29, R30, R31, R32, R34, R35 */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>

#include <solibre/paths.h>

#include "../../../src/org.solibre.init/steps/console-shells.h"
#include "../check.h"
#include "../fakes/fakes.h"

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
	" HISTFILE= / 022\n"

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
	console_shells_supervise(&pid1);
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

static void makes_the_temp_folder_then_sets_up_shutdown_handling(void)
{
	fresh();

	CHECK(!fake_boot_fails(prepare, NULL));
	/* The shutdown table's signals, in its order: poweroff, reboot, halt. */
	CHECK_STR(fake.events, "mkdir " TEMP_DIR " 0700\n"
			       "events-setup 12 15 10\n");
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
}

static void starts_a_shell_on_each_console_in_order(void)
{
	fresh_serial_and_vt();

	CHECK(fake_boot_fails(supervise, NULL));
	/* tty0 is the VT tty1; the serial console is a terminal of 'vt100'. */
	CHECK_STR(fake.events, SPAWN("ttyS0", "vt100") SPAWN(
				       "tty1", "linux") "wait -1\nidle\n");
	CHECK_STR(fake.said, "");
	CHECK_STR(fake.message, "");
}

static void starts_a_shell_on_each_of_eight_consoles(void)
{
	const char *const names[] = { "a", "b", "c", "d", "e", "f", "g", "h" };

	fresh_with(names, 8);

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.events,
		  SPAWN("a", "vt100") SPAWN("b", "vt100") SPAWN("c", "vt100")
			  SPAWN("d", "vt100") SPAWN("e", "vt100")
				  SPAWN("f", "vt100") SPAWN("g", "vt100") SPAWN(
					  "h", "vt100") "wait -1\nidle\n");
}

static void gives_up_a_console_on_a_start_failure_and_keeps_the_other(void)
{
	fresh_serial_and_vt();
	fake.spawn_err[0] = -ENOENT;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.said, "cannot start a shell on ttyS0: "
			     "No such file or directory\n");
	CHECK_STR(fake.events,
		  SPAWN("ttyS0", "vt100") "say cannot start a shell on ttyS0: "
					  "No such file or directory\n" SPAWN(
						  "tty1",
						  "linux") "wait -1\nidle\n");
}

static void gives_up_a_console_whose_device_cannot_be_named(void)
{
	fresh_serial_and_vt();
	fake.device_err = -ENAMETOOLONG;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.said, "cannot start a shell on ttyS0: "
			     "File name too long\n"
			     "cannot start a shell on tty1: "
			     "File name too long\n");
	CHECK_STR(fake.message, NO_SHELL);
	CHECK(fake.spawns == 0);
}

/* R30 and R34: the boot failure, and nothing waited for or reaped after. */
static void fails_the_boot_when_there_is_no_console(void)
{
	fresh_with(NULL, 0);

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.message, NO_SHELL);
	CHECK_STR(fake.events, "");
}

static void fails_the_boot_when_every_start_fails(void)
{
	fresh_serial_and_vt();
	fake.spawn_err[0] = -EIO;
	fake.spawn_err[1] = -EIO;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.said,
		  "cannot start a shell on ttyS0: Input/output error\n"
		  "cannot start a shell on tty1: Input/output error\n");
	CHECK_STR(fake.message, NO_SHELL);
	CHECK_STR(
		fake.events,
		SPAWN("ttyS0", "vt100") "say cannot start a shell on ttyS0: Input/output error\n" SPAWN(
			"tty1",
			"linux") "say cannot start a shell on tty1: Input/output error\n");
}

static void goes_on_waiting_after_a_failed_wait(void)
{
	fresh_serial();
	fake.wait_err = -EINVAL;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.events,
		  SPAWN("ttyS0", "vt100") "wait -1\nwait -1\nidle\n");
}

static void restarts_a_shell_no_sooner_than_a_second_after_its_start(void)
{
	fresh_serial();
	at(0, 400, EVENT_CHILD, 0);
	fake.reaped[0] = FAKE_FIRST_PID;
	fake.reaped_len = 1;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.events,
		  SPAWN("ttyS0",
			"vt100") "wait -1\n"
				 "reap 100\nreap none\nwait 600\n" SPAWN(
					 "ttyS0", "vt100") "wait -1\nidle\n");
	CHECK_STR(fake.said, "");
	CHECK(fake.now_ms == 1000);
}

static void restarts_a_shell_at_once_when_it_ran_for_a_second(void)
{
	fresh_serial();
	at(0, 1500, EVENT_CHILD, 0);
	fake.reaped[0] = FAKE_FIRST_PID;
	fake.reaped_len = 1;

	CHECK(fake_boot_fails(supervise, NULL));
	CHECK_STR(fake.events,
		  SPAWN("ttyS0", "vt100") "wait -1\n"
					  "reap 100\nreap none\n" SPAWN(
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
	CHECK_STR(
		fake.events,
		SPAWN("ttyS0", "vt100") "wait -1\n"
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
		SPAWN("ttyS0",
		      "vt100") "wait -1\n"
			       "reap 555\nreap 556\nreap none\nwait -1\nidle\n");
}

int main(void)
{
	makes_the_temp_folder_then_sets_up_shutdown_handling();
	fails_the_boot_when_the_temp_folder_cannot_be_made();
	fails_the_boot_when_shutdown_cannot_be_set_up();
	starts_a_shell_on_each_console_in_order();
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
	return check_status();
}
