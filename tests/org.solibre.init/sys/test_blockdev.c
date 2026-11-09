/* Covers: blockdev-failed-path R2, R3, R4; filesystem-hierarchy R24 */
/* Covers: test-scaffolding R27 */
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include <solibre/paths.h>

#include "../../../src/org.solibre.init/sys/blockdev.h"
#include "../check.h"
#include "scratch.h"

#define CLASS_BLOCK SOLIBRE_PATH_VIRTUAL_KERNEL "/class/block"
#define CAP 8
#define FAILED_BYTES 64
#define PATH_BYTES 300
#define FILE_BYTES (PATH_BYTES + 40)
#define LONG_NAME_BYTES 200
#define TINY_BYTES 8
#define NAMES_MAX 64 // as in blockdev.c; the limit case fails if they differ
#define NAME_BYTES 8

static char root[256];

/* Makes a folder root/<name> for one test and puts its path in dir. */
static void make_folder(const char *name, char *dir, size_t size)
{
	scratch_path_under(root, dir, size, name);
	CHECK(!mkdir(dir, 0755));
}

/* Makes dir/<name>/uevent holding text, or only the folder when NULL. */
static void make_device(const char *dir, const char *name, const char *text)
{
	char device[PATH_BYTES];
	char file[FILE_BYTES];

	scratch_path_under(dir, device, sizeof(device), name);
	CHECK(!mkdir(device, 0755));
	if (text) {
		scratch_path_under(device, file, sizeof(file), "uevent");
		scratch_write_file(file, text);
	}
}

static void names_its_own_folder_when_it_is_missing(void)
{
	struct part v[CAP];
	size_t n;
	char failed[FAILED_BYTES];
	struct stat st;

	int absent = stat(CLASS_BLOCK, &st);

	if (!absent)
		printf("%s exists, so this test cannot run\n", CLASS_BLOCK);
	CHECK(absent);
	if (!absent)
		return;
	CHECK(blockdev_scan(v, CAP, &n, failed, sizeof(failed)) == -ENOENT);
	CHECK_STR(failed, CLASS_BLOCK);
}

static void names_a_missing_folder(void)
{
	struct part v[CAP];
	size_t n;
	char failed[PATH_BYTES];
	char path[PATH_BYTES];

	scratch_path_under(root, path, sizeof(path), "missing");
	CHECK(blockdev_scan_dir(path, v, CAP, &n, failed, sizeof(failed)) ==
	      -ENOENT);
	CHECK_STR(failed, path);
}

static void cuts_the_path_to_fit_the_buffer(void)
{
	struct part v[CAP];
	size_t n;
	char failed[TINY_BYTES];

	CHECK(blockdev_scan_dir("/no/such/folder", v, CAP, &n, failed,
				sizeof(failed)) == -ENOENT);
	CHECK_STR(failed, "/no/suc");
}

static void writes_nothing_with_size_zero(void)
{
	struct part v[CAP];
	size_t n;
	char failed[1] = { 'x' };

	CHECK(blockdev_scan_dir("/no/such/folder", v, CAP, &n, failed, 0) ==
	      -ENOENT);
	CHECK(failed[0] == 'x');
}

static bool has_part(const struct part *v, size_t n, const char *name,
		     const char *dev)
{
	for (size_t i = 0; i < n; i++)
		if (!strcmp(v[i].name, name) && !strcmp(v[i].dev, dev))
			return true;
	return false;
}

static void scan_succeeds(const char *dir, struct part *v, size_t *n)
{
	char failed[FAILED_BYTES];

	CHECK(!blockdev_scan_dir(dir, v, CAP, n, failed, sizeof(failed)));
}

static void finds_the_named_partitions(void)
{
	struct part v[CAP];
	size_t n = 99;
	char dir[PATH_BYTES];

	make_folder("finds", dir, sizeof(dir));
	make_device(dir, "vda1", "DEVNAME=vda1\nPARTNAME=main\n");
	make_device(dir, "vda2", "DEVNAME=vda2\nPARTNAME=boot\n");

	scan_succeeds(dir, v, &n);
	CHECK(n == 2);
	CHECK(has_part(v, n, "main", "vda1"));
	CHECK(has_part(v, n, "boot", "vda2"));
}

