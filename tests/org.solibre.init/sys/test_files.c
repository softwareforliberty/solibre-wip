/* Covers: filesystem-hierarchy R29, R30, R31, R32 */
/* Covers: test-scaffolding R23, R24, R25, R27 */
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../../../src/org.solibre.init/sys/files.h"
#include "../../support/check.h"
#include "scratch.h"

#define NOBODY 65534
#define TREE_NAME "tree"
#define NAMES_CAP 8
#define POOL_BYTES 64
#define PATH_BYTES 300
#define FIFO_TRIES 5000
#define OUT_BYTES (2 * PATH_BYTES)

static char root[256];

/* Makes root/name with the given content. */
static void make_file(const char *name, const char *content)
{
	char path[PATH_BYTES];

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
	char path[PATH_BYTES];
	char buf[8];

	make_file("fits", "abc\n");
	scratch_path_under(root, path, sizeof(path), "fits");
	CHECK(files_read(path, buf, sizeof(buf)) == 4);
	CHECK_STR(buf, "abc\n");
}

static void fails_with_efbig_for_a_file_with_no_spare_byte(void)
{
	char path[PATH_BYTES];
	char buf[8];

	make_file("last", "1234567");
	scratch_path_under(root, path, sizeof(path), "last");
	CHECK(files_read(path, buf, sizeof(buf)) == -EFBIG);
}

static void reads_a_file_that_leaves_room_for_the_terminator(void)
{
	char path[PATH_BYTES];
	char buf[8];

	make_file("room", "123456");
	scratch_path_under(root, path, sizeof(path), "room");
	CHECK(files_read(path, buf, sizeof(buf)) == 6);
	CHECK_STR(buf, "123456");
}

static void fails_to_read_a_missing_file(void)
{
	char path[PATH_BYTES];
	char buf[8];

	scratch_path_under(root, path, sizeof(path), "missing");
	CHECK(files_read(path, buf, sizeof(buf)) == -ENOENT);
}

static void stats_what_exists_and_what_does_not(void)
{
	char path[PATH_BYTES];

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
	char path[PATH_BYTES];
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
	char path[PATH_BYTES];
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
	char path[PATH_BYTES];

	make_folder("probe", path, sizeof(path));
	CHECK(!files_probe_create(path, "probe-file"));
	CHECK(count_entries(path) == 2); /* "." and ".." only */
}

static void a_probe_fails_with_the_errno_of_the_create(void)
{
	char path[PATH_BYTES];

	scratch_path_under(root, path, sizeof(path), "no-such-folder");
	CHECK(files_probe_create(path, "probe-file") == -ENOENT);
}

static void a_probe_fails_when_the_file_already_exists(void)
{
	char path[PATH_BYTES];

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
	char path[PATH_BYTES];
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
	char tree[PATH_BYTES], file_target[PATH_BYTES],
		folder_target[PATH_BYTES];
	char folder_target_file[PATH_BYTES], deeper[PATH_BYTES];
	char path[PATH_BYTES];

	make_file("outside", "keep");
	scratch_path_under(root, file_target, sizeof(file_target), "outside");
	make_folder("outside-dir", folder_target, sizeof(folder_target));
	scratch_path_under(folder_target, folder_target_file,
			   sizeof(folder_target_file), "inner");
	scratch_write_file(folder_target_file, "keep");
	make_folder("gone", tree, sizeof(tree));
	scratch_path_under(tree, deeper, sizeof(deeper), "deeper");
	CHECK(!mkdir(deeper, 0755));
	scratch_path_under(deeper, path, sizeof(path), "file");
	scratch_write_file(path, "");
	scratch_path_under(tree, path, sizeof(path), "plain");
	scratch_write_file(path, "");
	scratch_path_under(tree, path, sizeof(path), "to-file");
	CHECK(!symlink(file_target, path));
	scratch_path_under(tree, path, sizeof(path), "to-folder");
	CHECK(!symlink(folder_target, path));

	CHECK(!scratch_remove(tree, path, sizeof(path)));
	CHECK(!exists(tree));
	CHECK(exists(file_target));
	CHECK(exists(folder_target_file));
}

