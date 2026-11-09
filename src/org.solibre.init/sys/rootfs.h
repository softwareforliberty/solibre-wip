/*
 * Root filesystem operations: mounts, and later the switch from the
 * initramfs to the main partition. A thin edge over mount(2); it returns
 * negative errnos and prints nothing.
 */
#ifndef SYS_ROOTFS_H
#define SYS_ROOTFS_H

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

#endif /* SYS_ROOTFS_H */
