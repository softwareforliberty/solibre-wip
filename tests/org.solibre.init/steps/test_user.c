/* Covers: desktop R3 */
#include <errno.h>
#include <string.h>

#include "../../../src/org.solibre.init/steps/user.h"
#include "../../support/check.h"
#include "../fakes/fakes.h"
#include "../fakes/user_events.h"

#define HOME USER_HOME
#define ALL_FOLDERS USER_FOLDERS

static struct pid1 pid1;

static void fresh(void)
{
	fake_reset();
	memset(&pid1, 0, sizeof(pid1));
}

static void makes_the_home_folder_and_the_six_under_it_for_app(void)
{
	fresh();

	user_step_make_folders(&pid1, "edition-test");

	CHECK_STR(fake.events, ALL_FOLDERS);
	CHECK_STR(fake.said, "");
}

static void a_folder_that_is_there_is_given_again_not_made_anew(void)
{
	fresh();

	user_step_make_folders(&pid1, "edition-test");
	user_step_make_folders(&pid1, "edition-test");

	CHECK_STR(fake.events, ALL_FOLDERS ALL_FOLDERS);
}

static void says_a_symlink_in_the_path_and_goes_on(void)
{
	fresh();
	fake.fail_ensure_at = HOME "/documents";
	fake.ensure_err = -ELOOP;

	user_step_make_folders(&pid1, "edition-test");

	CHECK_STR(fake.calls, ALL_FOLDERS);
	CHECK_STR(fake.said, "init: cannot make " HOME "/documents for the "
			     "user: Too many levels of symbolic links\n");
}

static void says_a_path_that_is_no_folder_and_goes_on(void)
{
	fresh();
	fake.fail_ensure_at = HOME;
	fake.ensure_err = -ENOTDIR;

	user_step_make_folders(&pid1, "edition-test");

	CHECK_STR(fake.calls, ALL_FOLDERS);
	CHECK_STR(fake.said,
		  "init: cannot make " HOME " for the user: Not a directory\n");
}

int main(void)
{
	makes_the_home_folder_and_the_six_under_it_for_app();
	a_folder_that_is_there_is_given_again_not_made_anew();
	says_a_symlink_in_the_path_and_goes_on();
	says_a_path_that_is_no_folder_and_goes_on();
	return check_status();
}
