/* Covers: filesystem-hierarchy R22, R29, R30, R31, R32; console-shell R35 */
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include <solibre/paths.h>

#include "../../../src/org.solibre.init/steps/edition-init-steps.h"
#include "../../support/check.h"
#include "../fakes/fakes.h"

#define CMDLINE_FILE SOLIBRE_PATH_VIRTUAL_PROCESSES "/cmdline"
#define MOUNTS_FILE SOLIBRE_PATH_VIRTUAL_PROCESSES "/self/mounts"
#define ROOT SOLIBRE_PATH_ROOT
#define LIBRARY SOLIBRE_PATH_LIBRARY
#define RUNTIME SOLIBRE_PATH_VIRTUAL_RUNTIME

static struct session session;
static void (*current)(struct session *);

/* The slot of the mount table among the fake files. */
#define MOUNT_TABLE 1

static void call_step(void *unused)
{
	(void)unused;
	current(&session);
}

/* A booted edition: dev, a mount table, and three folders to list. */
static void fresh(void)
{
	fake_reset();
	memset(&session, 0, sizeof(session));
	snprintf(session.edition, sizeof(session.edition), "dev");
	fake.files[0] = (struct fake_file){
		CMDLINE_FILE, "console=ttyS0 solibre.edition=dev\n", 0, { NULL }
	};
	fake.files[MOUNT_TABLE] = (struct fake_file){
		MOUNTS_FILE,
		"vda2 / btrfs rw,relatime 0 0\n"
		"/dev/loop0 /system/current erofs ro,relatime 0 0\n",
		0,
		{ NULL }
	};
	fake.files[2] = (struct fake_file){ ROOT,
					    NULL,
					    0,
					    { ".", "..", "virtual", "library",
					      "applications" } };
	fake.files[3] = (struct fake_file){ LIBRARY, NULL, 0, { "logs" } };
	fake.files[4] =
		(struct fake_file){ RUNTIME, NULL, 0, { "users", "machine" } };
}

static bool passes(void (*step)(struct session *))
{
	current = step;
	return !fake_boot_fails(call_step, NULL);
}

static bool fails(void (*step)(struct session *))
{
	current = step;
	return fake_boot_fails(call_step, NULL);
}

/* fresh(), but the edition id is empty, so the first step reads it. */
static void fresh_run(void)
{
	fresh();
	session.edition[0] = '\0';
}

static void run_session(void *unused)
{
	(void)unused;
	session_run(&session);
}

static void reads_the_edition_id(void)
{
	fresh();

	CHECK(passes(session_read_edition));
	CHECK_STR(session.edition, "dev");
}

static void fails_without_an_edition_on_the_command_line(void)
{
	fresh();
	fake.files[0].content = "quiet\n";

	CHECK(fails(session_read_edition));
	CHECK_STR(fake.message,
		  "no solibre.edition= on the kernel command line");
}

static void lists_the_three_folders_in_order_with_names_sorted(void)
{
	fresh();

	CHECK(passes(session_list_folders));
	CHECK_STR(fake.said, ROOT
		  " contains: applications library virtual\n" LIBRARY
		  " contains: logs\n" RUNTIME " contains: machine users\n");
}

static void fails_when_a_folder_cannot_be_read(void)
{
	fresh();
	fake.files[3].err = -EACCES;

	CHECK(fails(session_list_folders));
	CHECK_STR(fake.message, "cannot read " LIBRARY ": Permission denied");
	CHECK_STR(fake.said, ROOT " contains: applications library virtual\n");
}

static void fails_when_a_folder_has_too_many_entries(void)
{
	fresh();
	fake.files[2].err = -E2BIG;

	CHECK(fails(session_list_folders));
	CHECK_STR(fake.message, "cannot read " ROOT ": Argument list too long");
}

static void fails_when_the_listing_line_does_not_fit(void)
{
	fresh();
	for (size_t i = 0; i < FAKE_NAMES; i++)
		fake.files[4].names[i] = "a-name-of-some-length";

	CHECK(fails(session_list_folders));
	CHECK_STR(fake.message, "cannot read " RUNTIME ": File name too long");
}

static void prints_a_line_for_each_mount_in_table_order(void)
{
	fresh();

	CHECK(passes(session_list_mounts));
	CHECK_STR(fake.said, "mount / btrfs rw\n"
			     "mount /system/current erofs ro\n");
}

static void prints_the_last_line_without_a_newline(void)
{
	fresh();
	fake.files[MOUNT_TABLE].content = "none /virtual/runtime tmpfs rw 0 0";

	CHECK(passes(session_list_mounts));
	CHECK_STR(fake.said, "mount /virtual/runtime tmpfs rw\n");
}