static void skips_a_device_without_a_partition_name(void)
{
	struct part v[CAP];
	size_t n = 99;
	char dir[PATH_BYTES];

	make_folder("no_name", dir, sizeof(dir));
	make_device(dir, "vda1", "DEVNAME=vda1\nPARTNAME=main\n");
	make_device(dir, "vda", "DEVNAME=vda\n");

	scan_succeeds(dir, v, &n);
	CHECK(n == 1);
	CHECK(has_part(v, n, "main", "vda1"));
}

static void skips_a_device_without_a_uevent_file(void)
{
	struct part v[CAP];
	size_t n = 99;
	char dir[PATH_BYTES];

	make_folder("no_uevent", dir, sizeof(dir));
	make_device(dir, "vda1", "DEVNAME=vda1\nPARTNAME=main\n");
	make_device(dir, "loop0", NULL);

	scan_succeeds(dir, v, &n);
	CHECK(n == 1);
	CHECK(has_part(v, n, "main", "vda1"));
}

static void skips_a_device_whose_path_does_not_fit(void)
{
	struct part v[CAP];
	size_t n = 99;
	char dir[PATH_BYTES];
	char long_name[LONG_NAME_BYTES];

	make_folder("too_long", dir, sizeof(dir));
	make_device(dir, "vda1", "DEVNAME=vda1\nPARTNAME=main\n");
	memset(long_name, 'l', sizeof(long_name) - 1);
	long_name[sizeof(long_name) - 1] = '\0';
	make_device(dir, long_name, "DEVNAME=l\nPARTNAME=long\n");

	scan_succeeds(dir, v, &n);
	CHECK(n == 1);
	CHECK(has_part(v, n, "main", "vda1"));
}

static void leaves_failed_alone_when_the_scan_succeeds(void)
{
	struct part v[CAP];
	size_t n;
	char failed[FAILED_BYTES];
	char untouched[FAILED_BYTES];
	char dir[PATH_BYTES];

	memset(failed, 'x', sizeof(failed));
	memset(untouched, 'x', sizeof(untouched));
	make_folder("succeeds", dir, sizeof(dir));
	make_device(dir, "vda1", "DEVNAME=vda1\nPARTNAME=main\n");

	CHECK(!blockdev_scan_dir(dir, v, CAP, &n, failed, sizeof(failed)));
	CHECK(!memcmp(failed, untouched, sizeof(failed)));
}

static void fails_with_e2big_and_names_the_folder(void)
{
	struct part v[1];
	size_t n;
	char failed[PATH_BYTES];
	char dir[PATH_BYTES];

	make_folder("full", dir, sizeof(dir));
	make_device(dir, "vda1", "DEVNAME=vda1\nPARTNAME=main\n");
	make_device(dir, "vda2", "DEVNAME=vda2\nPARTNAME=boot\n");

	CHECK(blockdev_scan_dir(dir, v, 1, &n, failed, sizeof(failed)) ==
	      -E2BIG);
	CHECK_STR(failed, dir);
}

static void scans_a_folder_of_exactly_the_most_names(void)
{
	struct part v[CAP];
	size_t n = 99;
	char dir[PATH_BYTES];
	char file[FILE_BYTES];
	char name[NAME_BYTES];

	make_folder("most", dir, sizeof(dir));
	make_device(dir, "vda1", "DEVNAME=vda1\nPARTNAME=main\n");
	/* With ".", ".." and vda1, these make NAMES_MAX entries. */
	for (int i = 0; i < NAMES_MAX - 3; i++) {
		snprintf(name, sizeof(name), "f%02d", i);
		scratch_path_under(dir, file, sizeof(file), name);
		scratch_write_file(file, "x\n");
	}

	scan_succeeds(dir, v, &n);
	CHECK(n == 1);
	CHECK(has_part(v, n, "main", "vda1"));
}

int main(int argc, char **argv)
{
	scratch_enter(root, sizeof(root), "blockdev", argc, argv);
	names_its_own_folder_when_it_is_missing();
	names_a_missing_folder();
	cuts_the_path_to_fit_the_buffer();
	writes_nothing_with_size_zero();
	finds_the_named_partitions();
	skips_a_device_without_a_partition_name();
	skips_a_device_without_a_uevent_file();
	skips_a_device_whose_path_does_not_fit();
	leaves_failed_alone_when_the_scan_succeeds();
	fails_with_e2big_and_names_the_folder();
	scans_a_folder_of_exactly_the_most_names();
	return check_status();
}
