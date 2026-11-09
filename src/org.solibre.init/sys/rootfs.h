/*
 * Root filesystem operations: mounts, and later the switch from the
 * initramfs to the main partition. A thin edge over mount(2); it returns
 * negative errnos and prints nothing.
 */
#ifndef SYS_ROOTFS_H
#define SYS_ROOTFS_H

#include <sys/types.h>

/**
 * rootfs_mount() - Mount a filesystem.
 * @source: The device, image path or filesystem name.
 * @target: The mount point.
 * @fstype: The filesystem type.
 * @flags: The MS_* mount flags.
 * @data: Filesystem-specific options, or NULL.
 *
 * Return: 0, or a negative errno.
 */
int rootfs_mount(const char *source, const char *target, const char *fstype,
		 unsigned long flags, const char *data);

/**
 * rootfs_mkdir_parents() - Make a folder and any missing parents.
 * @path: The folder.
 * @mode: The mode of each folder made.
 *
 * Existing folders are left as they are. An existing entry that isn't a
 * folder, or is a symlink, is in the way.
 *
 * Return: 0, -ENOTDIR when an entry is in the way, -ENAMETOOLONG, or
 * another negative errno.
 */
int rootfs_mkdir_parents(const char *path, mode_t mode);

#endif /* SYS_ROOTFS_H */