static void prints_nothing_for_an_empty_table(void)
{
	fresh();
	fake.files[MOUNT_TABLE].content = "";

	CHECK(passes(session_list_mounts));
	CHECK_STR(fake.said, "");
}

static void fails_when_the_mount_table_cannot_be_read(void)
{
	fresh();
	fake.files[MOUNT_TABLE].content = NULL;
	fake.files[MOUNT_TABLE].err = -EIO;

	CHECK(fails(session_list_mounts));
	CHECK_STR(fake.message,
		  "cannot read " MOUNTS_FILE ": Input/output error");
}

static void fails_when_the_mount_table_is_too_big(void)
{
	fresh();
	fake.files[MOUNT_TABLE].content = NULL;
	fake.files[MOUNT_TABLE].err = -EFBIG;

	CHECK(fails(session_list_mounts));
	CHECK_STR(fake.message, "cannot read " MOUNTS_FILE ": File too large");
}

static void fails_on_a_line_that_is_not_a_mount_entry(void)
{
	fresh();
	fake.files[MOUNT_TABLE].content = "vda2 / btrfs rw 0 0\ngarbage\n";

	CHECK(fails(session_list_mounts));
	CHECK_STR(fake.message,
		  "cannot read " MOUNTS_FILE ": Invalid argument");
	CHECK_STR(fake.said, "mount / btrfs rw\n");
}

#define SYSTEM_CURRENT SOLIBRE_PATH_SYSTEM_CURRENT

static void reports_a_refused_write_to_the_read_only_edition(void)
{
	fresh();
	fake.probe_err = -EROFS;

	CHECK(passes(session_probe_write));
	CHECK_STR(fake.said, "write to " SYSTEM_CURRENT " refused: "
			     "Read-only file system\n");
}

static void fails_when_the_edition_is_writable(void)
{
	fresh();
	fake.probe_err = 0;

	CHECK(fails(session_probe_write));
	CHECK_STR(fake.message, SYSTEM_CURRENT " is writable");
}

static void fails_on_any_other_write_error(void)
{
	fresh();
	fake.probe_err = -EIO;

	CHECK(fails(session_probe_write));
	CHECK_STR(fake.message,
		  "write to " SYSTEM_CURRENT " failed: Input/output error");
}

static void prints_the_banner_with_the_kernel_release_and_machine(void)
{
	fresh();

	CHECK(passes(session_banner));
	CHECK_STR(fake.said, "booted Solibre dev on Linux 7.3.3 x86_64\n");
}

static void fails_when_the_kernel_version_cannot_be_read(void)
{
	fresh();
	fake.uname_err = -EFAULT;

	CHECK(fails(session_banner));
	CHECK_STR(fake.message, "cannot read the kernel version: Bad address");
}

/* The events up to and including the folder listings. */
#define LISTING_EVENTS                                          \
	"read " CMDLINE_FILE "\n"                               \
	"list " ROOT "\n"                                       \
	"say " ROOT " contains: applications library virtual\n" \
	"list " LIBRARY "\n"                                    \
	"say " LIBRARY " contains: logs\n"                      \
	"list " RUNTIME "\n"                                    \
	"say " RUNTIME " contains: machine users\n"

/* The events of every step up to and including the banner. */
#define STEP_EVENTS                                                \
	LISTING_EVENTS "read " MOUNTS_FILE "\n"                    \
		       "say mount / btrfs rw\n"                    \
		       "say mount /system/current erofs ro\n"      \
		       "say write to " SYSTEM_CURRENT " refused: " \
		       "Read-only file system\n"                   \
		       "say booted Solibre dev on Linux 7.3.3 x86_64\n"

/*
 * The events that start the console shells: the folder, the handling, then
 * the display's Ctrl-Alt-Del call, then the config server's roots given
 * (display-core R59, config-server R54).
 */
#define SHELL_START_EVENTS                                                    \
	"mkdir " SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE "/" SOLIBRE_BASH_BUNDLE \
	" 0700\nevents-setup 12 15 10\nconsole-level 4\ndisable-cad\ngive "

static bool starts_with(const char *text, const char *prefix)
{
	return !strncmp(text, prefix, strlen(prefix));
}

static bool ends_with(const char *text, const char *suffix)
{
	size_t len = strlen(text);
	size_t tail = strlen(suffix);

	return len >= tail && !strcmp(text + len - tail, suffix);
}

static void says_powering_off_before_finishing_when_asked(void)
{
	fresh();
	session.pid1.poweroff = true;

	CHECK(fails(session_finish));
	CHECK_STR(fake.said, "powering off\n");
	CHECK(fake.finished == 1);
}

