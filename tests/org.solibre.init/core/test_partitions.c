/* Covers: filesystem-hierarchy R24 */
#include <errno.h>

#include "../check.h"
#include "../../../src/org.solibre.init/core/partitions.h"

static const struct part DISK[] = {
	{ "vda1", "solibre-boot" },
	{ "vda2", "solibre-main" },
	{ "vdb2", "solibre-main" },
};

static void finds_the_one_partition_with_the_name(void)
{
	size_t index = 9;

	CHECK(partitions_find(DISK, 2, "solibre-main", &index) == PART_FOUND);
	CHECK(index == 1);
}

static void reports_a_missing_partition(void)
{
	size_t index = 9;

	CHECK(partitions_find(DISK, 2, "other", &index) == PART_MISSING);
	CHECK(partitions_find(DISK, 0, "solibre-main", &index) == PART_MISSING);
}

static void reports_a_name_that_matches_more_than_once(void)
{
	size_t index = 9;

	CHECK(partitions_find(DISK, 3, "solibre-main", &index) ==
	      PART_DUPLICATE);
}

static void lists_the_devices_with_the_name(void)
{
	char out[32];

	CHECK(partitions_list(DISK, 3, "solibre-main", out, sizeof(out)) == 0);
	CHECK_STR(out, "vda2, vdb2");
}

static void lists_nothing_for_an_unknown_name(void)
{
	char out[32];

	CHECK(partitions_list(DISK, 3, "other", out, sizeof(out)) == 0);
	CHECK_STR(out, "");
}

static void list_fits_exactly_when_the_nul_has_room(void)
{
	char out[11];

	CHECK(partitions_list(DISK, 3, "solibre-main", out, sizeof(out)) == 0);
	CHECK(partitions_list(DISK, 3, "solibre-main", out, sizeof(out) - 1) ==
	      -ENAMETOOLONG);
	CHECK(partitions_list(DISK, 3, "solibre-main", out, 0) ==
	      -ENAMETOOLONG);
}

static void parses_the_device_and_the_partition_name(void)
{
	struct part p;

	CHECK(partitions_parse_uevent(
		      "MAJOR=253\nDEVNAME=vda2\nPARTNAME=my main\nMINOR=2\n",
		      &p) == 0);
	CHECK_STR(p.dev, "vda2");
	CHECK_STR(p.name, "my main");
}

static void parses_a_last_line_without_a_newline(void)
{
	struct part p;

	CHECK(partitions_parse_uevent("DEVNAME=vda1\nPARTNAME=solibre-boot",
				      &p) == 0);
	CHECK_STR(p.name, "solibre-boot");
}

static void skips_a_device_without_a_partition_name_or_device_name(void)
{
	struct part p;

	CHECK(partitions_parse_uevent("DEVNAME=vda\n", &p) == -ENOENT);
	CHECK(partitions_parse_uevent("PARTNAME=x\n", &p) == -ENOENT);
	CHECK(partitions_parse_uevent("", &p) == -ENOENT);
}

static void matches_a_key_only_at_the_start_of_a_line(void)
{
	struct part p;

	CHECK(partitions_parse_uevent("XDEVNAME=vda\nPARTNAME=x\n", &p) ==
	      -ENOENT);
}

static void rejects_a_value_that_does_not_fit(void)
{
	struct part p;
	char text[200] = "DEVNAME=vda\nPARTNAME=";

	memset(text + strlen(text), 'n', 100);
	CHECK(partitions_parse_uevent(text, &p) == -ENAMETOOLONG);
}

int main(void)
{
	finds_the_one_partition_with_the_name();
	reports_a_missing_partition();
	reports_a_name_that_matches_more_than_once();
	lists_the_devices_with_the_name();
	lists_nothing_for_an_unknown_name();
	list_fits_exactly_when_the_nul_has_room();
	parses_the_device_and_the_partition_name();
	parses_a_last_line_without_a_newline();
	skips_a_device_without_a_partition_name_or_device_name();
	matches_a_key_only_at_the_start_of_a_line();
	rejects_a_value_that_does_not_fit();
	return check_status();
}
