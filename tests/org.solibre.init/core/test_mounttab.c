/* Covers: filesystem-hierarchy R30 */
/* Covers: test-scaffolding R27 */
#include <errno.h>
#include <string.h>

#include "../../support/check.h"
#include "../../../src/org.solibre.init/core/mounttab.h"

static void takes_the_mount_point_the_type_and_a_read_only_option(void)
{
	char line[] = "none /system/current erofs ro,relatime 0 0\n";
	struct mount_entry e;

	CHECK(!mounttab_parse(line, &e));
	CHECK_STR(e.point, "/system/current");
	CHECK_STR(e.type, "erofs");
	CHECK(e.read_only);
}

static void reads_rw_from_the_first_option(void)
{
	char line[] = "vda2 / btrfs rw,ro,relatime 0 0";
	struct mount_entry e;

	CHECK(!mounttab_parse(line, &e));
	CHECK_STR(e.type, "btrfs");
	CHECK(!e.read_only);
}

static void takes_a_lone_option(void)
{
	char line[] = "none /a vfat ro 0 0";
	struct mount_entry e;

	CHECK(!mounttab_parse(line, &e));
	CHECK(e.read_only);
}

static void decodes_octal_escapes_in_the_mount_point(void)
{
	char line[] = "none /a\\040b\\134c tmpfs rw 0 0";
	struct mount_entry e;

	CHECK(!mounttab_parse(line, &e));
	CHECK_STR(e.point, "/a b\\c");
}

static void keeps_an_incomplete_escape_as_written(void)
{
	char line[] = "none /a\\04 tmpfs rw 0 0";
	struct mount_entry e;

	CHECK(!mounttab_parse(line, &e));
	CHECK_STR(e.point, "/a\\04");
}

static void keeps_every_kind_of_broken_escape_as_written(void)
{
	/* Each string breaks the escape at a different character. */
	const char *points[] = { "/a\\x12", "/a\\1x2", "/a\\12x", "/a\\/12",
				 "/a\\812", "/a\\0",   "/a\\" };

	for (size_t i = 0; i < sizeof(points) / sizeof(points[0]); i++) {
		char line[64];
		struct mount_entry e;

		snprintf(line, sizeof(line), "none %s tmpfs rw 0 0", points[i]);
		CHECK(!mounttab_parse(line, &e));
		CHECK_STR(e.point, points[i]);
	}
}

static void decodes_the_highest_octal_digits(void)
{
	char line[] = "none /a\\077 tmpfs rw 0 0";
	struct mount_entry e;

	CHECK(!mounttab_parse(line, &e));
	CHECK_STR(e.point, "/a?");
}

static void rejects_a_line_with_too_few_fields(void)
{
	char line[] = "bad";
	char no_options[] = "none /a tmpfs";
	struct mount_entry e;

	CHECK(mounttab_parse(line, &e) == -EINVAL);
	CHECK(mounttab_parse(no_options, &e) == -EINVAL);
}

static void rejects_a_mount_point_or_type_that_does_not_fit(void)
{
	char point[400] = "none /";
	char type[100] = "none /a ";
	struct mount_entry e;

	for (size_t i = strlen(point); i < sizeof(point) - 16; i++)
		point[i] = 'p';
	strcat(point, " tmpfs rw 0 0");
	CHECK(mounttab_parse(point, &e) == -EINVAL);

	for (size_t i = strlen(type); i < 60; i++)
		type[i] = 't';
	strcat(type, " rw 0 0");
	CHECK(mounttab_parse(type, &e) == -EINVAL);
}

/* Parses "none /ppp ttt rw 0 0", the point and the type that long. */
static int parse_fields(size_t point_len, size_t type_len,
			struct mount_entry *e)
{
	char line[MOUNTTAB_POINT_BYTES + MOUNTTAB_TYPE_BYTES + 32];
	size_t n = 0;

	memcpy(line, "none /", 6);
	n += 6;
	memset(line + n, 'p', point_len - 1);
	n += point_len - 1;
	line[n++] = ' ';
	memset(line + n, 't', type_len);
	n += type_len;
	strcpy(line + n, " rw 0 0");
	return mounttab_parse(line, e);
}

static void fits_the_longest_mount_point_and_type_and_no_more(void)
{
	struct mount_entry e;

	CHECK(!parse_fields(MOUNTTAB_POINT_BYTES - 1, MOUNTTAB_TYPE_BYTES - 1,
			    &e));
	CHECK(strlen(e.point) == MOUNTTAB_POINT_BYTES - 1);
	CHECK(strlen(e.type) == MOUNTTAB_TYPE_BYTES - 1);
	CHECK(parse_fields(MOUNTTAB_POINT_BYTES, 1, &e) == -EINVAL);
	CHECK(parse_fields(1, MOUNTTAB_TYPE_BYTES, &e) == -EINVAL);
}

int main(void)
{
	takes_the_mount_point_the_type_and_a_read_only_option();
	reads_rw_from_the_first_option();
	takes_a_lone_option();
	decodes_octal_escapes_in_the_mount_point();
	keeps_an_incomplete_escape_as_written();
	keeps_every_kind_of_broken_escape_as_written();
	decodes_the_highest_octal_digits();
	rejects_a_line_with_too_few_fields();
	rejects_a_mount_point_or_type_that_does_not_fit();
	fits_the_longest_mount_point_and_type_and_no_more();
	return check_status();
}
