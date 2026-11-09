#include <errno.h>
#include <sys/mount.h>

#include "rootfs.h"

int rootfs_mount(const char *source, const char *target, const char *fstype,
		 unsigned long flags, const char *data)
{
	if (mount(source, target, fstype, flags, data) != 0)
		return -errno;
	return 0;
}
