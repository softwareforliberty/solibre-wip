#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "owners.h"

#define PATH_BYTES 256
#define PRIVATE_MODE 0700 // until the folder is given its own

/* Opens @name in @parent as a folder, without following a link. */
static int open_folder(int parent, const char *name)
{
	int fd = openat(parent, name,
			O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);

	return fd < 0 ? -errno : fd;
}

static int give_fd(int fd, uid_t uid, gid_t gid, mode_t mode)
{
	if (fchown(fd, uid, gid) < 0)
		return -errno;
	if (fchmod(fd, mode) < 0)
		return -errno;
	return 0;
}

int owners_give(const char *path, uid_t uid, gid_t gid, mode_t mode)
{
	int fd = open_folder(AT_FDCWD, path);
	int err;

	if (fd < 0)
		return fd;
	err = give_fd(fd, uid, gid, mode);
	close(fd);
	return err;
}

/* Removes whatever isn't a folder at @name in @parent. */
static int clear_in_the_way(int parent, const char *name)
{
	struct stat st;

	if (fstatat(parent, name, &st, AT_SYMLINK_NOFOLLOW) < 0)
		return errno == ENOENT ? 0 : -errno;
	if (S_ISDIR(st.st_mode))
		return 0;
	return unlinkat(parent, name, 0) < 0 ? -errno : 0;
}

/* Opens the folder @name of @parent, made when it is missing, and gives it. */
static int make_in(int parent, const char *name, uid_t uid, gid_t gid,
		   mode_t mode)
{
	int fd;
	int err = clear_in_the_way(parent, name);

	if (!err && mkdirat(parent, name, PRIVATE_MODE) < 0 && errno != EEXIST)
		err = -errno;
	if (err)
		return err;
	fd = open_folder(parent, name);
	if (fd < 0)
		return fd;
	err = give_fd(fd, uid, gid, mode);
	close(fd);
	return err;
}

/* Opens the folder @name of @parent, made when it is missing, and gives it;
 * anything else at @name is left alone and reported. */
static int ensure_in(int parent, const char *name, uid_t uid, gid_t gid,
		     mode_t mode)
{
	int fd;
	int err;

	if (mkdirat(parent, name, PRIVATE_MODE) < 0 && errno != EEXIST)
		return -errno;
	fd = open_folder(parent, name);
	if (fd < 0)
		return fd;
	err = give_fd(fd, uid, gid, mode);
	close(fd);
	return err;
}

/* Runs @step on the last name of @path in its parent folder, opened without
 * following a link. */
static int in_parent(const char *path,
		     int (*step)(int, const char *, uid_t, gid_t, mode_t),
		     uid_t uid, gid_t gid, mode_t mode)
{
	char dir[PATH_BYTES];
	const char *slash = strrchr(path, '/');
	size_t len;
	int parent;
	int err;

	if (!slash || slash == path)
		return -EINVAL;
	len = (size_t)(slash - path);
	if (len >= sizeof(dir))
		return -ENAMETOOLONG;
	memcpy(dir, path, len);
	dir[len] = '\0';
	parent = open_folder(AT_FDCWD, dir);
	if (parent < 0)
		return parent;
	err = step(parent, slash + 1, uid, gid, mode);
	close(parent);
	return err;
}

int owners_make_folder(const char *path, uid_t uid, gid_t gid, mode_t mode)
{
	return in_parent(path, make_in, uid, gid, mode);
}

int owners_ensure_folder(const char *path, uid_t uid, gid_t gid, mode_t mode)
{
	return in_parent(path, ensure_in, uid, gid, mode);
}
