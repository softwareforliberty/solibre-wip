/* Covers: filesystem-hierarchy R22, R32 */
#include "../../support/check.h"
#include "../../../src/org.solibre.init/core/cmdline.h"

#define MAX_ID \
	"abcdefghijklmnopqrstuvwxyz0123456789abcdefghijklmnopqrstuvwxyz01"

static void takes_the_last_edition_word(void)
{
	char id[16];

	CHECK(cmdline_edition("a solibre.edition=x b solibre.edition=dev\n", id,
			      sizeof(id)) == CMDLINE_OK);
	CHECK_STR(id, "dev");
}

static void reports_a_command_line_without_an_edition(void)
{
	char id[16];

	CHECK(cmdline_edition("console=ttyS0 xsolibre.edition=dev", id,
			      sizeof(id)) == CMDLINE_NO_EDITION);
}

static void leaves_a_bad_value_in_id(void)
{
	char id[16];

	CHECK(cmdline_edition("solibre.edition=Bad", id, sizeof(id)) ==
	      CMDLINE_INVALID);
	CHECK_STR(id, "Bad");
}

static void cuts_a_bad_value_that_does_not_fit_the_buffer(void)
{
	char id[4];

	CHECK(cmdline_edition("solibre.edition=Badvalue", id, sizeof(id)) ==
	      CMDLINE_INVALID);
	CHECK_STR(id, "Bad");
}

static void rejects_an_empty_value(void)
{
	char id[16];

	CHECK(cmdline_edition("solibre.edition= quiet", id, sizeof(id)) ==
	      CMDLINE_INVALID);
	CHECK_STR(id, "");
}

static void accepts_labels_of_lowercase_letters_digits_and_hyphens(void)
{
	CHECK(cmdline_edition_id_valid("dev"));
	CHECK(cmdline_edition_id_valid("a-b-1"));
	CHECK(cmdline_edition_id_valid("7"));
}

static void rejects_a_leading_trailing_or_doubled_hyphen(void)
{
	CHECK(!cmdline_edition_id_valid("-a"));
	CHECK(!cmdline_edition_id_valid("a-"));
	CHECK(!cmdline_edition_id_valid("a--b"));
}

static void rejects_uppercase_and_other_characters(void)
{
	CHECK(!cmdline_edition_id_valid("Dev"));
	CHECK(!cmdline_edition_id_valid("a_b"));
	CHECK(!cmdline_edition_id_valid("a.b"));
	CHECK(!cmdline_edition_id_valid(""));
}

static void accepts_64_characters_and_rejects_65(void)
{
	CHECK(cmdline_edition_id_valid(MAX_ID));
	CHECK(!cmdline_edition_id_valid(MAX_ID "x"));
}

static void finds_poweroff_among_the_arguments(void)
{
	char *with[] = { "init", "quiet", "poweroff" };
	char *without[] = { "init", "poweroffs" };
	char *program_only[] = { "poweroff" };

	CHECK(cmdline_args_poweroff(3, with));
	CHECK(!cmdline_args_poweroff(2, without));
	CHECK(!cmdline_args_poweroff(1, program_only));
}

static void splits_words_on_tabs_and_newlines(void)
{
	char id[16];

	CHECK(cmdline_edition("quiet\tsolibre.edition=dev\nroot=x", id,
			      sizeof(id)) == CMDLINE_OK);
	CHECK_STR(id, "dev");
}

static void ignores_a_word_shorter_than_the_key(void)
{
	char id[16];

	CHECK(cmdline_edition("solibre.edition", id, sizeof(id)) ==
	      CMDLINE_NO_EDITION);
	CHECK(cmdline_edition("solibre.editioN=dev", id, sizeof(id)) ==
	      CMDLINE_NO_EDITION);
}

static void rejects_the_characters_just_outside_the_valid_ranges(void)
{
	const char *bad[] = { "a`", "a{", "a/", "a:", "a@", "a[" };

	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
		CHECK(!cmdline_edition_id_valid(bad[i]));
	CHECK(cmdline_edition_id_valid("a0"));
	CHECK(cmdline_edition_id_valid("z9"));
}

int main(void)
{
	takes_the_last_edition_word();
	reports_a_command_line_without_an_edition();
	leaves_a_bad_value_in_id();
	cuts_a_bad_value_that_does_not_fit_the_buffer();
	rejects_an_empty_value();
	accepts_labels_of_lowercase_letters_digits_and_hyphens();
	rejects_a_leading_trailing_or_doubled_hyphen();
	rejects_uppercase_and_other_characters();
	accepts_64_characters_and_rejects_65();
	finds_poweroff_among_the_arguments();
	splits_words_on_tabs_and_newlines();
	ignores_a_word_shorter_than_the_key();
	rejects_the_characters_just_outside_the_valid_ranges();
	return check_status();
}
