/*
 * Helpers for the tests that write files under a scratch directory. The
 * directory is removed when the test exits, whether its checks passed or not
 * and however it exits (R23 to R26).
 */
#ifndef SCRATCH_H
#define SCRATCH_H

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define SCRATCH_PATH_BYTES 512

/* The first thing that couldn't be removed. */
struct scratch_failure {
	int err; /* a negative errno, 0 for none */
	char path[SCRATCH_PATH_BYTES];
};

static inline void scratch_note(struct scratch_failure *first, int err,
				const char *path)
{
	if (!first->err) {
		first->err = err;
		snprintf(first->path, sizeof(first->path), "%s", path);
	}
}

/*
 * Removes what is in the folder dirfd, whose path is path, and closes dirfd.
 * A symbolic link is unlinked, never entered. Carries on past a failure.
 */
static inline void scratch_empty(int dirfd, const char *path,
				 struct scratch_failure *first)
{
	DIR *dir = fdopendir(dirfd);
	struct dirent *entry;

	if (!dir) {
		scratch_note(first, -errno, path);
		close(dirfd);
		return;
	}
	while ((entry = readdir(dir))) {
		char child[SCRATCH_PATH_BYTES];
		struct stat st;
		int flags = 0;

		if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, ".."))
			continue;
		snprintf(child, sizeof(child), "%s/%s", path, entry->d_name);
		if (fstatat(dirfd, entry->d_name, &st, AT_SYMLINK_NOFOLLOW)) {
			scratch_note(first, -errno, child);
			continue;
		}
		if (S_ISDIR(st.st_mode)) {
			int sub = openat(dirfd, entry->d_name,
					 O_RDONLY | O_DIRECTORY | O_NOFOLLOW);

			if (sub >= 0)
				scratch_empty(sub, child, first);
			else
				scratch_note(first, -errno, child);
			flags = AT_REMOVEDIR;
		}
		if (unlinkat(dirfd, entry->d_name, flags))
			scratch_note(first, -errno, child);
	}
	closedir(dir);
}

/*
 * Removes the tree at path, depth first.
 * Return: 0, or the negative errno of the first failure with its path in
 * failed.
 */
static inline int scratch_remove(const char *path, char *failed, size_t size)
{
	struct scratch_failure first = { 0, "" };
	int fd = open(path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);

	if (fd < 0)
		scratch_note(&first, -errno, path);
	else
		scratch_empty(fd, path, &first);
	if (rmdir(path))
		scratch_note(&first, -errno, path);
	snprintf(failed, size, "%s", first.path);
	return first.err;
}

static char scratch_tree[SCRATCH_PATH_BYTES];
static bool scratch_registered;

/*
 * Runs at exit. A tree that can't be removed fails the test, even when its
 * checks passed; _exit is the one way an exit handler can set the status.
 */
static inline void scratch_cleanup(void)
{
	char failed[SCRATCH_PATH_BYTES];
	int err;

	if (!scratch_tree[0])
		return;
	err = scratch_remove(scratch_tree, failed, sizeof(failed));
	if (err) {
		printf("cannot remove %s: %s\n", failed, strerror(-err));
		fflush(stdout);
		_exit(1);
	}
}

/*
 * Makes the cleanup at exit remove the tree at path, registering it the first
 * time. A forked child calls it again to point the cleanup at a tree of its
 * own, so its exit never removes its parent's.
 */
static inline void scratch_track(const char *path)
{
	snprintf(scratch_tree, sizeof(scratch_tree), "%s", path);
	if (!scratch_registered) {
		scratch_registered = true;
		atexit(scratch_cleanup);
	}
}

/* Makes the cleanup at exit remove nothing, as in a forked child. */
static inline void scratch_untrack(void)
{
	scratch_tree[0] = '\0';
}

/* Builds root/name in path. */
static inline void scratch_path_under(const char *root, char *path, size_t size,
				      const char *name)
{
	snprintf(path, size, "%s/%s", root, name);
}

/* Makes the file at path holding text. */
static inline void scratch_write_file(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	if (!f) {
		printf("cannot write %s\n", path);
		exit(1);
	}
	fputs(text, f);
	fclose(f);
}

/*
 * Makes a fresh directory named prefix.XXXXXX in root, under the directory
 * given as the first argument (or the current one), and removes it at exit.
 * Exits the test with status 1 when it cannot be made.
 */
static inline void scratch_enter(char *root, size_t size, const char *prefix,
				 int argc, char **argv)
{
	snprintf(root, size, "%s/%s.XXXXXX", argc > 1 ? argv[1] : ".", prefix);
	if (!mkdtemp(root)) {
		printf("cannot make a test directory\n");
		exit(1);
	}
	scratch_track(root);
}

#endif /* SCRATCH_H */
