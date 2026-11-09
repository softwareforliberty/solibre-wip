/* Covers: filesystem-hierarchy R29, R30, R31, R32 */
/* Covers: test-scaffolding R23, R24, R25 */
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <string.h>
#include <unistd.h>

#include "../../../src/org.solibre.init/sys/files.h"
#include "../check.h"
#include "scratch.h"

#define NAMES_CAP 8
#define POOL_BYTES 64

static char root[256];

/* Makes root/name with the given content. */
static void make_file(const char *name, const char *content)
{
	char path[300];

	scratch_path_under(root, path, sizeof(path), name);
	scratch_write_file(path, content);
}

/* Makes the folder root/name and returns its path in path. */
static void make_folder(const char *name, char *path, size_t size)
{
	scratch_path_under(root, path, size, name);
	CHECK(!mkdir(path, 0755));
}

/* Fills a folder with files named f0, f1, ... */
static void fill_folder(const char *folder, int count)
{
	char name[320];

	for (int i = 0; i < count; i++) {
		snprintf(name, sizeof(name), "%s/f%d", folder, i);
		scratch_write_file(name, "");
	}
}

static void reads_a_file_that_fits(void)
{
	char path[300];
	char buf[8];

	make_file("fits", "abc\n");
	scratch_path_under(root, path, sizeof(path), "fits");
	CHECK(files_read(path, buf, sizeof(buf)) == 4);
	CHECK_STR(buf, "abc\n");
}

static void fails_with_efbig_for_a_file_with_no_spare_byte(void)
{
	char path[300];
	char buf[8];

	make_file("last", "1234567");
	scratch_path_under(root, path, sizeof(path), "last");
	CHECK(files_read(path, buf, sizeof(buf)) == -EFBIG);
}

static void reads_a_file_that_leaves_room_for_the_terminator(void)
{
	char path[300];
	char buf[8];

	make_file("room", "123456");
	scratch_path_under(root, path, sizeof(path), "room");
	CHECK(files_read(path, buf, sizeof(buf)) == 6);
	CHECK_STR(buf, "123456");
}

static void fails_to_read_a_missing_file(void)
{
	char path[300];
	char buf[8];

	scratch_path_under(root, path, sizeof(path), "missing");
	CHECK(files_read(path, buf, sizeof(buf)) == -ENOENT);
}

static void stats_what_exists_and_what_does_not(void)
{
	char path[300];

	make_file("there", "");
	scratch_path_under(root, path, sizeof(path), "there");
	CHECK(!files_stat(path));
	scratch_path_under(root, path, sizeof(path), "not-there");
	CHECK(files_stat(path) == -ENOENT);
}

/*
 * Lists a folder holding count files, which with "." and ".." is count + 2
 * entries, into NAMES_CAP names.
 */
static int list_folder(const char *name, int count, size_t pool_size, size_t *n)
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

	CHECK(!list_folder("cap", NAMES_CAP - 2, POOL_BYTES, &n));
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

	scratch_path_under(root, path, sizeof(path), "no-folder");
	CHECK(files_names(path, pool, sizeof(pool), names, NAMES_CAP, &n) ==
	      -ENOENT);
	CHECK(!n);
}

static size_t count_entries(const char *path)
{
	char pool[POOL_BYTES];
	const char *names[NAMES_CAP];
	size_t n = 0;

	CHECK(!files_names(path, pool, sizeof(pool), names, NAMES_CAP, &n));
	return n;
}

static void probes_by_creating_then_removing_the_file(void)
{
	char path[300];

	make_folder("probe", path, sizeof(path));
	CHECK(!files_probe_create(path, "probe-file"));
	CHECK(count_entries(path) == 2); /* "." and ".." only */
}

static void a_probe_fails_with_the_errno_of_the_create(void)
{
	char path[300];

	scratch_path_under(root, path, sizeof(path), "no-such-folder");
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
	scratch_path_under(root, path, sizeof(path), "plain");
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

/* Whether something is at path, links not followed. */
static bool exists(const char *path)
{
	struct stat st;

	return !lstat(path, &st);
}

static void removes_a_tree_without_following_its_links(void)
{
	char tree[300], target[300], inner[300], path[300];

	make_file("outside", "keep");
	make_folder("outside-dir", target, sizeof(target));
	scratch_path_under(target, inner, sizeof(inner), "inner");
	scratch_write_file(inner, "keep");
	make_folder("gone", tree, sizeof(tree));
	scratch_path_under(tree, path, sizeof(path), "deeper");
	CHECK(!mkdir(path, 0755));
	scratch_path_under(path, inner, sizeof(inner), "file");
	scratch_write_file(inner, "");
	scratch_path_under(tree, path, sizeof(path), "plain");
	scratch_write_file(path, "");
	scratch_path_under(root, inner, sizeof(inner), "outside");
	scratch_path_under(tree, path, sizeof(path), "to-file");
	CHECK(!symlink(inner, path));
	scratch_path_under(tree, path, sizeof(path), "to-folder");
	CHECK(!symlink(target, path));

	CHECK(!scratch_remove(tree, path, sizeof(path)));
	CHECK(!exists(tree));
	CHECK(exists(inner));
	scratch_path_under(target, inner, sizeof(inner), "inner");
	CHECK(exists(inner));
}

/*
 * Runs fn(arg) in a forked child and returns its exit status, -1 when it
 * didn't exit. The child exits with its own failed checks unless fn exits
 * first; it skips the exit handlers, which would remove the parent's tree.
 */
static int run_child(void (*fn)(const char *arg), const char *arg)
{
	int status = 0;
	pid_t pid;

	fflush(stdout);
	pid = fork();
	if (!pid) {
		check_failures = 0;
		fn(arg);
		fflush(stdout);
		_exit(check_status());
	}
	CHECK(pid > 0);
	CHECK(waitpid(pid, &status, 0) == pid);
	return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static void exits_with_status_1(const char *tree)
{
	scratch_track(tree);
	exit(1);
}

static void a_child_that_exits_with_1_removes_its_tree(void)
{
	char tree[300], file[300];

	make_folder("exits", tree, sizeof(tree));
	scratch_path_under(tree, file, sizeof(file), "f");
	scratch_write_file(file, "");
	CHECK(run_child(exits_with_status_1, tree) == 1);
	CHECK(!exists(tree));
}

int main(int argc, char **argv)
{
	scratch_enter(root, sizeof(root), "files", argc, argv);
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
	removes_a_tree_without_following_its_links();
	a_child_that_exits_with_1_removes_its_tree();
	return check_status();
}
