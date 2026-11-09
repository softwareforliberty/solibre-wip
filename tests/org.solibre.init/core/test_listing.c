/* Covers: filesystem-hierarchy R29 */
#include <errno.h>

#include "../check.h"
#include "../../../src/org.solibre.init/core/listing.h"

static void lists_the_names_sorted_by_byte_value(void)
{
	const char *names[] = { "z", "b", "B", "a" };
	char out[64];

	CHECK(listing_line(out, sizeof(out), "/x", names, 4) == 0);
	CHECK_STR(out, "/x contains: B a b z");
}

static void leaves_out_the_dot_entries(void)
{
	const char *names[] = { ".", "b", "..", "a", ".hidden" };
	char out[64];

	CHECK(listing_line(out, sizeof(out), "/x", names, 5) == 0);
	CHECK_STR(out, "/x contains: .hidden a b");
}

static void sorts_bytes_above_ascii_after_ascii(void)
{
	const char *names[] = { "\xC3\xA9", "z" };
	char out[64];

	CHECK(listing_line(out, sizeof(out), "/x", names, 2) == 0);
	CHECK_STR(out, "/x contains: z \xC3\xA9");
}

static void lists_an_empty_directory_with_no_names(void)
{
	const char *names[] = { "." };
	char out[64];

	CHECK(listing_line(out, sizeof(out), "/x", names, 1) == 0);
	CHECK_STR(out, "/x contains:");
}

static void fits_exactly_when_the_nul_has_room(void)
{
	const char *names[] = { "b", "a" };
	char out[17];

	CHECK(listing_line(out, sizeof(out), "/x", names, 2) == 0);
	CHECK_STR(out, "/x contains: a b");
	CHECK(listing_line(out, sizeof(out) - 1, "/x", names, 2) ==
	      -ENAMETOOLONG);
}

static void reports_a_directory_name_that_does_not_fit(void)
{
	const char *names[] = { "a" };
	char out[8];

	CHECK(listing_line(out, sizeof(out), "/x", names, 1) == -ENAMETOOLONG);
}

int main(void)
{
	lists_the_names_sorted_by_byte_value();
	leaves_out_the_dot_entries();
	sorts_bytes_above_ascii_after_ascii();
	lists_an_empty_directory_with_no_names();
	fits_exactly_when_the_nul_has_room();
	reports_a_directory_name_that_does_not_fit();
	return check_status();
}
