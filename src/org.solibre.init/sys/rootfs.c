#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <unistd.h>

#include <solibre/paths.h>

#include "rootfs.h"

#define PATH_BYTES 512 // the longest folder path the init makes
#define DEPTH_MAX 16   // folders open at once while deleting the initramfs

int rootfs_mount(const char *source, const char *target, const char *fstype,
		 unsigned long flags, const char *data)
{
	if (mount(source, target, fstype, flags, data) != 0)
		return -errno;
	return 0;
}

/*
 * Makes one folder. An existing folder is fine; any other entry, a symlink
 * included, is in the way.
 */
static int make_folder(const char *path, mode_t mode)
{
	struct stat st;

	if (mkdir(path, mode) == 0)
		return 0;
	if (errno != EEXIST)
		return -errno;
	if (lstat(path, &st) != 0)
		return -errno;
	return S_ISDIR(st.st_mode) ? 0 : -ENOTDIR;
}

int rootfs_mkdir_parents(const char *path, mode_t mode)
{
	char buf[PATH_BYTES];
	size_t len = strlen(path);
	int err;

	if (len >= sizeof(buf))
		return -ENAMETOOLONG;
	memcpy(buf, path, len + 1);
	for (char *p = buf + 1; *p != '\0'; p++) {
		if (*p != '/')
			continue;
		*p = '\0';
		err = make_folder(buf, mode);
		if (err)
			return err;
		*p = '/';
	}
	return make_folder(buf, mode);
}

/* One open folder of the walk. */
struct level {
	DIR *dir;
	size_t path_len; // length of the folder's path in the path buffer
};

/* The walk: a fixed stack of open folders and the path of the one on top. */
struct walk {
	struct level stack[DEPTH_MAX];
	size_t depth;
	dev_t device;
	char path[PATH_BYTES];
	char *failed;
	size_t failed_size;
};

/* Reports the path the walk failed on, and passes the error on. */
static int fail_at(struct walk *w, const char *path, int err)
{
	snprintf(w->failed, w->failed_size, "%s", path);
	return err;
}

/*
 * Appends /name to the path. Returns the new length, or 0 when it doesn't
 * fit.
 */
static size_t append(struct walk *w, size_t len, const char *name)
{
	const char separator[2] = { len > 1 ? '/' : '\0', '\0' };
	int n = snprintf(w->path + len, sizeof(w->path) - len, "%s%s",
			 separator, name);

	if (n < 0 || (size_t)n >= sizeof(w->path) - len) {
		w->path[len] = '\0';
		return 0;
	}
	return len + (size_t)n;
}

/* Makes the folder open at fd the next level. Takes ownership of fd. */
static int push(struct walk *w, int fd, size_t path_len)
{
	DIR *dir;

	if (w->depth == DEPTH_MAX) {
		close(fd);
		return -ELOOP;
	}
	dir = fdopendir(fd);
	if (!dir) {
		int err = errno;

		close(fd);
		return -err;
	}
	w->stack[w->depth].dir = dir;
	w->stack[w->depth].path_len = path_len;
	w->depth++;
	return 0;
}

/* Deletes one entry of the top folder, or descends into it. */
static int visit(struct walk *w, const char *name)
{
	struct level *top = &w->stack[w->depth - 1];
	int parent = dirfd(top->dir);
	size_t len = append(w, top->path_len, name);
	struct stat st;
	int err;
	int fd;

	if (len == 0)
		return fail_at(w, w->path, -ENAMETOOLONG);
	if (fstatat(parent, name, &st, AT_SYMLINK_NOFOLLOW) != 0)
		return fail_at(w, w->path, -errno);
	if (st.st_dev != w->device) {
		w->path[top->path_len] = '\0';
		return 0;
	}
	if (!S_ISDIR(st.st_mode)) {
		if (unlinkat(parent, name, 0) != 0)
			return fail_at(w, w->path, -errno);
		w->path[top->path_len] = '\0';
		return 0;
	}
	fd = openat(parent, name,
		    O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
	if (fd < 0)
		return fail_at(w, w->path, -errno);
	err = push(w, fd, len);
	return err ? fail_at(w, w->path, err) : 0;
}

/* Closes the top folder, and deletes it from the one below. */
static int pop(struct walk *w)
{
	struct level done = w->stack[--w->depth];
	const char *name;

	closedir(done.dir);
	if (w->depth == 0)
		return 0;
	/* The path is the finished folder's again, so a failure names it. */
	name = w->path + w->stack[w->depth - 1].path_len;
	name += *name == '/' ? 1 : 0;
	if (unlinkat(dirfd(w->stack[w->depth - 1].dir), name, AT_REMOVEDIR))
		return fail_at(w, w->path, -errno);
	w->path[w->stack[w->depth - 1].path_len] = '\0';
	return 0;
}

int rootfs_delete_below(const char *dir, char *failed, size_t size)
{
	struct walk w = { .failed = failed, .failed_size = size };
	struct stat st;
	int err;
	int fd = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC);

	snprintf(w.path, sizeof(w.path), "%s", dir);
	if (fd < 0)
		return fail_at(&w, dir, -errno);
	if (fstat(fd, &st) != 0) {
		err = -errno;
		close(fd);
		return fail_at(&w, dir, err);
	}
	w.device = st.st_dev;
	err = push(&w, fd, strlen(w.path));
	if (err)
		return fail_at(&w, dir, err);
	while (!err && w.depth > 0) {
		struct dirent *entry = readdir(w.stack[w.depth - 1].dir);

		if (!entry)
			err = pop(&w);
		else if (strcmp(entry->d_name, ".") &&
			 strcmp(entry->d_name, ".."))
			err = visit(&w, entry->d_name);
	}
	while (w.depth > 0)
		closedir(w.stack[--w.depth].dir);
	return err;
}

int rootfs_move_mount(const char *from, const char *to)
{
	if (mount(from, to, NULL, MS_MOVE, NULL) != 0)
		return -errno;
	return 0;
}

int rootfs_delete_initramfs(char *failed, size_t size)
{
	return rootfs_delete_below(SOLIBRE_PATH_ROOT, failed, size);
}

int rootfs_switch_to(const char *newroot)
{
	if (chdir(newroot) != 0)
		return -errno;
	if (mount(".", SOLIBRE_PATH_ROOT, NULL, MS_MOVE, NULL) != 0)
		return -errno;
	/* The working directory is the new root, and the next call enters it. */
	if (chroot(".") != 0) // Flawfinder: ignore
		return -errno;
	if (chdir(SOLIBRE_PATH_ROOT) != 0)
		return -errno;
	return 0;
}
