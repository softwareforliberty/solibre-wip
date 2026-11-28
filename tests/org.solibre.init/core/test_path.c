/* Covers: filesystem-hierarchy R32 */
/* Covers: test-scaffolding R27 */
/* Covers: desktop R3 */
#include <errno.h>

#include "../../support/check.h"
#include "../../../src/org.solibre.init/core/path.h"

static void join_puts_a_slash_between_the_parts(void)
{
	char out[16];

	CHECK(!path_join(out, sizeof(out), "/a", "b"));
	CHECK_STR(out, "/a/b");
}

static void join_adds_no_second_slash_after_the_root(void)
{
	char out[16];

	CHECK(!path_join(out, sizeof(out), "/", "b"));
	CHECK_STR(out, "/b");
}

static void join_fits_exactly_when_the_nul_has_room(void)
{
	char out[6];

	CHECK(!path_join(out, sizeof(out), "/ab", "c"));
	CHECK_STR(out, "/ab/c");
	CHECK(path_join(out, sizeof(out) - 1, "/ab", "c") == -ENAMETOOLONG);
}

static void join_reports_a_result_that_does_not_fit(void)
{
	char out[4];

	CHECK(path_join(out, sizeof(out), "/abc", "d") == -ENAMETOOLONG);
}

static void cat_appends_the_path_to_the_prefix(void)
{
	char out[16];

	CHECK(!path_cat(out, sizeof(out), "/volumes", "/x"));
	CHECK_STR(out, "/volumes/x");
}

static void cat_under_the_root_prefix_adds_nothing(void)
{
	char out[16];

	CHECK(!path_cat(out, sizeof(out), "/", "/x"));
	CHECK_STR(out, "/x");
}

static void cat_reports_a_result_that_does_not_fit(void)
{
	char out[8];

	CHECK(path_cat(out, sizeof(out), "/volumes", "/x") == -ENAMETOOLONG);
}

static void cat_of_two_empty_strings_is_empty(void)
{
	char out[4] = "xyz";

	CHECK(!path_cat(out, sizeof(out), "", ""));
	CHECK_STR(out, "");
}

static void format_puts_the_argument_where_the_format_has_it(void)
{
	char out[24];

	CHECK(!path_format(out, sizeof(out), "/users/%s/music", "user"));
	CHECK_STR(out, "/users/user/music");
}

static void format_fits_exactly_when_the_nul_has_room(void)
{
	char out[9];

	CHECK(!path_format(out, sizeof(out), "/u/%s", "abcde"));
	CHECK_STR(out, "/u/abcde");
	CHECK(path_format(out, sizeof(out) - 1, "/u/%s", "abcde") ==
	      -ENAMETOOLONG);
}

int main(void)
{
	join_puts_a_slash_between_the_parts();
	join_adds_no_second_slash_after_the_root();
	join_fits_exactly_when_the_nul_has_room();
	join_reports_a_result_that_does_not_fit();
	cat_appends_the_path_to_the_prefix();
	cat_under_the_root_prefix_adds_nothing();
	cat_reports_a_result_that_does_not_fit();
	cat_of_two_empty_strings_is_empty();
	format_puts_the_argument_where_the_format_has_it();
	format_fits_exactly_when_the_nul_has_room();
	return check_status();
}
