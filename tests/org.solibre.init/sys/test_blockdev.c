/* Covers: blockdev-failed-path R2, R3, R4; filesystem-hierarchy R24 */
#include <errno.h>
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

static char root[256];

static void write_file(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	CHECK(f);
	if (!f)
		return;
	fputs(text, f);
	fclose(f);
}

/* Makes root/<name>/uevent holding text, or only the folder when NULL. */
static void make_device(const char *name, const char *text)
{
	char dir[300];
	char file[340];

	scratch_path_under(root, dir, sizeof(dir), name);
	CHECK(!mkdir(dir, 0755));
	if (text) {
		scratch_path_under(dir, file, sizeof(file), "uevent");
		write_file(file, text);
	}
}

static void names_its_own_folder_when_it_is_missing(void)
{
	struct part v[CAP];
	size_t n;
	char failed[FAILED_BYTES];
	struct stat st;

	if (!stat(CLASS_BLOCK, &st)) {
		printf("%s exists, so this test cannot run\n", CLASS_BLOCK);
		check_failures++;
		return;
	}
	CHECK(blockdev_scan(v, CAP, &n, failed, sizeof(failed)) == -ENOENT);
	CHECK_STR(failed, CLASS_BLOCK);
}

static void names_a_missing_folder(void)
{
	struct part v[CAP];
	size_t n;
	char failed[FAILED_BYTES];
	char path[300];

	scratch_path_under(root, path, sizeof(path), "missing");
	CHECK(blockdev_scan_dir(path, v, CAP, &n, failed, sizeof(failed)) ==
	      -ENOENT);
	CHECK_STR(failed, path);
}

static void cuts_the_path_to_fit_the_buffer(void)
{
	struct part v[CAP];
	size_t n;
	char failed[8];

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

static int has_part(const struct part *v, size_t n, const char *name,
		    const char *dev)
{
	for (size_t i = 0; i < n; i++)
		if (!strcmp(v[i].name, name) && !strcmp(v[i].dev, dev))
			return 1;
	return 0;
}

static void finds_the_named_partitions_and_skips_the_rest(void)
{
	struct part v[CAP];
	size_t n = 99;
	char failed[FAILED_BYTES];
	char untouched[FAILED_BYTES];
	char long_name[200];

	memset(failed, 'x', sizeof(failed));
	memset(untouched, 'x', sizeof(untouched));
	make_device("vda1", "DEVNAME=vda1\nPARTNAME=main\n");
	make_device("vda2", "DEVNAME=vda2\nPARTNAME=boot\n");
	make_device("vda", "DEVNAME=vda\n");
	make_device("loop0", NULL);
	memset(long_name, 'l', sizeof(long_name) - 1);
	long_name[sizeof(long_name) - 1] = '\0';
	make_device(long_name, "DEVNAME=l\nPARTNAME=long\n");

	CHECK(!blockdev_scan_dir(root, v, CAP, &n, failed, sizeof(failed)));
	CHECK(n == 2);
	CHECK(has_part(v, n, "main", "vda1"));
	CHECK(has_part(v, n, "boot", "vda2"));
	CHECK(!memcmp(failed, untouched, sizeof(failed)));
}

static void fails_with_e2big_and_names_the_folder(void)
{
	struct part v[1];
	size_t n;
	char failed[FAILED_BYTES];

	CHECK(blockdev_scan_dir(root, v, 1, &n, failed, sizeof(failed)) ==
	      -E2BIG);
	CHECK_STR(failed, root);
}

int main(int argc, char **argv)
{
	scratch_enter(root, sizeof(root), "blockdev", argc, argv);
	names_its_own_folder_when_it_is_missing();
	names_a_missing_folder();
	cuts_the_path_to_fit_the_buffer();
	writes_nothing_with_size_zero();
	finds_the_named_partitions_and_skips_the_rest();
	fails_with_e2big_and_names_the_folder();
	return check_status();
}
