/*
 * Root filesystem operations: mounts, and later the switch from the
 * initramfs to the main partition. A thin edge over mount(2); it returns
 * negative errnos and prints nothing.
 */
#ifndef SYS_ROOTFS_H
#define SYS_ROOTFS_H

#include <stddef.h>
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

/**
 * rootfs_delete_below() - Delete everything inside a folder.
 * @dir: The folder. It stays.
 * @failed: Receives the path it failed on.
 * @size: Size of @failed in bytes.
 *
 * Walks iteratively with a fixed stack of 16 open folders, @dir included,
 * so the init never recurses or allocates. Entries on another device than
 * @dir, such as mount points, are left alone. Symlinks are deleted, not
 * followed.
 *
 * Return: 0, -ELOOP for a folder nested more than 15 levels below @dir
 * (@failed names it), -ENAMETOOLONG, or another negative errno.
 */
int rootfs_delete_below(const char *dir, char *failed, size_t size);

#endif /* SYS_ROOTFS_H */
