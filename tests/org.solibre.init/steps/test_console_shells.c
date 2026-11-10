/* Covers: console-shell R25, R35 */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>

#include <solibre/paths.h>

#include "../../../src/org.solibre.init/steps/console-shells.h"
#include "../check.h"
#include "../fakes/fakes.h"

#define TEMP_DIR SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE "/" SOLIBRE_BASH_BUNDLE

static struct pid1 pid1;

static void fresh(void)
{
	fake_reset();
	memset(&pid1, 0, sizeof(pid1));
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

int main(void)
{
	makes_the_temp_folder_then_sets_up_shutdown_handling();
	fails_the_boot_when_the_temp_folder_cannot_be_made();
	fails_the_boot_when_shutdown_cannot_be_set_up();
	return check_status();
}