/*
 * Makes fd the child's stdout. The analyzer takes the descriptor dup2 returns,
 * which is stdout itself, for a leak.
 */
#ifndef __clang__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wanalyzer-fd-leak"
#endif
static int redirect_stdout(int fd)
{
	return dup2(fd, STDOUT_FILENO) == STDOUT_FILENO ? 0 : -1;
}
#ifndef __clang__
#pragma GCC diagnostic pop
#endif

/*
 * Forks a child that runs fn(arg) and returns its pid. With fds, the child's
 * stdout goes to fds[1] and it closes both ends. The child exits with its own
 * failed checks unless fn exits first; its exit handler removes nothing
 * until fn tracks a tree of its own, as the parent's tree is not its to remove.
 */
static pid_t start_child(void (*fn)(const char *arg), const char *arg,
			 const int *fds)
{
	pid_t pid;

	fflush(stdout);
	pid = fork();
	if (!pid) {
		check_failures = 0;
		scratch_untrack();
		if (fds) {
			if (redirect_stdout(fds[1]))
				_exit(2);
			close(fds[0]);
			close(fds[1]);
		}
		fn(arg);
		fflush(stdout);
		_exit(check_status());
	}
	CHECK(pid > 0);
	return pid;
}

/* Returns the child's exit status, -1 when it didn't exit. */
static int wait_child(pid_t pid)
{
	int status = 0;

	CHECK(waitpid(pid, &status, 0) == pid);
	return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

/*
 * Runs fn(arg) in a forked child and returns its exit status. With out, the
 * child's stdout goes to it, as text.
 */
static int run_child(void (*fn)(const char *arg), const char *arg, char *out,
		     size_t size)
{
	int fds[2] = { -1, -1 };
	ssize_t got = 0;
	pid_t pid;

	if (out && pipe(fds)) {
		CHECK(false);
		return -1;
	}
	pid = start_child(fn, arg, out ? fds : NULL);
	if (out) {
		close(fds[1]);
		got = read(fds[0], out, size - 1);
		close(fds[0]);
		out[got > 0 ? got : 0] = '\0';
	}
	return wait_child(pid);
}

static void exits_with_status_1(const char *tree)
{
	scratch_track(tree);
	exit(1);
}

static void a_child_that_exits_with_1_removes_its_tree(void)
{
	char tree[PATH_BYTES], file[PATH_BYTES];

	make_folder("exits", tree, sizeof(tree));
	scratch_path_under(tree, file, sizeof(file), "f");
	scratch_write_file(file, "");
	CHECK(run_child(exits_with_status_1, tree, NULL, 0) == 1);
	CHECK(!exists(tree));
}

/*
 * The child changes into the folder holding the tree, so the tree is named
 * by a relative path whoever runs the test, and as root drops its rights
 * first, since root can remove anything.
 */
static void exits_0_with_a_locked_file(const char *tree)
{
	char holder[PATH_BYTES];
	char *slash;

	snprintf(holder, sizeof(holder), "%s", tree);
	slash = strrchr(holder, '/');
	*slash = '\0';
	/* Not CHECK: the cleanup must never run on a folder not meant. */
	if (chdir(holder))
		_exit(2);
	if (!geteuid() &&
	    (setgroups(0, NULL) || setgid(NOBODY) || setuid(NOBODY)))
		_exit(2);
	scratch_track(TREE_NAME);
	exit(0);
}

/* Gives the file or folder to the user the cleanup test runs as. */
static void give_away(const char *path)
{
	/* Flawfinder: ignore */
	CHECK(geteuid() || !chown(path, NOBODY, NOBODY));
}

static void reports_a_file_it_cannot_remove(void)
{
	char holder[PATH_BYTES], tree[PATH_BYTES], locked[PATH_BYTES],
		file[PATH_BYTES], out[OUT_BYTES];

	make_folder("holder", holder, sizeof(holder));
	scratch_path_under(holder, tree, sizeof(tree), TREE_NAME);
	CHECK(!mkdir(tree, 0755));
	scratch_path_under(tree, locked, sizeof(locked), "locked");
	CHECK(!mkdir(locked, 0755));
	scratch_path_under(locked, file, sizeof(file), "f");
	scratch_write_file(file, "");
	CHECK(!chmod(locked, 0500)); /* Flawfinder: ignore */
	give_away(holder);
	give_away(tree);
	give_away(locked);
	give_away(file);

	CHECK(run_child(exits_0_with_a_locked_file, tree, out, sizeof(out)) ==
	      1);
	CHECK_STR(out, "cannot remove tree/locked/f: Permission denied\n");
	CHECK(!chmod(locked, 0700)); /* Flawfinder: ignore */
}

/*
 * The children set errno before acting: a check of "fd <= 0" for "fd < 0"
 * would otherwise return -errno, which is 0 when errno is 0, and pass.
 */
static void reads_with_descriptor_zero_free(const char *unused)
{
	char path[PATH_BYTES];
	char buf[8];

	(void)unused;
	make_file("fd-zero", "abc");
	scratch_path_under(root, path, sizeof(path), "fd-zero");
	close(STDIN_FILENO);
	errno = EIO;
	CHECK(files_read(path, buf, sizeof(buf)) == 3);
}

static void probes_with_descriptor_zero_free(const char *unused)
{
	char path[PATH_BYTES];

	(void)unused;
	make_folder("probe-zero", path, sizeof(path));
	close(STDIN_FILENO);
	errno = EIO;
	CHECK(!files_probe_create(path, "probe-file"));
}

static void reads_with_descriptor_zero(void)
{
	CHECK(!run_child(reads_with_descriptor_zero_free, NULL, NULL, 0));
}

static void probes_with_descriptor_zero(void)
{
	CHECK(!run_child(probes_with_descriptor_zero_free, NULL, NULL, 0));
}

static void fails_with_efbig_for_a_file_longer_than_the_buffer(void)
{
	char path[PATH_BYTES];
	char buf[8];

	make_file("longer", "0123456789abcdef");
	scratch_path_under(root, path, sizeof(path), "longer");
	CHECK(files_read(path, buf, sizeof(buf)) == -EFBIG);
}

/*
 * Writes a short chunk into the pipe, waits until the reader has taken it,
 * then writes a long one, so the reader's second read starts part-way into
 * its buffer. No sleep decides the order.
 */
static void writes_in_two_chunks(const char *fifo)
{
	int fd = open(fifo, O_WRONLY);
	int pending = 1;
	int tries = 0;

	if (fd < 0)
		_exit(2);
	CHECK(write(fd, "abcd", 4) == 4);
	/* Bounded, so a reader that never drains it fails, not hangs. */
	while (pending && !ioctl(fd, FIONREAD, &pending) &&
	       ++tries < FIFO_TRIES)
		usleep(1000);
	if (pending)
		_exit(2);
	CHECK(write(fd, "0123456789", 10) == 10);
	close(fd);
}

static void fails_with_efbig_for_a_file_that_arrives_in_two_chunks(void)
{
	char path[PATH_BYTES];
	char buf[8];
	pid_t pid;
	int hold;

	scratch_path_under(root, path, sizeof(path), "chunks");
	CHECK(!mkfifo(path, 0600));
	/* Holding a read end open means the writer's open never blocks. */
	hold = open(path, O_RDONLY | O_NONBLOCK);
	CHECK(hold >= 0);
	if (hold < 0)
		return;
	pid = start_child(writes_in_two_chunks, path, NULL);
	if (pid < 0) {
		close(hold);
		return;
	}
	CHECK(files_read(path, buf, sizeof(buf)) == -EFBIG);
	CHECK(!wait_child(pid));
	close(hold);
}

static void lists_names_that_fill_the_pool_exactly(void)
{
	size_t n = 0;

	/* "." and ".." take 2 + 3 bytes. */
	CHECK(!list_folder("exact", 0, 5, &n));
	CHECK(n == 2);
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
	reports_a_file_it_cannot_remove();
	reads_with_descriptor_zero();
	probes_with_descriptor_zero();
	fails_with_efbig_for_a_file_longer_than_the_buffer();
	fails_with_efbig_for_a_file_that_arrives_in_two_chunks();
	lists_names_that_fill_the_pool_exactly();
	return check_status();
}
