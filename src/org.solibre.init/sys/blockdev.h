/*
 * Block devices: the GPT partitions the kernel knows (R24). A thin edge over
 * sysfs; it returns negative errnos and prints nothing.
 */
#ifndef SYS_BLOCKDEV_H
#define SYS_BLOCKDEV_H

#include <stddef.h>

#include "../core/partitions.h"

#define BLOCKDEV_NAME "class/block" // under the kernel mount

/**
 * blockdev_scan() - Read every block device's uevent file.
 * @v: Receives the devices that have a partition name.
 * @cap: How many devices @v holds.
 * @n: Receives how many were stored.
 *
 * Return: 0, -E2BIG when more than @cap partitions remain, or the negative
 * errno of listing the block devices.
 */
int blockdev_scan(struct part *v, size_t cap, size_t *n);

#endif /* SYS_BLOCKDEV_H */
