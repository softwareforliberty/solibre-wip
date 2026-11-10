/*
 * Block devices: the GPT partitions the kernel knows (R24). A thin edge over
 * sysfs; it returns negative errnos and prints nothing.
 */
#ifndef SYS_BLOCKDEV_H
#define SYS_BLOCKDEV_H

#include <stddef.h>

#include "../core/partitions.h"

/**
 * BLOCKDEV_NAMES_MAX - How many entries of the block devices folder a scan
 * can hold, "." and ".." included. A folder with more fails with -E2BIG.
 */
#define BLOCKDEV_NAMES_MAX 64

/**
 * blockdev_scan() - Read every block device's uevent file.
 * @v: Receives the devices that have a partition name.
 * @cap: How many devices @v holds.
 * @n: Receives how many were stored.
 * @failed: On a failure, receives the block devices folder, cut to fit and
 *	    NUL-terminated. Left alone on 0.
 * @size: How many bytes @failed holds. With 0, nothing is written.
 *
 * Return: 0, -E2BIG when more than @cap partitions remain, or the negative
 * errno of listing the block devices.
 */
int blockdev_scan(struct part *v, size_t cap, size_t *n, char *failed,
		  size_t size);

/**
 * blockdev_scan_dir() - Read every device's uevent file in any folder.
 * @dir: The folder of devices. It exists so a test can scan a temporary one.
 * @v: Receives the devices that have a partition name.
 * @cap: How many devices @v holds.
 * @n: Receives how many were stored.
 * @failed: On a failure, receives @dir, cut to fit and NUL-terminated. Left
 *	    alone on 0.
 * @size: How many bytes @failed holds. With 0, nothing is written.
 *
 * Return: 0, -E2BIG when more than @cap partitions remain, or the negative
 * errno of listing @dir.
 */
int blockdev_scan_dir(const char *dir, struct part *v, size_t cap, size_t *n,
		      char *failed, size_t size);

#endif /* SYS_BLOCKDEV_H */
