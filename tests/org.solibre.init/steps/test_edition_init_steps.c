/* Covers: filesystem-hierarchy R22, R29, R30, R32 */
#include <errno.h>
#include <stdio.h>

#include <solibre/paths.h>

#include "../../../src/org.solibre.init/steps/edition-init-steps.h"
#include "../check.h"
#include "../fakes/fakes.h"

#define CMDLINE_FILE SOLIBRE_PATH_VIRTUAL_PROCESSES "/cmdline"
#define MOUNTS_FILE SOLIBRE_PATH_VIRTUAL_PROCESSES "/self/mounts"
#define ROOT SOLIBRE_PATH_ROOT
#define LIBRARY SOLIBRE_PATH_LIBRARY
#define RUNTIME SOLIBRE_PATH_VIRTUAL_RUNTIME

static struct session session;
static void (*current)(struct session *);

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
	fake.files[0] = (struct fake_file){ CMDLINE_FILE,
		"console=ttyS0 solibre.edition=dev\n", 0, { NULL } };
	fake.files[1] = (struct fake_file){ MOUNTS_FILE,
		"vda2 / btrfs rw,relatime 0 0\n"
		"/dev/loop0 /system/current erofs ro,relatime 0 0\n",
		0, { NULL } };
	fake.files[2] = (struct fake_file){ ROOT, NULL, 0,
		{ ".", "..", "virtual", "library", "applications" } };
	fake.files[3] = (struct fake_file){ LIBRARY, NULL, 0, { "logs" } };
	fake.files[4] = (struct fake_file){ RUNTIME, NULL, 0,
		{ "users", "machine" } };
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
	CHECK_STR(fake.said,
		  ROOT " contains: applications library virtual\n"
		  LIBRARY " contains: logs\n"
		  RUNTIME " contains: machine users\n");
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
	fake.files[1].content = "none /virtual/runtime tmpfs rw 0 0";

	CHECK(passes(session_list_mounts));
	CHECK_STR(fake.said, "mount /virtual/runtime tmpfs rw\n");
}

static void prints_nothing_for_an_empty_table(void)
{
	fresh();
	fake.files[1].content = "";

	CHECK(passes(session_list_mounts));
	CHECK_STR(fake.said, "");
}

static void fails_when_the_mount_table_cannot_be_read(void)
{
	fresh();
	fake.files[1].content = NULL;
	fake.files[1].err = -EIO;

	CHECK(fails(session_list_mounts));
	CHECK_STR(fake.message,
		  "cannot read " MOUNTS_FILE ": Input/output error");
}

static void fails_when_the_mount_table_is_too_big(void)
{
	fresh();
	fake.files[1].content = NULL;
	fake.files[1].err = -EFBIG;

	CHECK(fails(session_list_mounts));
	CHECK_STR(fake.message, "cannot read " MOUNTS_FILE ": File too large");
}

static void fails_on_a_line_that_is_not_a_mount_entry(void)
{
	fresh();
	fake.files[1].content = "vda2 / btrfs rw 0 0\ngarbage\n";

	CHECK(fails(session_list_mounts));
	CHECK_STR(fake.message,
		  "cannot read " MOUNTS_FILE ": Invalid argument");
	CHECK_STR(fake.said, "mount / btrfs rw\n");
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
	return check_status();
}
