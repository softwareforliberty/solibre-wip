/* Covers: filesystem-hierarchy R29, R30, R31, R32 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <string.h>
#include <unistd.h>

#include "../../../src/org.solibre.init/sys/files.h"
#include "../check.h"

#define NAMES_CAP 8
#define POOL_BYTES 64

static char root[256];

/* Builds root/name in path. */
static void under_root(char *path, size_t size, const char *name)
{
	snprintf(path, size, "%s/%s", root, name);
}

/* Makes the file at path with the given content. */
static void write_file(const char *path, const char *content)
{
	FILE *f = fopen(path, "w");

	CHECK(f != NULL);
	if (!f)
		return;
	fputs(content, f);
	fclose(f);
}

/* Makes root/name with the given content. */
static void make_file(const char *name, const char *content)
{
	char path[300];

	under_root(path, sizeof(path), name);
	write_file(path, content);
}

/* Makes the folder root/name and returns its path in path. */
static void make_folder(const char *name, char *path, size_t size)
{
	under_root(path, size, name);
	CHECK(mkdir(path, 0755) == 0);
}

/* Fills a folder with files named f0, f1, ... */
static void fill_folder(const char *folder, int count)
{
	char name[320];
	int i;

	for (i = 0; i < count; i++) {
		snprintf(name, sizeof(name), "%s/f%d", folder, i);
		write_file(name, "");
	}
}

static void reads_a_file_that_fits(void)
{
	char path[300];
	char buf[8];

	make_file("fits", "abc\n");
	under_root(path, sizeof(path), "fits");
	CHECK(files_read(path, buf, sizeof(buf)) == 4);
	CHECK_STR(buf, "abc\n");
}

static void fails_with_efbig_for_a_file_with_no_spare_byte(void)
{
	char path[300];
	char buf[8];

	make_file("last", "1234567");
	under_root(path, sizeof(path), "last");
	CHECK(files_read(path, buf, sizeof(buf)) == -EFBIG);
}

static void reads_a_file_that_leaves_room_for_the_terminator(void)
{
	char path[300];
	char buf[8];

	make_file("room", "123456");
	under_root(path, sizeof(path), "room");
	CHECK(files_read(path, buf, sizeof(buf)) == 6);
	CHECK_STR(buf, "123456");
}

static void fails_to_read_a_missing_file(void)
{
	char path[300];
	char buf[8];

	under_root(path, sizeof(path), "missing");
	CHECK(files_read(path, buf, sizeof(buf)) == -ENOENT);
}

static void stats_what_exists_and_what_does_not(void)
{
	char path[300];

	make_file("there", "");
	under_root(path, sizeof(path), "there");
	CHECK(files_stat(path) == 0);
	under_root(path, sizeof(path), "not-there");
	CHECK(files_stat(path) == -ENOENT);
}

/* Lists a folder holding count files, which with "." and ".." is count + 2
 * entries, into NAMES_CAP names. */
static int list_folder(const char *name, int count, size_t pool_size,
		       size_t *n)
{
	char path[300];
	char pool[POOL_BYTES];
	const char *names[NAMES_CAP];

	make_folder(name, path, sizeof(path));
	fill_folder(path, count);
	return files_names(path, pool, pool_size, names, NAMES_CAP, n);
}

static void lists_a_folder_of_exactly_cap_entries(void)
{
	size_t n = 0;

	CHECK(list_folder("cap", NAMES_CAP - 2, POOL_BYTES, &n) == 0);
	CHECK(n == NAMES_CAP);
}

static void fails_with_e2big_for_one_entry_past_cap(void)
{
	size_t n = 0;

	CHECK(list_folder("past", NAMES_CAP - 1, POOL_BYTES, &n) == -E2BIG);
}

static void fails_with_enospc_when_the_pool_is_full(void)
{
	size_t n = 0;

	CHECK(list_folder("pool", NAMES_CAP - 2, 8, &n) == -ENOSPC);
}

static void fails_to_list_a_missing_folder(void)
{
	char path[300];
	char pool[POOL_BYTES];
	const char *names[NAMES_CAP];
	size_t n = 5;

	under_root(path, sizeof(path), "no-folder");
	CHECK(files_names(path, pool, sizeof(pool), names, NAMES_CAP, &n) ==
	      -ENOENT);
	CHECK(n == 0);
}

static size_t count_entries(const char *path)
{
	char pool[POOL_BYTES];
	const char *names[NAMES_CAP];
	size_t n = 0;

	CHECK(files_names(path, pool, sizeof(pool), names, NAMES_CAP, &n) == 0);
	return n;
}

static void probes_by_creating_then_removing_the_file(void)
{
	char path[300];

	make_folder("probe", path, sizeof(path));
	CHECK(files_probe_create(path, "probe-file") == 0);
	CHECK(count_entries(path) == 2); /* "." and ".." only */
}

static void a_probe_fails_with_the_errno_of_the_create(void)
{
	char path[300];

	under_root(path, sizeof(path), "no-such-folder");
	CHECK(files_probe_create(path, "probe-file") == -ENOENT);
}

static void a_probe_fails_when_the_file_already_exists(void)
{
	char path[300];

	make_folder("taken", path, sizeof(path));
	fill_folder(path, 1);
	CHECK(files_probe_create(path, "f0") == -EEXIST);
	CHECK(count_entries(path) == 3);
}

static void fails_to_read_a_folder(void)
{
	char buf[8];

	CHECK(files_read(root, buf, sizeof(buf)) == -EISDIR);
}

static void fails_to_list_a_file(void)
{
	char path[300];
	char pool[POOL_BYTES];
	const char *names[NAMES_CAP];
	size_t n = 0;

	make_file("plain", "");
	under_root(path, sizeof(path), "plain");
	CHECK(files_names(path, pool, sizeof(pool), names, NAMES_CAP, &n) ==
	      -ENOTDIR);
}

static void a_probe_fails_when_the_path_does_not_fit(void)
{
	char dir[400];

	memset(dir, 'd', sizeof(dir) - 1);
	dir[sizeof(dir) - 1] = '\0';
	CHECK(files_probe_create(dir, "probe-file") == -ENAMETOOLONG);
}

/* The first argument is the directory the test may write under. */
int main(int argc, char **argv)
{
	snprintf(root, sizeof(root), "%s/files.XXXXXX",
		 argc > 1 ? argv[1] : ".");
	if (!mkdtemp(root)) {
		printf("cannot make a test directory\n");
		return 1;
	}
	reads_a_file_that_fits();
	fails_with_efbig_for_a_file_with_no_spare_byte();
	reads_a_file_that_leaves_room_for_the_terminator();
	fails_to_read_a_missing_file();
	stats_what_exists_and_what_does_not();
	lists_a_folder_of_exactly_cap_entries();
	fails_with_e2big_for_one_entry_past_cap();
	fails_with_enospc_when_the_pool_is_full();
	fails_to_list_a_missing_folder();
	probes_by_creating_then_removing_the_file();
	a_probe_fails_with_the_errno_of_the_create();
	a_probe_fails_when_the_file_already_exists();
	fails_to_read_a_folder();
	fails_to_list_a_file();
	a_probe_fails_when_the_path_does_not_fit();
	return check_status();
}
