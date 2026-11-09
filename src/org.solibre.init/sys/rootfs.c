#include <errno.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>

#include "rootfs.h"

#define PATH_BYTES 512 // the longest folder path the init makes

int rootfs_mount(const char *source, const char *target, const char *fstype,
		 unsigned long flags, const char *data)
{
	if (mount(source, target, fstype, flags, data) != 0)
		return -errno;
	return 0;
}

/* Makes one folder. An existing folder is fine; any other entry, a symlink
 * included, is in the way. */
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