/* Covers: console-shell R25 */
static void starts_the_console_shells_when_not_asked_to_power_off(void)
{
	fresh();
	snprintf(session.pid1.con.names[0], sizeof(session.pid1.con.names[0]),
		 "ttyS0");
	session.pid1.con.named = 1;

	CHECK(fails(session_finish));
	CHECK_STR(fake.said, "");
	CHECK(fake.finished == 0);
	CHECK(starts_with(fake.events, SHELL_START_EVENTS));
	CHECK(ends_with(fake.events, "wait -1\nidle\n"));
}

/* Covers: console-shell R26, R42; desktop R3 */
static void starts_no_shell_and_makes_no_folder_when_powering_off(void)
{
	fresh();
	session.pid1.poweroff = true;

	CHECK(fails(session_finish));
	CHECK_STR(fake.said, "powering off\n");
	CHECK(fake.finished == 1);
	CHECK(strstr(fake.events, "mkdir ") == NULL);
	CHECK(strstr(fake.events, "ensure-folder") == NULL);
	CHECK(strstr(fake.events, "events-setup") == NULL);
	CHECK(strstr(fake.events, "console-level") == NULL);
	CHECK(strstr(fake.events, "spawn ") == NULL);
}

/* Covers: test-scaffolding R3, R5 */
static void runs_the_steps_in_order_and_powers_off(void)
{
	fresh_run();
	fake.probe_err = -EROFS;
	session.pid1.poweroff = true;

	CHECK(fake_boot_fails(run_session, NULL));
	CHECK_STR(fake.events, STEP_EVENTS "say powering off\n");
	CHECK_STR(fake.message, "");
	CHECK(fake.finished == 1);
	CHECK(!fake.events_full);
}

/* Covers: console-shell R25 */
static void runs_the_steps_in_order_then_starts_the_console_shells(void)
{
	fresh_run();
	fake.probe_err = -EROFS;
	snprintf(session.pid1.con.names[0], sizeof(session.pid1.con.names[0]),
		 "ttyS0");
	session.pid1.con.named = 1;

	CHECK(fake_boot_fails(run_session, NULL));
	CHECK(starts_with(fake.events, STEP_EVENTS SHELL_START_EVENTS));
	CHECK(ends_with(fake.events, "wait -1\nidle\n"));
	CHECK_STR(fake.message, "");
	CHECK(fake.finished == 0);
}

/* Covers: test-scaffolding R4, R5 */
static void stops_at_the_mount_table_when_it_cannot_be_read(void)
{
	fresh_run();
	fake.files[MOUNT_TABLE].content = NULL;
	fake.files[MOUNT_TABLE].err = -EIO;

	CHECK(fake_boot_fails(run_session, NULL));
	CHECK_STR(fake.events, LISTING_EVENTS "read " MOUNTS_FILE "\n");
	CHECK_STR(fake.message,
		  "cannot read " MOUNTS_FILE ": Input/output error");
	CHECK(fake.finished == 0);
	CHECK(!fake.events_full);
}

/* Covers: console-shell R35 */
static void starts_no_shell_and_sets_up_no_shutdown_after_a_boot_failure(void)
{
	fresh_run();
	fake.probe_err = 0; // the edition is writable: the probe step fails

	CHECK(fake_boot_fails(run_session, NULL));
	CHECK_STR(fake.message, "/system/current is writable");
	CHECK(strstr(fake.events, "events-setup") == NULL);
	CHECK(strstr(fake.events, "spawn ") == NULL);
	CHECK(strstr(fake.events, "mkdir ") == NULL);
}

int main(void)
{
	reads_the_edition_id();
	fails_without_an_edition_on_the_command_line();
	lists_the_three_folders_in_order_with_names_sorted();
	fails_when_a_folder_cannot_be_read();
	fails_when_a_folder_has_too_many_entries();
	fails_when_the_listing_line_does_not_fit();
	prints_a_line_for_each_mount_in_table_order();
	prints_the_last_line_without_a_newline();
	prints_nothing_for_an_empty_table();
	fails_when_the_mount_table_cannot_be_read();
	fails_when_the_mount_table_is_too_big();
	fails_on_a_line_that_is_not_a_mount_entry();
	reports_a_refused_write_to_the_read_only_edition();
	fails_when_the_edition_is_writable();
	fails_on_any_other_write_error();
	prints_the_banner_with_the_kernel_release_and_machine();
	fails_when_the_kernel_version_cannot_be_read();
	says_powering_off_before_finishing_when_asked();
	starts_the_console_shells_when_not_asked_to_power_off();
	starts_no_shell_and_makes_no_folder_when_powering_off();
	runs_the_steps_in_order_and_powers_off();
	runs_the_steps_in_order_then_starts_the_console_shells();
	stops_at_the_mount_table_when_it_cannot_be_read();
	starts_no_shell_and_sets_up_no_shutdown_after_a_boot_failure();
	return check_status();
}
