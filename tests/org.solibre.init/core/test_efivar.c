/* Covers: filesystem-hierarchy R23 */
#include <errno.h>

#include "../check.h"
#include "../../../src/org.solibre.init/core/efivar.h"

#define HEADER 7, 0, 0, 0

static void decodes_ascii_after_the_attribute_header(void)
{
	const unsigned char raw[] = { HEADER, 'd', 0, 'e', 0, 'v', 0, 0, 0 };
	char out[16];

	CHECK(efivar_utf8(raw, sizeof(raw), out, sizeof(out)) == 0);
	CHECK_STR(out, "dev");
}

static void stops_at_the_first_nul(void)
{
	const unsigned char raw[] = { HEADER, 'a', 0, 0, 0, 'b', 0 };
	char out[16];

	CHECK(efivar_utf8(raw, sizeof(raw), out, sizeof(out)) == 0);
	CHECK_STR(out, "a");
}

static void decodes_until_the_end_when_there_is_no_nul(void)
{
	const unsigned char raw[] = { HEADER, 'a', 0, 'b', 0 };
	char out[16];

	CHECK(efivar_utf8(raw, sizeof(raw), out, sizeof(out)) == 0);
	CHECK_STR(out, "ab");
}

static void decodes_two_and_three_byte_characters(void)
{
	const unsigned char raw[] = { HEADER, 0xE9, 0x00, 0xAC, 0x20, 0, 0 };
	char out[16];

	CHECK(efivar_utf8(raw, sizeof(raw), out, sizeof(out)) == 0);
	CHECK_STR(out, "\xC3\xA9\xE2\x82\xAC");
}

static void decodes_a_surrogate_pair_as_four_bytes(void)
{
	const unsigned char raw[] = { HEADER, 0x3D, 0xD8, 0x00, 0xDE };
	char out[16];

	CHECK(efivar_utf8(raw, sizeof(raw), out, sizeof(out)) == 0);
	CHECK_STR(out, "\xF0\x9F\x98\x80");
}

static void rejects_a_lone_low_surrogate(void)
{
	const unsigned char raw[] = { HEADER, 0x00, 0xDC, 0, 0 };
	char out[16];

	CHECK(efivar_utf8(raw, sizeof(raw), out, sizeof(out)) == -EILSEQ);
}

static void rejects_a_high_surrogate_without_a_low_one(void)
{
	const unsigned char followed[] = { HEADER, 0x3D, 0xD8, 'a', 0 };
	const unsigned char at_end[] = { HEADER, 0x3D, 0xD8 };
	char out[16];

	CHECK(efivar_utf8(followed, sizeof(followed), out, sizeof(out)) ==
	      -EILSEQ);
	CHECK(efivar_utf8(at_end, sizeof(at_end), out, sizeof(out)) ==
	      -EILSEQ);
}

static void rejects_a_high_surrogate_followed_by_a_unit_past_the_low_range(void)
{
	const unsigned char raw[] = { HEADER, 0x3D, 0xD8, 0x00, 0xE0, 0, 0 };
	char out[16];

	CHECK(efivar_utf8(raw, sizeof(raw), out, sizeof(out)) == -EILSEQ);
}

static void accepts_the_units_either_side_of_the_surrogate_range(void)
{
	const unsigned char below[] = { HEADER, 0xFF, 0xD7, 0, 0 };
	const unsigned char above[] = { HEADER, 0x00, 0xE0, 0, 0 };
	char out[16];

	CHECK(efivar_utf8(below, sizeof(below), out, sizeof(out)) == 0);
	CHECK(efivar_utf8(above, sizeof(above), out, sizeof(out)) == 0);
}

static void rejects_a_file_shorter_than_the_header(void)
{
	const unsigned char raw[] = { 7, 0 };
	char out[16];

	CHECK(efivar_utf8(raw, sizeof(raw), out, sizeof(out)) == -EINVAL);
}

static void ignores_a_trailing_odd_byte(void)
{
	const unsigned char raw[] = { HEADER, 'a', 0, 'b' };
	char out[16];

	CHECK(efivar_utf8(raw, sizeof(raw), out, sizeof(out)) == 0);
	CHECK_STR(out, "a");
}

static void reports_a_result_that_does_not_fit(void)
{
	const unsigned char raw[] = { HEADER, 'd', 0, 'e', 0, 'v', 0, 0, 0 };
	const unsigned char wide[] = { HEADER, 0x3D, 0xD8, 0x00, 0xDE };
	char out[4];

	CHECK(efivar_utf8(raw, sizeof(raw), out, sizeof(out)) == 0);
	CHECK(efivar_utf8(raw, sizeof(raw), out, sizeof(out) - 1) ==
	      -ENAMETOOLONG);
	CHECK(efivar_utf8(wide, sizeof(wide), out, sizeof(out)) ==
	      -ENAMETOOLONG);
	CHECK(efivar_utf8(raw, sizeof(raw), out, 0) == -EINVAL);
}

int main(void)
{
	decodes_ascii_after_the_attribute_header();
	stops_at_the_first_nul();
	decodes_until_the_end_when_there_is_no_nul();
	decodes_two_and_three_byte_characters();
	decodes_a_surrogate_pair_as_four_bytes();
	rejects_a_lone_low_surrogate();
	rejects_a_high_surrogate_without_a_low_one();
	rejects_a_high_surrogate_followed_by_a_unit_past_the_low_range();
	accepts_the_units_either_side_of_the_surrogate_range();
	rejects_a_file_shorter_than_the_header();
	ignores_a_trailing_odd_byte();
	reports_a_result_that_does_not_fit();
	return check_status();
}
